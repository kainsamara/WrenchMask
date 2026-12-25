#include <WiFi.h>
#include <WebServer.h>
#include <Update.h>
#include <esp_system.h>
#include <esp_timer.h>
#include <esp_app_format.h>
#include <esp_wifi.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include <lwip/sockets.h>
#include <errno.h>
#include <string.h>
#include "webui.h"
#include "page.h"
#include "config.h"
#include "modes.h"
#include "storage.h"
#include <math.h>
#include <stdlib.h>

// Точка доступа и API. JSON собирается вручную конкатенацией строк.
//
// Правило мьютекса состояния: любые обращения к Modes::, Storage:: и
// batteryVoltage - только под stateMtx (через StateGuard). loopTask держит
// его на блок keys + Modes::service + batteryService, обработчики webTask -
// на время работы с состоянием. Отправка ответов под мьютексом не делается.

namespace WebUi {

// Таймауты веб-сервера, мс: базовые HTTP_MAX_DATA_WAIT и лимиты записи
// WiFiClient::write заданы в библиотеке макросами без #ifndef, поэтому
// переопределяются поведением MaskServer ниже.
static const uint32_t WEB_DATA_WAIT_MS = 1000;     // ожидание данных от принятого клиента
static const uint32_t WEB_STREAM_TIMEOUT_MS = 500; // Stream-таймаут чтения запроса, мс
static const uint32_t WEB_SEND_SLICE_MS = 250;     // срез ожидания готовности сокета на запись
static const uint32_t WEB_SEND_DEADLINE_MS = 5000; // суммарный дедлайн записи без прогресса
static const uint32_t WEB_SEND_STALL_LOG_MS = 200; // порог лога стопора записи

// ===== Подкласс сервера =====
// Базовый WiFiClient::write ждет готовности сокета до 10 с (select 1 с на
// 10 повторов), а страница раньше уходила 69 такими записями - loopTask
// вяз на отдаче одной страницы до минуты. Здесь каждая порция уходит
// неблокирующим send, готовность ждется срезами по 250 мс, а 5 с без
// единого байта рвут соединение: блокировка webTask ограничена сверху.
class MaskServer : public WebServer {
public:
  explicit MaskServer(int port) : WebServer(port) {}

  // Копия WebServer::handleClient (arduino-esp32 2.0.17) с двумя отличиями:
  // принятый клиент получает Stream-таймаут 500 мс, а молчание после
  // подключения отпускается за 1000 мс вместо базовых HTTP_MAX_DATA_WAIT
  // 5000 мс. Оригинальный комментарий про Chrome вырезан: ветка
  // HC_WAIT_CLOSE в базе и так закомментирована.
  void handleClient() override {
    if (_currentStatus == HC_NONE) {
      _currentClient = _server.available();
      if (!_currentClient) {
        if (_nullDelay) {
          delay(1);
        }
        return;
      }
      // Stream-таймаут чтения запроса. Вызов строго квалифицированный:
      // WiFiClient::setTimeout(uint32_t) в 2.0.17 трактует аргумент как
      // СЕКУНДЫ и ставит SO_RCVTIMEO - 500 превратилось бы в 500 с.
      // Базовый Stream::setTimeout работает в миллисекундах, его и видят
      // timedRead/readStringUntil при разборе запроса; сокетные опции
      // остаются дефолтными, запись ответа идет своим select-циклом.
      _currentClient.Stream::setTimeout(WEB_STREAM_TIMEOUT_MS);
      _currentStatus = HC_WAIT_READ;
      _statusChange = millis();
    }

    bool keepCurrentClient = false;
    bool callYield = false;

    if (_currentClient.connected()) {
      switch (_currentStatus) {
      case HC_NONE:
        break;
      case HC_WAIT_READ:
        if (_currentClient.available()) {
          if (_parseRequest(_currentClient)) {
            _currentClient.Stream::setTimeout(WEB_STREAM_TIMEOUT_MS); // мс, см. комментарий выше
            _contentLength = CONTENT_LENGTH_NOT_SET;
            _handleRequest();
          }
        } else {
          if (millis() - _statusChange <= WEB_DATA_WAIT_MS) {
            keepCurrentClient = true;
          }
          callYield = true;
        }
        break;
      case HC_WAIT_CLOSE:
        if (millis() - _statusChange <= HTTP_MAX_CLOSE_WAIT) {
          keepCurrentClient = true;
          callYield = true;
        }
        break;
      }
    }

    if (!keepCurrentClient) {
      _currentClient = WiFiClient();
      _currentStatus = HC_NONE;
      _currentUpload.reset();
      _currentRaw.reset();
    }

    if (callYield) {
      yield();
    }
  }

protected:
  // Запись ответа с дедлайном: цикл неблокирующих send с select-ожиданием
  // готовности. Прогресс сбрасывает счетчик дедлайна, стопор дольше
  // WEB_SEND_STALL_LOG_MS логируется, WEB_SEND_DEADLINE_MS без байта рвет
  // соединение. Ошибка сокета - тоже разрыв: зависаний без выхода нет.
  size_t _currentClientWrite(const char* b, size_t l) override {
    int fd = _currentClient.fd();
    if (fd < 0 || l == 0) {
      return 0;
    }
    size_t sent = 0;
    uint32_t lastProgress = millis();
    bool stalledLogged = false;
    while (sent < (size_t)l) {
      uint32_t stall = millis() - lastProgress;
      if (stall >= WEB_SEND_DEADLINE_MS) {
        Serial.printf("WEB: запись оборвана, %u мс без прогресса\n",
                      (unsigned)stall);
        _currentClient.stop();
        break;
      }
      if (!stalledLogged && stall > WEB_SEND_STALL_LOG_MS) {
        stalledLogged = true;
        Serial.printf("WEB: отправка застопорилась %u мс\n", (unsigned)stall);
      }
      fd_set set;
      struct timeval tv;
      FD_ZERO(&set);
      FD_SET(fd, &set);
      tv.tv_sec = 0;
      tv.tv_usec = WEB_SEND_SLICE_MS * 1000;
      int ready = ::select(fd + 1, nullptr, &set, nullptr, &tv);
      if (ready < 0) {
        _currentClient.stop();
        break;
      }
      if (ready == 0) {
        continue; // срез прошел впустую: deadline проверится вверху цикла
      }
      int res = ::send(fd, b + sent, l - sent, MSG_DONTWAIT);
      if (res > 0) {
        sent += (size_t)res;
        lastProgress = millis();
        continue;
      }
      if (res < 0 && (errno == EAGAIN || errno == EWOULDBLOCK ||
                      errno == EINTR)) {
        continue; // буфер сокета полон: снова ждем готовность срезом select
      }
      _currentClient.stop();
      break;
    }
    return sent;
  }

  // На ESP32 флеш отображена в адресное пространство: запись из PROGMEM
  // идет тем же путем, копия не нужна.
  size_t _currentClientWrite_P(PGM_P b, size_t l) override {
    return _currentClientWrite((const char*)b, l);
  }
};

static MaskServer server(WEB_PORT);
static float batteryVoltage = 0.0;
static bool vbatOk = true;      // есть ли канал ADC на пине АКБ (из main)
static uint32_t apRestartAt = 0; // время отложенного перезапуска AP, 0 - не запланирован
static uint32_t otaRestartAt = 0; // время отложенной перезагрузки после OTA, 0 - не запланирована
static String otaError;          // ошибка OTA, пустая - ошибки нет (живет от UPLOAD_FILE_START до ответа)
static bool otaStarted = false;  // приходил UPLOAD_FILE_START (было multipart-поле с файлом)
static bool otaRefused = false;  // запрос отвергнут на старте (уже запланирована перезагрузка), finish ответит 503
static bool otaHeaderChecked = false; // заголовок образа по первой порции уже проверен
static bool otaOriginOk = true;  // Origin запроса /update допустим (проверяется на первом чанке)

// Мьютекс общего состояния (правило - в шапке namespace): создается в
// begin до server.begin и старта webTask, при отказе создания веб не
// запускается вовсе - обращения всегда идут под живым мьютексом.
static SemaphoreHandle_t stateMtx = nullptr;

// Телеметрия цикла loop: loopTask отмечает каждую итерацию в
// noteLoopIteration, /api/state отдает максимум разрыва между итерациями
// за окно LOOP_GAP_WINDOW_MS. Число показывает стопоры loop в цифрах.
static const uint32_t LOOP_GAP_WINDOW_MS = 60000; // окно жизни максимума, мс
static uint32_t loopGapMax = 0;
static uint32_t loopGapWindowStart = 0;

// Имена отслеживаемых событий WiFi для диагностики поднятия радио (A25).
static const char* wifiEventName(arduino_event_id_t e) {
  switch (e) {
    case ARDUINO_EVENT_WIFI_READY: return "WIFI_READY";
    case ARDUINO_EVENT_WIFI_AP_START: return "AP_START";
    case ARDUINO_EVENT_WIFI_AP_STOP: return "AP_STOP";
    case ARDUINO_EVENT_WIFI_AP_STACONNECTED: return "AP_STACONNECTED";
    case ARDUINO_EVENT_WIFI_AP_STADISCONNECTED: return "AP_STADISCONNECTED";
    case ARDUINO_EVENT_WIFI_AP_STAIPASSIGNED: return "AP_STAIPASSIGNED";
    case ARDUINO_EVENT_WIFI_AP_PROBEREQRECVED: return "AP_PROBEREQRECVED";
    case ARDUINO_EVENT_WIFI_AP_GOT_IP6: return "AP_GOT_IP6";
    default: return "OTHER";
  }
}

// Лог всех событий WiFi: по монитору видно, поднялось ли радио и стучатся ли
// клиенты (проб-запросы ловятся как AP_PROBEREQRECVED).
static void onWifiEvent(arduino_event_id_t event) {
  // A37: проб-запросы сыпятся потоком и на каждый malloc-ится строка лога,
  // поэтому это событие пишется не чаще раза в AP_PROBE_LOG_PERIOD_MS
  static uint32_t lastProbeLog = 0;
  if (event == ARDUINO_EVENT_WIFI_AP_PROBEREQRECVED &&
      millis() - lastProbeLog < AP_PROBE_LOG_PERIOD_MS) {
    return;
  }
  if (event == ARDUINO_EVENT_WIFI_AP_PROBEREQRECVED) {
    lastProbeLog = millis();
  }
  Serial.printf("[WiFi] событие: %s (%d)\n", wifiEventName(event), (int)event);
}

// Экранирование символов для вставки строки в JSON.
static String jsonEscape(const String& s) {
  String out;
  out.reserve(s.length() + 4);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if ((uint8_t)c < 0x20) {
      out += ' ';
    } else {
      out += c;
    }
  }
  return out;
}

// Обрезка строки до maxBytes байт по границе целых UTF-8 символов.
// Символ, не влезающий целиком, отбрасывается вместе со своими байтами:
// валидные завершающие байты не стираются и каскада обрезок не возникает.
static String cutUtf8(const String& s, size_t maxBytes) {
  if (s.length() <= maxBytes) return s;
  size_t cut = 0; // конец последнего полного символа в пределах лимита
  size_t i = 0;
  while (i < s.length()) {
    uint8_t c = (uint8_t)s[i];
    size_t len = 1;
    if (c >= 0xF0) len = 4;
    else if (c >= 0xE0) len = 3;
    else if (c >= 0xC0) len = 2;
    // обрыв последовательности (байты 0x80-0xBF) считаем однобайтовым мусором
    if (i + len > s.length() || i + len > maxBytes) break;
    i += len;
    cut = i;
  }
  return s.substring(0, cut);
}

// Замена управляющих байтов (< 0x20) пробелами: перевод строки и прочий
// мусор не должны резать историю и рендериться шрифтом.
static String sanitizeText(const String& in) {
  String out;
  out.reserve(in.length());
  for (size_t i = 0; i < in.length(); i++) {
    out += ((uint8_t)in[i] < 0x20) ? ' ' : in[i];
  }
  return out;
}

// Строка состоит только из цифр и не длиннее 4 знаков (разбор числовых id).
static bool isDigits(const String& s) {
  if (s.length() == 0 || s.length() > 4) return false;
  for (size_t i = 0; i < s.length(); i++) {
    if (!isdigit((unsigned char)s[i])) return false;
  }
  return true;
}

// Проверка Origin на POST-запросах: при наличии заголовка он должен
// указывать на адрес маски. Отсутствие заголовка не блокирует (curl, интеграции).
static bool originAllowed() {
  if (!server.hasHeader("Origin")) return true;
  String origin = server.header("Origin");
  origin.toLowerCase();
  String expected = "http://" + WiFi.softAPIP().toString();
  return origin == expected;
}

// Общие проверки POST: Origin и размер тела.
static bool postAllowed() {
  if (!originAllowed()) {
    server.send(403, "application/json", "{\"ok\":false,\"error\":\"Недопустимый Origin\"}");
    return false;
  }
  if (server.hasHeader("Content-Length")) {
    long len = server.header("Content-Length").toInt();
    if (len > HTTP_MAX_BODY) {
      server.send(413, "application/json", "{\"ok\":false,\"error\":\"Тело запроса слишком большое\"}");
      return false;
    }
  }
  return true;
}

static void sendOk(bool ok, const char* error = "") {
  String s = "{\"ok\":";
  s += ok ? "true" : "false";
  if (!ok && error[0]) {
    s += ",\"error\":\"";
    s += jsonEscape(error);
    s += "\"";
  }
  s += "}";
  server.send(ok ? 200 : 400, "application/json", s);
}

static void handleState() {
  // Сборка под stateMtx (Modes/batteryVoltage/loopGapMax - общие с loopTask),
  // отправка - после освобождения.
  String s;
  {
    StateGuard guard;
    s = "{\"fw\":\"";
    s += FW_VERSION;
    s += "\",\"mode\":";
    s += String(Modes::getMode());
    s += ",\"modename\":\"";
    s += jsonEscape(Modes::getModeName());
    s += "\",\"pic\":";
    s += String(Modes::getPic());
    s += ",\"picname\":\"";
    s += jsonEscape(Modes::getPicName());
    s += "\",\"text\":\"";
    s += jsonEscape(Modes::getText());
    s += "\",\"vbat\":";
    s += String(batteryVoltage, VBAT_DECIMALS);
    // работоспособность датчика АКБ: без него страница показывает "Нет датчика"
    s += ",\"vbatok\":";
    s += vbatOk ? "1" : "0";
    s += ",\"ssid\":\"";
    s += AP_SSID;
    // лимиты для страницы: единый источник значений вместо дублей в JS
    s += "\",\"maxlen\":";
    s += String(TEXT_BUFFER_SIZE - 1);
    s += ",\"passmin\":";
    s += String(AP_PASS_MIN);
    s += ",\"passmax\":";
    s += String(AP_PASS_MAX);
    s += ",\"histsize\":";
    s += String(HISTORY_MAX);
    s += ",\"picmode\":";
    s += String(MODE_PIC);
    s += ",\"vlow\":";
    s += String(VBAT_LOW_V, 1);
    s += ",\"speed\":";
    s += String(Modes::getSpeed(), 2);
    s += ",\"speedmin\":";
    s += String(ANIM_SPEED_MIN, 2);
    s += ",\"speedmax\":";
    s += String(ANIM_SPEED_MAX, 2);
    s += ",\"speedstep\":";
    s += String(ANIM_SPEED_STEP, 2);
    // максимум разрыва итераций loop за окно: телеметрия стопоров loop
    s += ",\"maxloopgap\":";
    s += String(loopGapMax);
    s += "}";
  }
  server.send(200, "application/json", s);
}

static void handleMode() {
  if (!postAllowed()) return;
  String idStr = server.arg("id");
  if (!isDigits(idStr)) {
    sendOk(false, "Некорректный идентификатор режима");
    return;
  }
  long id = idStr.toInt();
  const char* error = nullptr; // отказ заполняется под мьютексом, ответ - вне его
  if (id >= MODE_COUNT) {
    error = "Недопустимый режим";
  } else {
    StateGuard guard; // Modes - только под stateMtx
    if (id == MODE_PIC) {
      String pic = server.arg("pic");
      // пустой pic (кнопка "Картинка" шлет только id), next и prev: сначала
      // вход в режим картинки с текущим индексом - кадр показывается, режим
      // и индекс сохраняются в NVS даже при постороннем режиме (A18, A21)
      if (pic.length() == 0 || pic == "next" || pic == "prev") {
        Modes::setPic(Modes::getPic());
        if (pic == "next") Modes::nextPic();
        else if (pic == "prev") Modes::prevPic();
      } else if (!isDigits(pic)) {
        error = "Некорректный индекс картинки";
      } else if (pic.toInt() >= Modes::getPicCount()) {
        error = "Недопустимый индекс картинки";
      } else {
        Modes::setPic((uint8_t)pic.toInt());
      }
    } else {
      Modes::setMode((uint8_t)id);
    }
  }
  sendOk(error == nullptr, error == nullptr ? "" : error);
}

static void handleText() {
  if (!postAllowed()) return;
  String text = sanitizeText(server.arg("text"));
  text.trim();
  if (text.length() == 0) {
    sendOk(false, "Пустая фраза");
    return;
  }
  text = cutUtf8(text, TEXT_BUFFER_SIZE - 1);
  {
    StateGuard guard; // Modes/Storage - только под stateMtx
    Modes::setText(text);
    Storage::pushHistory(text);
    // "Запустить" и тап по истории сразу показывают строку: включаем режим
    // текста (постоянный, попадает в NVS как текущий) (A17)
    Modes::setMode(MODE_TEXT);
  }
  sendOk(true);
}

static void handleHistory() {
  String raw;
  {
    StateGuard guard; // Storage - только под stateMtx
    raw = Storage::getHistory();
  }
  String s = "[";
  int start = 0;
  bool first = true;
  while (start < (int)raw.length()) {
    int end = raw.indexOf('\n', start);
    String line = (end < 0) ? raw.substring(start) : raw.substring(start, end);
    if (line.length() > 0) {
      if (!first) s += ',';
      s += '"';
      s += jsonEscape(line);
      s += '"';
      first = false;
    }
    if (end < 0) break;
    start = end + 1;
  }
  s += "]";
  server.send(200, "application/json", s);
}

static void handlePassword() {
  if (!postAllowed()) return;
  String pass = server.arg("pass");
  if (pass.length() < AP_PASS_MIN || pass.length() > AP_PASS_MAX) {
    sendOk(false, "Пароль должен быть от 8 до 63 символов");
    return;
  }
  for (size_t i = 0; i < pass.length(); i++) {
    uint8_t c = (uint8_t)pass[i];
    if (c < AP_PASS_CHAR_MIN || c > AP_PASS_CHAR_MAX) {
      sendOk(false, "Только печатные ASCII-символы");
      return;
    }
  }
  {
    StateGuard guard; // Storage - только под stateMtx
    Storage::setApPass(pass);
  }
  // перезапуск AP отложен: сначала клиенту уходит ответ о смене пароля.
  // без softAPdisconnect: просто повторный softAP с новым паролем.
  apRestartAt = millis() + AP_RESTART_DELAY_MS;
  sendOk(true);
}

// Установка множителя скорости анимаций: число в допустимом диапазоне,
// округляется до ANIM_SPEED_STEP и пишется в NVS через Modes::setSpeed.
static void handleSpeed() {
  if (!postAllowed()) return;
  // аргумент живет в локальной String: c_str() от временной строки из
  // server.arg("speed") указывал бы на уже освобожденный буфер (A28)
  String speedArg = server.arg("speed");
  const char* c = speedArg.c_str();
  char* end = nullptr;
  float v = strtof(c, &end);
  if (end == c || (end != nullptr && *end != '\0') || !isfinite(v)) {
    sendOk(false, "Скорость должна быть числом");
    return;
  }
  if (v < ANIM_SPEED_MIN || v > ANIM_SPEED_MAX) {
    String e = "Скорость от ";
    e += String(ANIM_SPEED_MIN, 2);
    e += " до ";
    e += String(ANIM_SPEED_MAX, 2);
    sendOk(false, e.c_str());
    return;
  }
  v = roundf(v / ANIM_SPEED_STEP) * ANIM_SPEED_STEP;
  float applied;
  {
    StateGuard guard; // Modes - только под stateMtx
    Modes::setSpeed(v);
    applied = Modes::getSpeed();
  }
  String s = "{\"ok\":true,\"speed\":";
  s += String(applied, 2);
  s += "}";
  server.send(200, "application/json", s);
}

// Человекочитаемое описание ошибки Update: русская расшифровка кода,
// исходная строка Update.errorString() добавляется в скобках для точности.
static String updateErrorRu() {
  String s;
  switch (Update.getError()) {
    case UPDATE_ERROR_OK: s = "нет ошибки"; break;
    case UPDATE_ERROR_WRITE: s = "ошибка записи во flash"; break;
    case UPDATE_ERROR_ERASE: s = "ошибка стирания flash"; break;
    case UPDATE_ERROR_READ: s = "ошибка чтения flash"; break;
    case UPDATE_ERROR_SPACE: s = "не хватает места в OTA-партиции"; break;
    case UPDATE_ERROR_SIZE: s = "образ не помещается в партицию"; break;
    case UPDATE_ERROR_STREAM: s = "обрыв потока данных"; break;
    case UPDATE_ERROR_MD5: s = "контрольная сумма не сошлась"; break;
    case UPDATE_ERROR_MAGIC_BYTE: s = "файл не похож на прошивку ESP32"; break;
    case UPDATE_ERROR_ACTIVATE: s = "не удалось выбрать OTA-партицию"; break;
    case UPDATE_ERROR_NO_PARTITION: s = "нет свободной OTA-партиции"; break;
    case UPDATE_ERROR_BAD_ARGUMENT: s = "некорректные параметры записи"; break;
    case UPDATE_ERROR_ABORT: s = "обновление прервано"; break;
    default: s = "неизвестная ошибка"; break;
  }
  s += " (";
  s += Update.errorString();
  s += ")";
  return s;
}

// ===== Сторожевой таймер приема прошивки (A91) =====
// Разбор multipart идет в webTask: библиотечный _uploadReadByte ждет байт от
// клиента без таймаута, подвисшая или оборванная передача навсегда вешает
// задачу. Одноразовый esp_timer перезапускается каждым колбэком порций;
// если порций нет дольше OTA_WATCHDOG_MS - перезагрузка: образ еще не
// активирован, маска поднимается на старой прошивке.
static esp_timer_handle_t otaWatchdog = nullptr;

static void otaWatchdogExpired(void* arg) {
  (void)arg;
  Serial.println("OTA: передача зависла, перезагрузка по сторожевому таймеру");
  Serial.flush(); // хвост лога уходит в USB CDC до сброса
  esp_restart();
}

// Запуск или перезапуск одноразового таймера (в IDF 4.4 нет esp_timer_restart,
// поэтому стоп + новый старт). Остановка не идущего таймера - не ошибка.
static void otaWatchdogKick() {
  if (!otaWatchdog) {
    esp_timer_create_args_t args = {};
    args.callback = otaWatchdogExpired;
    args.dispatch_method = ESP_TIMER_TASK;
    args.name = "ota_watchdog";
    args.skip_unhandled_events = false;
    if (esp_timer_create(&args, &otaWatchdog) != ESP_OK) {
      otaWatchdog = nullptr;
      return; // без сторожа загрузка продолжает работать как раньше
    }
  }
  esp_timer_stop(otaWatchdog);
  esp_timer_start_once(otaWatchdog, (uint64_t)OTA_WATCHDOG_MS * 1000ULL);
}

static void otaWatchdogCancel() {
  if (otaWatchdog) esp_timer_stop(otaWatchdog);
}

// ===== Проверка заголовка образа (A90a, A92) =====
// Смещения по структурам esp_app_format.h: esp_image_header_t (24 байта)
// открывает образ magic-байтом 0xE9 и полем chip_id (у ESP32-C3 -
// ESP_CHIP_ID_ESP32C3), за ним 8 байт заголовка первого сегмента, с offset
// 0x20 в DROM лежит дескриптор приложения esp_app_desc_t с magic_word
// ESP_APP_DESC_MAGIC_WORD. Проверяется по первой порции до записи во flash.
static const size_t OTA_APP_DESC_OFFSET =
    sizeof(esp_image_header_t) + sizeof(esp_image_segment_header_t);

static bool otaImageHeaderOk(const uint8_t* buf, size_t len) {
  if (len < OTA_APP_DESC_OFFSET + sizeof(uint32_t)) return false; // порции WRITE всегда HTTP_UPLOAD_BUFLEN, это страховка
  esp_image_header_t hdr;
  memcpy(&hdr, buf, sizeof(hdr)); // packed-структура, копирование без выравнивания
  if (hdr.magic != ESP_IMAGE_HEADER_MAGIC) return false;
  if (hdr.chip_id != (esp_chip_id_t)ESP_CHIP_ID_ESP32C3) return false;
  uint32_t magicWord = (uint32_t)buf[OTA_APP_DESC_OFFSET] |
                       ((uint32_t)buf[OTA_APP_DESC_OFFSET + 1] << 8) |
                       ((uint32_t)buf[OTA_APP_DESC_OFFSET + 2] << 16) |
                       ((uint32_t)buf[OTA_APP_DESC_OFFSET + 3] << 24);
  return magicWord == (uint32_t)ESP_APP_DESC_MAGIC_WORD;
}

// Прием файла прошивки: колбэки выполняются в webTask БЕЗ мьютекса состояния -
// Modes/Storage/batteryVoltage здесь не трогаются (только Update и ответы),
// захват был бы бессмысленной блокировкой loopTask на все время записи flash.
// WebServer сам разбирает multipart и отдает порции
// по HTTP_UPLOAD_BUFLEN, здесь они пишутся в свободную OTA-партицию.
// /update - единственный POST без лимита HTTP_MAX_BODY (EXEMPT): тело любого
// размера стримится чанками во flash и целиком в оперативке не хранится,
// postAllowed() для него не вызывается. Origin проверяется на первом чанке,
// чтобы отвергнутое тело вообще не писалось во flash (читается в никуда).
// Заголовок образа (0xE9, chip_id ESP32-C3, дескриптор приложения) сверяется
// по первой порции WRITE до записи во flash; файлы меньше OTA_MIN_IMAGE_SIZE
// отбраковываются в END - end(true) активировал бы мусор (A90).
static void handleUpdateUpload() {
  HTTPUpload& upload = server.upload();
  if (upload.status == UPLOAD_FILE_ABORTED) {
    // обрыв разбора тела обрабатывается первым, до любых отказных выходов:
    // ответа клиенту не будет, сессия закрывается и состояние сбрасывается
    // целиком, чтобы ничего не протекло в следующий запрос (A93, A97)
    Serial.println("OTA: передача прервана");
    if (Update.isRunning()) Update.end(false); // шла запись - освободить буфер
    otaWatchdogCancel();
    otaStarted = false;
    otaError = "";
    otaRefused = false;
    otaHeaderChecked = false;
    otaOriginOk = true;
    return;
  }
  if (upload.status == UPLOAD_FILE_START) {
    otaStarted = true;
    otaError = "";
    otaRefused = false;
    otaHeaderChecked = false;
    otaWatchdogKick(); // A91: arm при старте файла, дальше живет на колбэках
    if (otaRestartAt != 0) {
      // перезагрузка после прошлой загрузки уже запланирована: новая сессия
      // не начинается, тело пропускается, finish ответит 503 (A93)
      otaRefused = true;
      Serial.println("OTA: отказ, перезагрузка уже запланирована");
      return;
    }
    otaOriginOk = originAllowed();
    if (!otaOriginOk) {
      Serial.println("OTA: отказ, недопустимый Origin");
      return;
    }
    if (Update.isRunning()) {
      // незакрытая прошлая сессия (обрыв без finish): освобождаем ее буфер
      Serial.println("OTA: прошлый прием не закрыт, сброс сессии Update");
      Update.abort();
    }
    Serial.printf("OTA: прием файла %s\n", upload.filename.c_str());
    if (!Update.begin(UPDATE_SIZE_UNKNOWN)) {
      otaError = "Не удалось начать запись: " + updateErrorRu();
    }
    return;
  }
  // WRITE и END: сторож перезапускается до отказных выходов (A97). Пришел
  // колбэк - передача идет, а не висит: отказный путь (перезагрузка уже
  // запланирована, чужой Origin, отбракованный заголовок), который долго
  // докачивается телом, маску не ребутает. Сторож срабатывает только когда
  // колбэки перестают приходить вовсе - реально зависший сокет.
  otaWatchdogKick();
  if (otaRefused || !otaOriginOk) return; // запрос уже отвергнут, чанки пропускаются
  if (otaError.length() > 0) {
    if (Update.isRunning()) Update.end(false);
    return;
  }
  if (upload.status == UPLOAD_FILE_WRITE) {
    if (!otaHeaderChecked) {
      // первая порция файла: до записи во flash сверяем заголовок образа
      otaHeaderChecked = true;
      if (!otaImageHeaderOk(upload.buf, upload.currentSize)) {
        Serial.println("OTA: заголовок образа не сошелся, запись отменена");
        otaError = "Файл не является прошивкой ESP32-C3";
        Update.end(false);
        return;
      }
    }
    if (Update.write(upload.buf, upload.currentSize) != upload.currentSize) {
      otaError = "Ошибка записи: " + updateErrorRu();
      Update.end(false);
    }
  } else if (upload.status == UPLOAD_FILE_END) {
    Serial.printf("OTA: принято %u байт\n", (unsigned)upload.totalSize);
    if (upload.totalSize < OTA_MIN_IMAGE_SIZE) {
      // меньше секторного буфера Update: ни один сектор не доходит до flash,
      // end(true) писал бы из несуществующего skip-буфера и активировал мусор
      otaError = "Файл слишком мал для прошивки";
      Update.end(false);
    }
  }
}

// Финал /update: вызывается после разбора всего тела. multipart-запрос
// приходит сюда после upload-колбэков; не-multipart тело (curl без
// Content-Type multipart, пустое тело) доходит сюда напрямую по
// OtaRequestHandler с canRaw() = false и получает 400 (A89). Успех - конец
// записи, JSON с FW_VERSION и отложенная перезагрузка (существующий
// millis-механизм отложенных действий, как у перезапуска AP): за
// OTA_REBOOT_DELAY_MS ответ успевает уйти, обрыв соединения при
// перезагрузке страница переживает повторными опросами /api/state.
static void handleUpdateFinish() {
  otaWatchdogCancel(); // тело разобрано целиком, сторож больше не нужен (A91)
  bool ok = false;
  if (otaRefused) {
    server.send(503, "application/json", "{\"ok\":false,\"error\":\"Идет перезагрузка\"}");
  } else if (!otaOriginOk || !originAllowed()) {
    server.send(403, "application/json", "{\"ok\":false,\"error\":\"Недопустимый Origin\"}");
  } else if (otaError.length() > 0) {
    Serial.printf("OTA: ошибка: %s\n", otaError.c_str());
    sendOk(false, otaError.c_str());
  } else if (!otaStarted) {
    // multipart-поля с файлом не было: не тот Content-Type или пустое тело
    sendOk(false, "Ожидается multipart/form-data с файлом прошивки");
  } else if (Update.progress() == 0) {
    // ни один сектор не дошел до flash: end(true) писал бы из несуществующего
    // skip-буфера и активировал пустой образ (A90c)
    if (Update.isRunning()) Update.end(false);
    sendOk(false, "Данные прошивки не записаны");
  } else if (!Update.end(true)) {
    String e = "Не удалось завершить запись: " + updateErrorRu();
    Serial.printf("OTA: ошибка: %s\n", e.c_str());
    sendOk(false, e.c_str());
  } else {
    ok = true;
  }
  otaStarted = false; // состояние сессии живет ровно один запрос (A93)
  otaError = "";
  otaRefused = false;
  otaHeaderChecked = false;
  otaOriginOk = true; // отказ Origin не наследуется следующими запросами
  if (!ok) return;
  Serial.printf("OTA: образ записан, версия %s, перезагрузка через %u мс\n",
                FW_VERSION, (unsigned)OTA_REBOOT_DELAY_MS);
  otaRestartAt = millis() + OTA_REBOOT_DELAY_MS;
  String s = "{\"ok\":true,\"fw\":\"";
  s += FW_VERSION;
  s += "\"}";
  server.send(200, "application/json", s);
}

// Маршрут /update через свой обработчик (A89): у FunctionRequestHandler
// (server.on с upload-колбэком) canRaw() = true для POST, и не-multipart
// тело уходит в raw-ветку _parseRequest, где upload-колбэк зовется при
// не созданном _currentUpload - разыменование нуля и паника. Этот обработчик
// отвечает только за POST /update: upload-колбэк вызывается исключительно
// из multipart-разбора (там _currentUpload уже создан), raw-ветка запрещена,
// не-multipart тело читается библиотекой как обычное и попадает в
// handleUpdateFinish с ответом 400.
class OtaRequestHandler : public RequestHandler {
public:
  bool canHandle(HTTPMethod method, String uri) override {
    return method == HTTP_POST && uri == "/update";
  }
  bool canUpload(String uri) override {
    return uri == "/update";
  }
  bool canRaw(String) override {
    return false;
  }
  bool handle(WebServer&, HTTPMethod, String) override {
    handleUpdateFinish();
    return true;
  }
  void upload(WebServer&, String, HTTPUpload&) override {
    handleUpdateUpload();
  }
};

// ETag страницы по RFC 9110: значение тега идет в двойных кавычках,
// содержимое - версия прошивки.
static const char PAGE_ETAG[] = "\"" FW_VERSION "\"";

// Сверка If-None-Match с PAGE_ETAG: точное равенство, слабая форма W/"..."
// и список тегов через запятую считаются совпадением (слабый префикс и
// посторонние теги из списка игнорируются), "*" - любой вариант, у нас
// он один.
static bool etagMatches(const String& inm) {
  if (inm.length() == 0) return false;
  if (inm == "*") return true;
  if (inm == PAGE_ETAG) return true;
  String weak = "W/";
  weak += PAGE_ETAG;
  if (inm == weak) return true;
  return inm.indexOf(PAGE_ETAG) >= 0; // тег среди перечисленных в списке
}

// Страница отдается одной записью с Content-Length вместо chunked-цикла из
// десятков записей: меньше шансов упереться в ждущий сокет, нет копирования
// тела чанками в оперативке. Кеш: ETag по версии прошивки, при совпадении
// If-None-Match уходит 304 без тела - повторные визиты не качают страницу.
static void sendPage() {
  const size_t total = sizeof(PAGE) - 1; // без завершающего нуля
  // no-cache, а не max-age: браузер каждый визит присылает If-None-Match,
  // и совпавший ETag превращает ответ в 304 без тела - трафик тот же, а
  // после OTA или правок страницы клиент гарантированно получает свежую
  // версию вместо застрявшей на сутки закешированной.
  server.sendHeader("Cache-Control", "no-cache");
  server.sendHeader("ETag", PAGE_ETAG);
  if (etagMatches(server.header("If-None-Match"))) {
    server.send(304, "text/html", ""); // тело не нужно: клиент возьмет из кеша
    return;
  }
  server.setContentLength(total);
  server.send_P(200, "text/html", PAGE); // единственная запись тела ответа
}

// Применение пониженной TX-мощности против просадок питания при старте
// радио (A30): WiFiGenericClass::setTxPower без AP_STARTED_BIT молча
// возвращает false, поэтому сначала ждем событие старта и применяем
// мощность только при установленном бите. Вызывается и повторно после
// перезапуска AP со смененным паролем.
static void applyTxPower() {
  if (!WiFi.waitStatusBits(AP_STARTED_BIT, AP_START_WAIT_MS)) {
    Serial.print("AP: событие старта не пришло за ");
    Serial.print(AP_START_WAIT_MS);
    Serial.println(" мс, мощность TX не применялась");
    return;
  }
  bool txOk = WiFi.setTxPower((wifi_power_t)WIFI_TX_POWER);
  // getTxPower возвращает четверти dBm, печатаем в dBm (A43): 34 -> 8.5 dBm
  Serial.printf("AP: setTxPower(%d qdBm)=%d, фактическая %.1f dBm\n",
                WIFI_TX_POWER, txOk ? 1 : 0, (double)WiFi.getTxPower() / 4.0);
}

static void webTask(void*); // цикл задачи сервера, определен после service()

// Чистый конфиг AP перед WiFi.softAP: фреймворковый softAP собирает
// wifi_config_t на стеке БЕЗ обнуления и при несовпадении сравниваемых
// полей применяет ее целиком - вместе с мусором неинициализированных
// байтов. Здесь конфиг обнуляется и заполняется ровно теми полями, что
// пишет WiFiAP.cpp 2.0.17 (ssid, ssid_len, password, authmode,
// pairwise_cipher, channel, max_connection, beacon_interval, ssid_hidden,
// ftm_responder): после этого softAP видит совпадение и свой set_config с
// мусором не выполняет.
static bool applyCleanApConfig(const char* apPass) {
  wifi_config_t conf;
  memset(&conf, 0, sizeof(conf)); // никакого мусора в неизменяемых полях
  strlcpy((char*)conf.ap.ssid, AP_SSID, sizeof(conf.ap.ssid));
  conf.ap.ssid_len = strlen(AP_SSID);
  strlcpy((char*)conf.ap.password, apPass, sizeof(conf.ap.password));
  conf.ap.channel = AP_CHANNEL;
  conf.ap.authmode = WIFI_AUTH_WPA2_PSK;     // пароль всегда задан (>= 8 символов)
  conf.ap.pairwise_cipher = WIFI_CIPHER_TYPE_CCMP; // TKIP выключен, как в WiFiAP.cpp
  conf.ap.ssid_hidden = 0;
  conf.ap.max_connection = 4;
  conf.ap.beacon_interval = 100;
  conf.ap.ftm_responder = false;
  esp_err_t err = esp_wifi_set_config(WIFI_IF_AP, &conf);
  if (err != ESP_OK) {
    Serial.printf("AP: чистый конфиг не применен, err=%d\n", (int)err);
    return false;
  }
  return true;
}

void begin(const String& apPass) {
  // обработчик регистрируется до WiFi.mode: в лог попадут и WIFI_READY,
  // и события поднятия AP (A25)
  WiFi.onEvent(onWifiEvent);
  bool modeOk = WiFi.mode(WIFI_AP);
  Serial.printf("AP: WiFi.mode(WIFI_AP)=%d\n", modeOk);
  applyCleanApConfig(apPass.c_str()); // без мусора в конфиге, см. функцию выше
  bool apOk = WiFi.softAP(AP_SSID, apPass.c_str(), AP_CHANNEL);
  // пароль не печатается: только его длина
  Serial.printf("AP: softAP=%d ssid=%s ch=%d mac=%s passlen=%u\n",
                apOk ? 1 : 0, AP_SSID, (int)WiFi.channel(),
                WiFi.softAPmacAddress().c_str(), (unsigned)apPass.length());
  if (apOk) {
    // TX-мощность - только после подтверждения старта AP (A30)
    applyTxPower();
  } else {
    Serial.println("AP: не удалось запустить точку доступа");
  }
  Serial.print("AP: ");
  Serial.print(AP_SSID);
  Serial.print("  IP: ");
  Serial.println(WiFi.softAPIP());

  // без внутренней задержки в handleClient: webTask крутится сам, delay(1)
  // ему не нужен
  server.enableDelay(false);
  static const char* collectList[] = {"Content-Length", "Origin", "If-None-Match"};
  server.collectHeaders(collectList, 3);

  server.on("/", HTTP_GET, sendPage);
  server.on("/api/state", HTTP_GET, handleState);
  server.on("/api/mode", HTTP_POST, handleMode);
  server.on("/api/text", HTTP_POST, handleText);
  server.on("/api/history", HTTP_GET, handleHistory);
  server.on("/api/password", HTTP_POST, handlePassword);
  server.on("/api/speed", HTTP_POST, handleSpeed);
  // OTA-загрузка идет через OtaRequestHandler (A89): handle() - финал запроса,
  // upload() - чанки multipart-тела, см. класс выше
  server.addHandler(new OtaRequestHandler());
  server.onNotFound([]() {
    server.send(404, "application/json", "{\"ok\":false,\"error\":\"Не найдено\"}");
  });

  // Мьютекс состояния: без него обработчики webTask остались бы без защиты
  // - веб не запускается вовсе (ни сервер, ни задача), маска продолжает
  // работать режимами и батареей из loopTask.
  stateMtx = xSemaphoreCreateMutex();
  if (stateMtx == nullptr) {
    Serial.println("WEB: не создан мьютекс состояния, веб-интерфейс отключен");
    return;
  }
  server.begin();

  // Задача веб-сервера: весь HTTP (отдача страницы, API, OTA) уходит из
  // loopTask, маска не застывает на время отдачи страницы. Приоритет 1 -
  // как у loopTask, справедливое деление тактов; стек 8192 байт хватает
  // на разбор multipart OTA. webTask живет до перезагрузки, хендл не нужен.
  if (xTaskCreate(webTask, "web", 8192, nullptr, 1, nullptr) != pdPASS) {
    Serial.println("WEB: не создана задача webTask, веб-интерфейс недоступен");
  }
}

void service() {
  // отложенная перезагрузка после OTA: JSON об успехе уже ушел клиенту
  if (otaRestartAt != 0 && (int32_t)(millis() - otaRestartAt) >= 0) {
    otaRestartAt = 0;
    Serial.println("OTA: перезагрузка маски");
    Serial.flush(); // хвост лога уходит в USB CDC до сброса
    esp_restart();
  }
  // отложенный перезапуск AP: ответ о смене пароля уже отправлен клиенту
  if (apRestartAt != 0 && (int32_t)(millis() - apRestartAt) >= 0) {
    apRestartAt = 0;
    String pass;
    {
      StateGuard guard; // Storage - только под stateMtx
      pass = Storage::getApPass(); // пароль не печатается в Serial
    }
    applyCleanApConfig(pass.c_str()); // и здесь без мусора в конфиге
    if (!WiFi.softAP(AP_SSID, pass.c_str(), AP_CHANNEL)) {
      Serial.println("AP: не удалось применить новый пароль");
    } else {
      applyTxPower(); // после перезапуска AP мощность применяется заново (A30)
    }
  }
  // периодический статус AP в Serial (A25): живой контроль из монитора
  static uint32_t statusTimer = 0;
  if (millis() - statusTimer >= AP_STATUS_PERIOD_MS) {
    statusTimer = millis();
    Serial.printf("AP: mode=%d ip=%s clients=%d\n", (int)WiFi.getMode(),
                  WiFi.softAPIP().toString().c_str(),
                  (int)WiFi.softAPgetStationNum());
  }
  server.handleClient();
}

// Цикл задачи webTask: обслуживание сервера + короткая уступка такта,
// чтобы loopTask и задача развертки матрицы не голодали между запросами.
static void webTask(void*) {
  for (;;) {
    service();
    vTaskDelay(pdMS_TO_TICKS(2));
  }
}

void setBatteryVoltage(float v) {
  // вызывается из loopTask под stateMtx: batteryVoltage читается в
  // handleState тоже под мьютексом (правило состояния)
  batteryVoltage = v;
}

// Флаг работоспособности ADC на пине АКБ, выставляется из main при старте:
// без него /api/state отдавал бы бессмысленные 0.00 В (A31).
void setVbatOk(bool ok) {
  // вызывается один раз из setup до старта webTask: мьютекс не нужен
  vbatOk = ok;
}

// Отметка итерации loop: максимум разрыва между итерациями за окно
// LOOP_GAP_WINDOW_MS уходит в /api/state как maxloopgap (телеметрия
// стопоров). Вызывается из loopTask под stateMtx.
void noteLoopIteration() {
  uint32_t now = millis();
  static uint32_t prev = now; // первая итерация дает разрыв 0
  uint32_t gap = now - prev;
  prev = now;
  if (now - loopGapWindowStart >= LOOP_GAP_WINDOW_MS) {
    loopGapWindowStart = now;
    loopGapMax = 0; // окно кончилось: старый максимум не висит вечно
  }
  if (gap > loopGapMax) loopGapMax = gap;
}

void stateLock() {
  if (stateMtx) xSemaphoreTake(stateMtx, portMAX_DELAY);
}

void stateUnlock() {
  if (stateMtx) xSemaphoreGive(stateMtx);
}

} // namespace WebUi

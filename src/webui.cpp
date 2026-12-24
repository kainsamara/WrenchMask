#include <WiFi.h>
#include <WebServer.h>
#include "webui.h"
#include "page.h"
#include "config.h"
#include "modes.h"
#include "storage.h"
#include <math.h>
#include <stdlib.h>

// Точка доступа и API. JSON собирается вручную конкатенацией строк.

namespace WebUi {

static WebServer server(WEB_PORT);
static float batteryVoltage = 0.0;
static bool vbatOk = true;      // есть ли канал ADC на пине АКБ (из main)
static uint32_t apRestartAt = 0; // время отложенного перезапуска AP, 0 - не запланирован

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
  String s = "{\"mode\":";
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
  s += "}";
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
  if (id >= MODE_COUNT) {
    sendOk(false, "Недопустимый режим");
    return;
  }
  if (id == MODE_PIC) {
    String pic = server.arg("pic");
    // пустой pic (кнопка "Картинка" шлет только id), next и prev: сначала
    // вход в режим картинки с текущим индексом - кадр показывается, режим
    // и индекс сохраняются в NVS даже при постороннем режиме (A18, A21)
    if (pic.length() == 0 || pic == "next" || pic == "prev") {
      Modes::setPic(Modes::getPic());
      if (pic == "next") Modes::nextPic();
      else if (pic == "prev") Modes::prevPic();
    } else {
      if (!isDigits(pic)) {
        sendOk(false, "Некорректный индекс картинки");
        return;
      }
      long p = pic.toInt();
      if (p >= Modes::getPicCount()) {
        sendOk(false, "Недопустимый индекс картинки");
        return;
      }
      Modes::setPic((uint8_t)p);
    }
  } else {
    Modes::setMode((uint8_t)id);
  }
  sendOk(true);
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
  Modes::setText(text);
  Storage::pushHistory(text);
  // "Запустить" и тап по истории сразу показывают строку: включаем режим
  // текста (постоянный, попадает в NVS как текущий) (A17)
  Modes::setMode(MODE_TEXT);
  sendOk(true);
}

static void handleHistory() {
  String raw = Storage::getHistory();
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
  Storage::setApPass(pass);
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
  Modes::setSpeed(v);
  String s = "{\"ok\":true,\"speed\":";
  s += String(Modes::getSpeed(), 2);
  s += "}";
  server.send(200, "application/json", s);
}

// Страница отдается чанками: полная копия PAGE в оперативке не создается.
static void sendPage() {
  const size_t total = sizeof(PAGE) - 1; // без завершающего нуля
  server.setContentLength(CONTENT_LENGTH_UNKNOWN);
  server.send(200, "text/html", "");
  char chunk[HTTP_PAGE_CHUNK + 1];
  for (size_t off = 0; off < total; off += HTTP_PAGE_CHUNK) {
    size_t len = (total - off > HTTP_PAGE_CHUNK) ? HTTP_PAGE_CHUNK : (total - off);
    memcpy(chunk, PAGE + off, len);
    server.sendContent(chunk, len);
  }
  server.sendContent(""); // признак конца chunked-ответа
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

void begin(const String& apPass) {
  // обработчик регистрируется до WiFi.mode: в лог попадут и WIFI_READY,
  // и события поднятия AP (A25)
  WiFi.onEvent(onWifiEvent);
  bool modeOk = WiFi.mode(WIFI_AP);
  Serial.printf("AP: WiFi.mode(WIFI_AP)=%d\n", modeOk);
  bool apOk = WiFi.softAP(AP_SSID, apPass.c_str());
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

  // без внутренней задержки в handleClient: loop не блокируется
  server.enableDelay(false);
  static const char* collectList[] = {"Content-Length", "Origin"};
  server.collectHeaders(collectList, 2);

  server.on("/", HTTP_GET, sendPage);
  server.on("/api/state", HTTP_GET, handleState);
  server.on("/api/mode", HTTP_POST, handleMode);
  server.on("/api/text", HTTP_POST, handleText);
  server.on("/api/history", HTTP_GET, handleHistory);
  server.on("/api/password", HTTP_POST, handlePassword);
  server.on("/api/speed", HTTP_POST, handleSpeed);
  server.onNotFound([]() {
    server.send(404, "application/json", "{\"ok\":false,\"error\":\"Не найдено\"}");
  });
  server.begin();
}

void handleClient() {
  // отложенный перезапуск AP: ответ о смене пароля уже отправлен клиенту
  if (apRestartAt != 0 && (int32_t)(millis() - apRestartAt) >= 0) {
    apRestartAt = 0;
    String pass = Storage::getApPass(); // пароль не печатается в Serial
    if (!WiFi.softAP(AP_SSID, pass.c_str())) {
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

void setBatteryVoltage(float v) {
  batteryVoltage = v;
}

// Флаг работоспособности ADC на пине АКБ, выставляется из main при старте:
// без него /api/state отдавал бы бессмысленные 0.00 В (A31).
void setVbatOk(bool ok) {
  vbatOk = ok;
}

} // namespace WebUi

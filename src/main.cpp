#include <Arduino.h>
#include "config.h"
#include "display.h"
#include "keys.h"
#include "modes.h"
#include "storage.h"
#include "webui.h"
#include <esp_system.h>

// WrenchMask 2.0: LED-маска на ESP32-C3 SuperMini с веб-интерфейсом.
// Миграция прошивки 1.6 с AVR+HC-05: Bluetooth заменен на WiFi AP.
// Матрица и кнопки перенесены с доработками под ESP32 (удержание строк
// при мультиплексировании, антидребезг и settling), а анимации пересчитаны
// со счетчика циклов loop на тайминги millis(). Развертка матрицы идет
// в отдельной задаче с двойной буферизацией: loop больше не сканирует
// строки сам, поэтому HTTP-обработка не рвет кадры и не гасит матрицу.

// Клавиатура: драйв-пин и пять сенсоров в позиционном порядке 1.6 (11,9,7,8,6)
static Keys KB(PIN_KEYS_DRIVE, PIN_KEYS_SENSE_1, PIN_KEYS_SENSE_2,
               PIN_KEYS_SENSE_3, PIN_KEYS_SENSE_4, PIN_KEYS_SENSE_5);

static uint32_t batteryTimer = 0; // время последнего опроса АКБ
static bool vbatAdcOk = true;     // на пине VBAT есть канал ADC

// Опрос делителя напряжения и расчет напряжения АКБ.
static float readBattery() {
  // не-ADC пин: analogRead всегда 0, это не разряд, а отсутствие канала
  if (!vbatAdcOk) return 0.0;
  int raw = analogRead(PIN_VBAT);
  return raw / VBAT_ADC_MAX * VBAT_VREF * (VBAT_R1 + VBAT_R2) / VBAT_R2;
}

static void batteryService() {
  if (!vbatAdcOk) return; // контроль АКБ отключен, ложный lowbatt исключен
  if (millis() - batteryTimer < VBAT_PERIOD_MS) return;
  batteryTimer = millis();
  float v = readBattery();
  WebUi::setBatteryVoltage(v);
  if (v <= VBAT_LOW_V) {
    Modes::triggerLowBatt(); // мигание значком батареи с возвратом в режим
  }
}

void setup() {
  Serial.begin(SERIAL_BAUD);
  // диагностика старта (A25): логи ESP-IDF в USB CDC и причина сброса.
  // Отдельный вызов esp_log_level_set не нужен: уровень INFO вырезан на
  // компиляции ядра и вызов ничего не менял (A33).
  Serial.setDebugOutput(true);
  Serial.println("WrenchMask");
  // дата сборки берется из макросов компилятора: описание приложения в OTADATA
  // могло нести дату сборки ядра, а не этой прошивки (A34). Версия - из
  // FW_VERSION, чтобы по монитору было видно, какая прошивка поднялась (A94)
  Serial.printf("BOOT v%s rst=%d build=%s %s\n", FW_VERSION,
                (int)esp_reset_reason(), __DATE__, __TIME__);

  Display::begin();
  Storage::begin();
  Modes::begin();
  KB.begin(KEY_HOLD_MS);

  // ADC на C3 есть только на GPIO0-4 (A26): без канала вольтметр отключается
  vbatAdcOk = digitalPinToAnalogChannel(PIN_VBAT) >= 0;
  if (vbatAdcOk) {
    analogReadResolution(VBAT_ADC_BITS);
    analogSetPinAttenuation(PIN_VBAT, ADC_11db);
    batteryTimer = millis() - VBAT_PERIOD_MS; // первый замер сразу в loop
  } else {
    Serial.println("VBAT: пин без ADC, контроль АКБ отключен");
  }
  WebUi::setVbatOk(vbatAdcOk); // страница без датчика не покажет фейковый вольтаж

  WebUi::begin(Storage::getApPass());
}

void loop() {
  // Правило stateMtx (см. webui.h): работа с Modes/Storage/batteryVoltage -
  // только под мьютексом, вторая сторона - обработчики webTask. Один блок
  // на всю итерацию: клавиши, батарея и сервис режимов атомарны друг
  // относительно друга и относительно веб-запросов.
  {
    WebUi::StateGuard guard;
    WebUi::noteLoopIteration(); // телеметрия maxloopgap для /api/state
    KB.read();
    if (KB.justPressed()) {
      Modes::onKeyShort(KB.getNum);
    } else if (KB.isHold()) {
      Modes::onKeyLong(KB.getNum);
    }

    batteryService();
    Modes::service();
  }
  // Веб-сервер обслуживает своя задача webTask (см. webui.cpp), развертку
  // матрицы - задача Display: loop не блокируется ни HTTP, ни сканированием.
}

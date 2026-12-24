#include <Arduino.h>
#include "config.h"
#include "display.h"
#include "keys.h"
#include "modes.h"
#include "storage.h"
#include "webui.h"

// WrenchMask 2.0: LED-маска на ESP32-C3 SuperMini с веб-интерфейсом.
// Миграция прошивки 1.6 с AVR+HC-05: Bluetooth заменен на WiFi AP.
// Матрица и кнопки перенесены с доработками под ESP32 (удержание строк
// при мультиплексировании, антидребезг и settling), а анимации пересчитаны
// со счетчика циклов loop на тайминги millis(): в 1.6 главная анимация
// шла по счетчику циклов (круги проверялись первыми, за период после
// крестов выполнялся один сдвиг буфера), здесь фазы разведены таймерами
// и сдвигов в фазе несколько.

// Клавиатура: драйв-пин и пять сенсоров в позиционном порядке 1.6 (11,9,7,8,6)
static Keys KB(PIN_KEYS_DRIVE, PIN_KEYS_SENSE_1, PIN_KEYS_SENSE_2,
               PIN_KEYS_SENSE_3, PIN_KEYS_SENSE_4, PIN_KEYS_SENSE_5);

static uint32_t batteryTimer = 0; // время последнего опроса АКБ

// Опрос делителя напряжения и расчет напряжения АКБ.
static float readBattery() {
  int raw = analogRead(PIN_VBAT);
  return raw / VBAT_ADC_MAX * VBAT_VREF * (VBAT_R1 + VBAT_R2) / VBAT_R2;
}

static void batteryService() {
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
  Serial.println("WrenchMask 2.0");

  Display::begin();
  Storage::begin();
  Modes::begin();
  KB.begin(KEY_HOLD_MS);

  analogReadResolution(VBAT_ADC_BITS);
  analogSetPinAttenuation(PIN_VBAT, ADC_11db);
  batteryTimer = millis() - VBAT_PERIOD_MS; // первый замер сразу в loop

  WebUi::begin(Storage::getApPass());
}

void loop() {
  KB.read();
  if (KB.justPressed()) {
    Modes::onKeyShort(KB.getNum);
  } else if (KB.isHold()) {
    Modes::onKeyLong(KB.getNum);
  }

  batteryService();
  Modes::service();
  Display::draw();
  WebUi::handleClient();
}

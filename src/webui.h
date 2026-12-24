#pragma once
#include <Arduino.h>

// Веб-интерфейс: точка доступа WiFi, HTTP сервер и API.

namespace WebUi {

void begin(const String& apPass); // запуск точки доступа и сервера
void handleClient();              // обработка запросов, вызывать из loop
void setBatteryVoltage(float v);  // актуальное напряжение АКБ для /api/state
void setVbatOk(bool ok);          // есть ли канал ADC на пине АКБ (нет датчика - не врать вольтажом)

} // namespace WebUi

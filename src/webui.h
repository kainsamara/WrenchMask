#pragma once
#include <Arduino.h>

// Веб-интерфейс: точка доступа WiFi, HTTP сервер и API. Запросы обрабатывает
// собственная задача webTask (см. webui.cpp), из loop сервер не вызывается.

namespace WebUi {

void begin(const String& apPass); // запуск точки доступа, сервера и задачи webTask
void service();                   // обслуживание сервера и отложенных действий (вызывает webTask)
void setBatteryVoltage(float v);  // актуальное напряжение АКБ для /api/state (вызов под stateLock)
void setVbatOk(bool ok);          // есть ли канал ADC на пине АКБ (нет датчика - не врать вольтажом)
void noteLoopIteration();         // отметка итерации loop: телеметрия maxloopgap в /api/state

// Мьютекс общего состояния. Правило: любые обращения к Modes::, Storage::
// и batteryVoltage из любой задачи - только между stateLock/stateUnlock.
// loopTask берет мьютекс на блок keys + Modes::service + batteryService,
// обработчики webTask - на время работы с состоянием; сеть под мьютексом
// не делается.
void stateLock();
void stateUnlock();

// RAII-захват мьютекса состояния: освобождение гарантировано при любом выходе.
class StateGuard {
public:
  StateGuard() { stateLock(); }
  ~StateGuard() { stateUnlock(); }
  StateGuard(const StateGuard&) = delete;
  StateGuard& operator=(const StateGuard&) = delete;
};

} // namespace WebUi

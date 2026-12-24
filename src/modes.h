#pragma once
#include <Arduino.h>

// Режимы работы маски. Все анимации считаются от millis(), без блокирующих delay.

enum Mode : uint8_t {
  MODE_MAIN = 0,    // главная анимация: кресты, блэк-ауты, полосы, нули по циклу
  MODE_TEXT,        // бегущая строка
  MODE_MIMIMI,      // мигание линий с возвратом в прежний режим
  MODE_MIMIMIG,     // короткая вспышка с возвратом в прежний режим
  MODE_ALERT,       // мигание восклицаний
  MODE_QUESTION,    // мигание знаков вопроса
  MODE_HEARTS,      // пульс сердец
  MODE_GOAT,        // статичная картинка GoGoat
  MODE_FUCK,        // статичная картинка FuckYou
  MODE_SPARES,      // статичная картинка скобок
  MODE_PIC,         // картинка из таблицы по индексу
  MODE_LOWBATT,     // предупреждение о разряде батареи
  MODE_COUNT
};

namespace Modes {

void begin();               // загрузка сохраненного режима и фразы из NVS
void service();             // обслуживание текущего режима, вызывать из loop
void setMode(uint8_t mode); // установка режима с сохранением в NVS
uint8_t getMode();
const char* getModeName();
void setPic(uint8_t pic);   // выбор картинки для MODE_PIC с сохранением
uint8_t getPic();
uint8_t getPicCount();      // число картинок в таблице
const char* getPicName();
void nextPic();             // следующая картинка
void prevPic();             // предыдущая картинка
void nextMode();            // листание вперед: режим картинок (кнопка 5)
void prevMode();            // листание назад (длинное нажатие 4)
void setText(const String& text); // новая фраза бегущей строки с сохранением в NVS
const char* getText();
void setSpeed(float speed);  // множитель скорости анимаций с сохранением в NVS
float getSpeed();
void triggerLowBatt();      // запуск предупреждения о разряде из модуля батареи
void onKeyShort(uint8_t keyNum); // короткое нажатие кнопки 1-5
void onKeyLong(uint8_t keyNum);  // длинное нажатие кнопки 1-5

} // namespace Modes

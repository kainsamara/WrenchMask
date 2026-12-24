#pragma once
#include <Arduino.h>

// Хранилище настроек в NVS через Preferences.

namespace Storage {

void begin();                       // открытие пространства имен NVS
String getApPass();                 // пароль точки доступа (или дефолт)
void setApPass(const String& pass); // сохранить пароль точки доступа
String getText();                   // текущая фраза бегущей строки (или дефолт)
void setText(const String& text);   // сохранить фразу
uint8_t getMode();                  // сохраненный режим
uint8_t getPic();                   // сохраненный индекс картинки
void setMode(uint8_t mode);         // сохранить режим
void setPic(uint8_t pic);           // сохранить индекс картинки
float getSpeed();                  // множитель скорости анимаций (или дефолт)
void setSpeed(float speed);        // сохранить множитель скорости анимаций
String getHistory();                // история фраз, строки через \n, свежие сверху
void pushHistory(const String& text); // новая фраза сверху, дубликат поднимается

} // namespace Storage

#pragma once
#include <Arduino.h>
#include "config.h"

// Вывод на LED-матрицу через сдвиговые регистры.
// Двойная буферизация: режимы формируют очередной кадр в buff (back),
// задача развертки непрерывно показывает front. Кадр попадает на экран
// только свапом буферов между проходами развертки, поэтому рваных
// кадров не бывает в принципе.
// copy и shift перенесены из Wrench Mask 1.6 без изменения логики.

namespace Display {

// Буфер записи кадра (back): сюда режимы пишут очередной кадр.
extern uint8_t (*buff)[MATRIX_BYTES];

void begin();    // настройка пинов регистров и запуск задачи развертки
void present();  // кадр в buff сформирован полностью: передать задаче развертки
void copy(uint8_t dst[MATRIX_ROWS][MATRIX_BYTES], const uint8_t src[MATRIX_ROWS][MATRIX_BYTES]);
void shift();  // сдвиг буфера записи на один пиксель влево

} // namespace Display

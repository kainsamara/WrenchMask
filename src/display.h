#pragma once
#include <Arduino.h>
#include "config.h"

// Вывод на LED-матрицу через сдвиговые регистры.
// Буфер, draw, copy и shift перенесены из Wrench Mask 1.6 без изменения логики.

namespace Display {

// Буфер матрицы: 10 строк по 3 байта колонок.
extern uint8_t buff[MATRIX_ROWS][MATRIX_BYTES];

void begin();  // настройка пинов регистров
void draw();   // вывод буфера в регистры (мультиплексирование строк)
void copy(uint8_t dst[MATRIX_ROWS][MATRIX_BYTES], const uint8_t src[MATRIX_ROWS][MATRIX_BYTES]);
void shift();  // сдвиг буфера на один пиксель влево

} // namespace Display

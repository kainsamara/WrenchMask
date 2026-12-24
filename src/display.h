#pragma once
#include <Arduino.h>
#include "config.h"

// Вывод на LED-матрицу через сдвиговые регистры.
// copy и shift перенесены из Wrench Mask 1.6 без изменения логики,
// draw дополнен удержанием строки и гашением после последней строки
// (в 1.6 то же самое давала длительная пересылка байтов на AVR).

namespace Display {

// Буфер матрицы: 10 строк по 3 байта колонок.
extern uint8_t buff[MATRIX_ROWS][MATRIX_BYTES];

void begin();  // настройка пинов регистров
void draw();   // вывод буфера в регистры (мультиплексирование строк)
void copy(uint8_t dst[MATRIX_ROWS][MATRIX_BYTES], const uint8_t src[MATRIX_ROWS][MATRIX_BYTES]);
void shift();  // сдвиг буфера на один пиксель влево

} // namespace Display

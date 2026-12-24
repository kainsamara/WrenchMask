#include "display.h"

// ---------------------- А ТУТ НАЧИНАЕТСЯ МАГИЯ ОТ НЕМЕЗИДЫ -----------------
// Логика вывода перенесена из Wrench Mask 1.6 без изменений.

namespace Display {

uint8_t buff[MATRIX_ROWS][MATRIX_BYTES] = {0}; // массив для LED матрицы

void begin() {
  pinMode(PIN_MATRIX_DATA, OUTPUT);
  pinMode(PIN_MATRIX_SH, OUTPUT);
  pinMode(PIN_MATRIX_ST, OUTPUT);
  digitalWrite(PIN_MATRIX_ST, LOW);
}

// Программный shiftOut вместо Arduino-версии: одинаковый код для любого пина.
static void shiftOutByte(uint8_t dataPin, uint8_t clockPin, uint8_t bitOrder, uint8_t value) {
  for (uint8_t i = 0; i < 8; i++) {
    if (bitOrder == LSBFIRST) {
      digitalWrite(dataPin, value & 0x01);
      value >>= 1;
    } else {
      digitalWrite(dataPin, value & 0x80);
      value <<= 1;
    }
    digitalWrite(clockPin, HIGH);
    digitalWrite(clockPin, LOW);
  }
}

void copy(uint8_t dst[MATRIX_ROWS][MATRIX_BYTES], const uint8_t src[MATRIX_ROWS][MATRIX_BYTES]) {
  for (int i = 0; i < MATRIX_ROWS; i++)
    for (int j = 0; j < MATRIX_BYTES; j++)
      dst[i][j] = src[i][j];
}

void draw() {
  for (int i = 0; i < MATRIX_ROWS; i++) {
    digitalWrite(PIN_MATRIX_ST, LOW);
    // 2 байта выбора строки: инвертированный one-hot
    shiftOutByte(PIN_MATRIX_DATA, PIN_MATRIX_SH, LSBFIRST, ~(0b00000001 << (15 - i)));
    shiftOutByte(PIN_MATRIX_DATA, PIN_MATRIX_SH, MSBFIRST, ~(0b00000001 << i));
    // 3 байта колонок
    for (int j = 2; j >= 0; j--) {
      shiftOutByte(PIN_MATRIX_DATA, PIN_MATRIX_SH, LSBFIRST, buff[i][j]);
    }
    digitalWrite(PIN_MATRIX_ST, HIGH);
  }
}

void shift() {
  for (int i = 0; i < MATRIX_ROWS; i++) {
    buff[i][0] = buff[i][0] << 1;
    buff[i][0] = buff[i][0] | (buff[i][1] >> 7);
    buff[i][1] = buff[i][1] << 1;
    buff[i][1] = buff[i][1] | (buff[i][2] >> 7);
    buff[i][2] = buff[i][2] << 1;
  }
}

} // namespace Display

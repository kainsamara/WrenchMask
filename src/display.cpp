#include "display.h"

// ---------------------- А ТУТ НАЧИНАЕТСЯ МАГИЯ ОТ НЕМЕЗИДЫ -----------------
// copy, shift и формат пересылки байтов перенесены из Wrench Mask 1.6.
// Мультиплексирование строк дополнено явным удержанием и гашением.

namespace Display {

uint8_t buff[MATRIX_ROWS][MATRIX_BYTES] = {0}; // массив для LED матрицы

// Программный shiftOut вместо Arduino-версии: одинаковый код для любого пина.
static void shiftOutByte(uint8_t dataPin, uint8_t clockPin, uint8_t bitOrder, uint8_t value) {
  for (uint8_t i = 0; i < 8; i++) {
    if (bitOrder == LSBFIRST) {
      digitalWrite(dataPin, (value & 0x01) ? HIGH : LOW);
      value >>= 1;
    } else {
      digitalWrite(dataPin, (value & 0x80) ? HIGH : LOW);
      value <<= 1;
    }
    digitalWrite(clockPin, HIGH);
    digitalWrite(clockPin, LOW);
  }
}

// Защелкивание состояния "все строки выключены": ни одна строка матрицы
// не светит вне своего слота мультиплексирования.
static void latchBlank() {
  digitalWrite(PIN_MATRIX_ST, LOW);
  // 2 байта выбора строки: 0xFF = ни одна не выбрана
  shiftOutByte(PIN_MATRIX_DATA, PIN_MATRIX_SH, LSBFIRST, 0xFF);
  shiftOutByte(PIN_MATRIX_DATA, PIN_MATRIX_SH, MSBFIRST, 0xFF);
  // 3 байта колонок обнулены
  for (int j = MATRIX_BYTES - 1; j >= 0; j--) {
    shiftOutByte(PIN_MATRIX_DATA, PIN_MATRIX_SH, LSBFIRST, 0);
  }
  digitalWrite(PIN_MATRIX_ST, HIGH);
}

void begin() {
  pinMode(PIN_MATRIX_DATA, OUTPUT);
  pinMode(PIN_MATRIX_SH, OUTPUT);
  pinMode(PIN_MATRIX_ST, OUTPUT);
  digitalWrite(PIN_MATRIX_ST, LOW);
  latchBlank(); // сразу пустой кадр: случайное состояние регистров не светит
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
    shiftOutByte(PIN_MATRIX_DATA, PIN_MATRIX_SH, LSBFIRST, ~(0b00000001 << (MATRIX_SELECT_BITS - 1 - i)));
    shiftOutByte(PIN_MATRIX_DATA, PIN_MATRIX_SH, MSBFIRST, ~(0b00000001 << i));
    // 3 байта колонок
    for (int j = MATRIX_BYTES - 1; j >= 0; j--) {
      shiftOutByte(PIN_MATRIX_DATA, PIN_MATRIX_SH, LSBFIRST, buff[i][j]);
    }
    digitalWrite(PIN_MATRIX_ST, HIGH);
    delayMicroseconds(MATRIX_ROW_HOLD_US); // строка горит только в своем слоте
  }
  latchBlank(); // после последней строки ни одна строка не светит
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

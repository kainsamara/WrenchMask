#include "display.h"
#include <atomic>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

// ---------------------- А ТУТ НАЧИНАЕТСЯ МАГИЯ ОТ НЕМЕЗИДЫ -----------------
// copy, shift и формат пересылки байтов перенесены из Wrench Mask 1.6.
// Мультиплексирование строк дополнено явным удержанием и гашением.

// Непрерывная развертка обязательна: матрица - динамическая индикация,
// каждый светодиод горит только в слоте своей строки. Любая пауза между
// проходами (раньше loop блокировался HTTP-обработкой) гасит матрицу
// и дает мерцание. Поэтому проходы делает отдельная задача с приоритетом
// выше loopTask: задержки loop на картинку больше не влияют.
// Содержимое меняется только свапом front/back МЕЖДУ проходами: во время
// прохода задача читает front, а loop в это время не имеет к нему доступа.
// Подмена данных посреди прохода показала бы рваный кадр.

namespace Display {

static uint8_t frames[2][MATRIX_ROWS][MATRIX_BYTES]; // два кадровых буфера

static uint8_t (*front)[MATRIX_BYTES] = frames[0]; // читает задача развертки
uint8_t (*buff)[MATRIX_BYTES] = frames[1];         // пишет loopTask (back)

static std::atomic<bool> frameReady{false}; // back сформирован и ждет свапа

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

// Один проход развертки: 10 строк тем же побайтовым протоколом, что и в 1.6
// (2 байта инвертированного one-hot выбора строки, 3 байта колонок,
// защелкивание и удержание строки в ее слоте).
static void scanFrame(const uint8_t (*frame)[MATRIX_BYTES]) {
  for (int i = 0; i < MATRIX_ROWS; i++) {
    digitalWrite(PIN_MATRIX_ST, LOW);
    // 2 байта выбора строки: инвертированный one-hot
    shiftOutByte(PIN_MATRIX_DATA, PIN_MATRIX_SH, LSBFIRST, ~(0b00000001 << (MATRIX_SELECT_BITS - 1 - i)));
    shiftOutByte(PIN_MATRIX_DATA, PIN_MATRIX_SH, MSBFIRST, ~(0b00000001 << i));
    // 3 байта колонок
    for (int j = MATRIX_BYTES - 1; j >= 0; j--) {
      shiftOutByte(PIN_MATRIX_DATA, PIN_MATRIX_SH, LSBFIRST, frame[i][j]);
    }
    digitalWrite(PIN_MATRIX_ST, HIGH);
    delayMicroseconds(MATRIX_ROW_HOLD_US); // строка горит только в своем слоте
  }
  latchBlank(); // после последней строки ни одна строка не светит
}

// Задача развертки: бесконечный цикл проходов фиксированного периода.
// Свап буферов делается только здесь и только между проходами; loopTask
// узнает о свапе по сбросу флага.
static void displayTask(void*) {
  TickType_t lastWake = xTaskGetTickCount(); // отсчет периода от старта задачи
  for (;;) {
    // Свап под атомарным exchange: флаг гасят той же операцией и задача,
    // и таймаут present(), поэтому ровно одна из сторон получает true (A48)
    if (frameReady.exchange(false)) {
      uint8_t (*tmp)[MATRIX_BYTES] = front;
      front = buff;
      buff = tmp;
      // после свапа back снова принадлежит loopTask
    }
    scanFrame(front);
    // Фиксированный период прохода вместо vTaskDelay(1): тот квантовал
    // период тиком (4-5 мс с дрожанием), скважность строк прыгала - риск
    // подмаргивания. vTaskDelayUntil держит точный такт 200 Гц (A51)
    vTaskDelayUntil(&lastWake, pdMS_TO_TICKS(MATRIX_REFRESH_MS));
  }
}

void begin() {
  pinMode(PIN_MATRIX_DATA, OUTPUT);
  pinMode(PIN_MATRIX_SH, OUTPUT);
  pinMode(PIN_MATRIX_ST, OUTPUT);
  digitalWrite(PIN_MATRIX_ST, LOW);
  latchBlank(); // сразу пустой кадр: случайное состояние регистров не светит
  // пустой кадр в оба буфера: до первого present() задача показывает front
  memset(frames, 0, sizeof(frames));
  if (xTaskCreate(displayTask, "display", 2048, nullptr, 2, nullptr) != pdPASS) {
    // Задача не создана: матрица не обновится, но прошивка жива - веб и кнопки
    // работают, present() при мертвой задаче честно таймаутится (A53)
    Serial.println("display: задача развертки не создана, матрица не обновится");
  }
}

// Кадр в buff сформирован полностью: помечаем его готовым и ждем, пока
// задача развертки заберет его свапом. Без ожидения loop мог бы начать
// писать следующий кадр в back, пока тот еще ждет показа, и свап отдал бы
// задаче полусформированный кадр. Ожидание не дольше одного прохода
// развертки; таймаут страхует loop от зависшей задачи (кнопки и веб
// продолжают работать, картинка просто перестает обновляться).
void present() {
  static const uint32_t TIMEOUT_MS = 100;
  frameReady.store(true);
  uint32_t waitStart = millis();
  while (frameReady.load()) {
    if (millis() - waitStart > TIMEOUT_MS) {
      // Таймаут: гасим флаг тем же атомарным exchange, что и свап в задаче.
      // Именно exchange закрывает гонку "таймаут против свапа": флаг атомарно
      // забирает ровно одна сторона. Если нам вернулся true - задача флаг
      // не забирала, свапа не было, buff по-прежнему принадлежит loopTask
      // и в него можно писать следующий кадр. Если false - свап успел
      // произойти прямо в момент таймаута, буфер уже сменился. Plain-запись
      // false без exchange рассинхронила бы протокол: мы погасили бы флаг
      // поверх свапа, следующий present() вернулся бы мгновенно, и loop
      // писал бы в буфер, который вот-вот отдадут задаче (A48).
      frameReady.exchange(false);
      break;
    }
    delay(1); // пропуск такта: задача развертки успевает сделать свап
  }
}

void copy(uint8_t dst[MATRIX_ROWS][MATRIX_BYTES], const uint8_t src[MATRIX_ROWS][MATRIX_BYTES]) {
  for (int i = 0; i < MATRIX_ROWS; i++)
    for (int j = 0; j < MATRIX_BYTES; j++)
      dst[i][j] = src[i][j];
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

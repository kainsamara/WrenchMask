#pragma once

// WrenchMask 2.0 - все константы проекта.
// Пины под распиновку ESP32-C3 SuperMini.

// ===== Общее =====
#define SERIAL_BAUD 115200     // скорость USB CDC-порта
#define UTF8_CYR_LEAD_1 208    // старший байт UTF-8 кириллицы (D0)
#define UTF8_CYR_LEAD_2 209    // старший байт UTF-8 кириллицы (D1)

// ===== Пины =====
#define PIN_MATRIX_DATA 4   // данные сдвиговых регистров матрицы (в 1.6 это пин 2)
#define PIN_MATRIX_SH   3   // тактирование сдвига (SH) (в 1.6 это пин 4)
#define PIN_MATRIX_ST   2   // защелка (ST) (в 1.6 это пин 3)
#define PIN_KEYS_DRIVE  9   // драйв-пин резистивной матрицы кнопок (в 1.6 это пин 10)
#define PIN_KEYS_SENSE_1 10 // сенсор 1 (в 1.6 это пин 11) - кнопка 2
#define PIN_KEYS_SENSE_2 8  // сенсор 2 (в 1.6 это пин 9)  - кнопка 1
#define PIN_KEYS_SENSE_3 6  // сенсор 3 (в 1.6 это пин 7)  - кнопка 4
#define PIN_KEYS_SENSE_4 7  // сенсор 4 (в 1.6 это пин 8)  - кнопка 3
#define PIN_KEYS_SENSE_5 5  // сенсор 5 (в 1.6 это пин 6)  - кнопка 5
#define PIN_VBAT 20         // средняя точка делителя напряжения АКБ; ADC только на GPIO0-4

// ===== Матрица и шрифт =====
#define MATRIX_ROWS 10       // строк матрицы
#define MATRIX_BYTES 3       // байт колонок на строку (24 колонки)
#define MATRIX_SELECT_BITS 16 // бит выбора строки в двух байтах one-hot
#define FONT_ROWS 8          // строк пикселей в глифе шрифта
#define FONT_ADVANCE_STEPS 7 // шагов вывода на глиф: 8 пикселей минус 1 разделительный

// Удержание строки матрицы после защелкивания при мультиплексировании.
// 370 мкс - фактическая скважность 1.6 на AVR: там строка светила, пока
// shiftOut пересылал 5 байтов следующей строки. Подбирается под яркость
// и отсутствие мерцания на реальном устройстве.
#define MATRIX_ROW_HOLD_US 370

// ===== WiFi и веб-интерфейс =====
#define AP_SSID "WrenchMask"        // имя точки доступа
#define AP_PASS_DEFAULT "12345678"  // пароль по умолчанию
#define AP_PASS_MIN 8               // минимальная длина пароля WPA2
#define AP_PASS_MAX 63              // максимальная длина пароля WPA2
#define AP_PASS_CHAR_MIN 0x20       // нижняя граница печатного ASCII для пароля
#define AP_PASS_CHAR_MAX 0x7E       // верхняя граница печатного ASCII для пароля
#define WEB_PORT 80                 // порт веб-сервера
#define HTTP_MAX_BODY 512           // лимит тела POST-запроса, байт
#define HTTP_PAGE_CHUNK 1024        // размер чанка отдачи страницы, байт
#define AP_RESTART_DELAY_MS 750     // задержка перезапуска AP после смены пароля, мс
// Мощность передатчика WiFi в четвертях dBm, понижена против просадок
// питания при старте радио. Требование - не выше 10 dBm, но точной ступени
// 10 dBm у драйвера нет: соседние ступени 44 = 11 dBm и 34 = 8.5 dBm,
// поэтому берем 34 - ближайшая дискретная ступень НЕ ВЫШЕ требуемых 10 dBm.
#define WIFI_TX_POWER 34
#define AP_START_WAIT_MS 1500   // ожидание события старта AP после softAP, мс
#define AP_STATUS_PERIOD_MS 5000 // период печати состояния AP в Serial из loop, мс
#define AP_PROBE_LOG_PERIOD_MS 1000 // минимальный период лога проб-запросов AP, мс

// ===== Текст бегущей строки =====
#define TEXT_BUFFER_SIZE 70          // размер буфера фразы в байтах (как в 1.6)
#define TEXT_DEFAULT "   DEDSEC   Join US   " // фраза по умолчанию

// ===== Тайминги анимаций, мс =====
// Значения стартовые, подбираются под желаемую скорость на реальном устройстве.
#define MAIN_CROSSES_MS 2400   // фаза крестов главной анимации
#define MAIN_SHIFT_STEP_MS 80  // шаг сдвига кадра главной анимации
#define MAIN_SHIFT_STEPS 12    // число сдвигов за фазу главной анимации
#define MAIN_CIRCLES_MS 1200   // фаза кругов главной анимации
#define TEXT_STEP_MS 60        // шаг прокрутки бегущей строки
#define BLINK_ON_MS 300        // картинка горит в мигающих режимах (тревога, вопрос)
#define BLINK_OFF_MS 600       // пауза в мигающих режимах
#define HEARTS_BIG_MS 300      // фаза больших сердец
#define HEARTS_MINI_MS 300     // фаза маленьких сердец
#define MIMIMI_ON_MS 150       // фаза линий в режиме мимими
#define MIMIMI_OFF_MS 100      // пауза в режиме мимими
#define MIMIMI_REPEATS 3       // число миганий в режиме мимими
#define MIMIMIG_MS 100         // длительность вспышки в режиме мига
#define LOWBATT_ON_MS 300      // значок батареи горит
#define LOWBATT_OFF_MS 600     // пауза между вспышками батареи
#define LOWBATT_REPEATS 4      // число миганий при разряде (как в 1.6)

// ===== Скорость анимаций =====
// Глобальный множитель скорости всех анимаций (период = база / множитель).
// Управляется ползунком в вебе, хранится в NVS.
#define ANIM_SPEED_DEFAULT 0.5 // множитель по умолчанию: x0.50, вдвое медленнее базы
#define ANIM_SPEED_MIN 0.25    // нижний предел ползунка
#define ANIM_SPEED_MAX 2.0     // верхний предел: выше частить миганиями небезопасно (фоточувствительность)
#define ANIM_SPEED_STEP 0.05   // шаг ползунка и округление при записи

// ===== Батарея =====
#define VBAT_ADC_BITS 12       // разрядность ADC
#define VBAT_ADC_MAX 4095.0    // максимум 12-битного ADC
#define VBAT_VREF 3.3          // опорное напряжение ADC, константа калибровки
#define VBAT_DECIMALS 2        // знаков после запятой при выводе вольтажа
#define VBAT_R1 100100.0       // точное сопротивление R1 делителя (100К)
#define VBAT_R2 9580.0         // точное сопротивление R2 делителя (10К)
#define VBAT_LOW_V 2.7         // порог разряда, В на ячейку (1S)
#define VBAT_PERIOD_MS 30000UL // период опроса АКБ

// ===== Кнопки =====
#define KEY_HOLD_MS 1000       // длительное нажатие, мс (как в 1.6)
#define KEY_DEBOUNCE_MS 25     // антидребезг: состояние принимается после стабильности, мс
#define KEY_SETTLE_US 20       // settling драйв-пина перед чтением сенсоров, мкс

// ===== Хранилище NVS =====
#define NVS_NAMESPACE "wrenchmask" // пространство имен Preferences
#define NVS_KEY_APASS "apass"      // пароль точки доступа
#define NVS_KEY_TEXT "text"        // текущая фраза
#define NVS_KEY_MODE "mode"        // текущий режим
#define NVS_KEY_PIC "pic"          // индекс текущей картинки
#define NVS_KEY_HISTORY "history"  // история фраз через \n
#define NVS_KEY_ASPEED "aspeed"    // множитель скорости анимаций
#define HISTORY_MAX 10             // максимум фраз в истории

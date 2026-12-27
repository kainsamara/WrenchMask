#pragma once

// WrenchMask 2.0 - все константы проекта. Пины под распиновку ESP32-C3 SuperMini.

// ===== Общее =====
#define FW_VERSION "2.1.0"     // версия прошивки, отображается в вебе и в OTA-бинарнике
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
#define PIN_VBAT 0          // средняя точка делителя напряжения АКБ (в 1.6 это пин A1)

// ===== Матрица и шрифт =====
#define MATRIX_ROWS 10       // строк матрицы
#define MATRIX_BYTES 3       // байт колонок на строку (24 колонки)
#define MATRIX_SELECT_BITS 16 // бит выбора строки в двух байтах one-hot
#define FONT_ROWS 8          // строк пикселей в глифе шрифта; при
                             // FONT_VERTICAL_OFFSET 1 глиф занимает строки
                             // 1-8 матрицы, строки 0 и 9 остаются пустыми (A76)
#define FONT_BOLD 0          // жирность для читаемости на LED: 0 - тонкий
                             // шрифт как в 1.6; 1 - штрихи глифов бегущей
                             // строки утолщаются вправо и по вертикали в обе
                             // стороны
#define FONT_VERTICAL_OFFSET 0 // глиф 8 строк в матрице 10: 0 - прижат к
                               // верхним строкам, как в 1.6; 1 - центрирован
                               // в 10 строках (сдвиг вниз на 1)

// Удержание строки матрицы после защелкивания при мультиплексировании.
// 370 мкс - фактическая скважность 1.6 на AVR: там строка светила, пока
// shiftOut пересылал 5 байтов следующей строки. Подбирается под яркость
// и отсутствие мерцания на реальном устройстве.
#define MATRIX_ROW_HOLD_US 370

// Период одного прохода развертки, мс: фиксированный такт 200 Гц вместо
// квантованного тиком vTaskDelay(1) (4-5 мс с дрожанием скважности строк).
// При 5 мс на проход loopTask получает ~20% CPU. Подбирается на реальном
// устройстве под яркость и отсутствие мерцания.
#define MATRIX_REFRESH_MS 5

// ===== WiFi и веб-интерфейс =====
#define AP_SSID "WrenchMask"        // имя точки доступа
#define AP_PASS_DEFAULT "12345678"  // пароль по умолчанию
#define AP_PASS_MIN 8               // минимальная длина пароля WPA2
#define AP_PASS_MAX 63              // максимальная длина пароля WPA2
#define AP_PASS_CHAR_MIN 0x20       // нижняя граница печатного ASCII для пароля
#define AP_PASS_CHAR_MAX 0x7E       // верхняя граница печатного ASCII для пароля
#define WEB_PORT 80                 // порт веб-сервера
#define HTTP_MAX_BODY 512           // лимит тела POST-запроса, байт
#define AP_RESTART_DELAY_MS 750     // задержка перезапуска AP после смены пароля, мс
#define OTA_REBOOT_DELAY_MS 1500    // задержка перезагрузки после OTA, мс: за это время ответ уходит клиенту

#define WIFI_TX_POWER 34        // Мощность передатчика WiFi понижена для стабильности
#define AP_CHANNEL 1            // канал точки доступа: 1-13, подбор на железе
#define AP_START_WAIT_MS 1500   // ожидание события старта AP после softAP, мс
#define AP_STATUS_PERIOD_MS 5000 // период печати состояния AP в Serial из webTask, мс
#define AP_PROBE_LOG_PERIOD_MS 1000 // минимальный период лога проб-запросов AP, мс

// ===== Текст бегущей строки =====
#define TEXT_BUFFER_SIZE 151          // размер буфера фразы в байтах
#define TEXT_DEFAULT "DEDSEC   Join US    " // фраза по умолчанию
#define TEXT_SCROLL_COLS 2  // На сколько светодиодов (колонок) смещается текст за один шаг TEXT_STEP_MS
static_assert(TEXT_SCROLL_COLS >= 1 && TEXT_SCROLL_COLS <= 4 &&
                  TEXT_SCROLL_COLS == (int)TEXT_SCROLL_COLS,
              "TEXT_SCROLL_COLS: целое от 1 до 4 колонок за шаг");

#define TEXT_SPACE_COLS 2 // Ширина пустого глифа
static_assert(TEXT_SPACE_COLS >= 1 && TEXT_SPACE_COLS <= 8 &&
                  TEXT_SPACE_COLS == (int)TEXT_SPACE_COLS,
              "TEXT_SPACE_COLS: целое от 1 до 8 колонок");

// ===== Тайминги анимаций, мс =====
#define MAIN_CROSSES_MIN_MS 3000    // минимум длинной фазы крестов;
#define MAIN_CROSSES_MAX_MS 7000    // максимум длинной фазы крестов;
#define MAIN_CROSSES_SECOND_MS 600  // повтор крестов после блэк-аута;
#define MAIN_ZEROS_MIN_MS 1000      // минимум фазы нулей;
#define MAIN_ZEROS_MAX_MS 3000      // максимум фазы нулей;
#define MAIN_BLANK_SHORT_MS 400     // блэк-аут после длинных крестов;
#define MAIN_BLANK_LONG_MS 600      // блэк-ауты после крестов и нулей;
#define TEXT_STEP_MS 160            // Интервал одного тика бегущей строки
#define TEXT_CLEAR_MS 400           // Пауза чистого экрана перед въездом строки
#define BLINK_ON_MS 800             // картинка горит в мигающих режимах ! ! и ? ?
#define BLINK_OFF_MS 600            // пауза в мигающих режимах
#define HEARTS_BIG_MS 600           // фаза больших сердец
#define HEARTS_MINI_MS 600          // фаза маленьких сердец
#define MIMIMI_ON_MS 1000           // фаза линий в режиме ^ ^
#define MIMIMI_OFF_MS 500           // пауза в режиме ^ ^
#define MIMIMI_REPEATS 3            // число миганий в режиме ^ ^
#define MIMIMIG_MS 1500             // длительность вспышки в режиме ~ ^
#define LOWBATT_ON_MS 500           // значок батареи горит
#define LOWBATT_OFF_MS 300          // пауза между вспышками батареи
#define LOWBATT_REPEATS 3           // число миганий при разряде

// ===== Скорость анимаций =====
// Глобальный множитель скорости всех анимаций (период = база / множитель).
// Управляется ползунком в вебе, хранится в NVS.
#define ANIM_SPEED_DEFAULT 1.0 // множитель по умолчанию
#define ANIM_SPEED_MIN 0.25    // нижний предел ползунка
#define ANIM_SPEED_MAX 3.0     // верхний предел: выше частить миганиями небезопасно (фоточувствительность)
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

// ===== OTA-загрузка =====
#define OTA_WATCHDOG_MS 30000UL    // сторожевой таймер приема прошивки, мс: без порций файла дольше этого времени маска перезагружается (библиотечный разбор multipart ждет байты без таймаута и вешает webTask)
#define OTA_MIN_IMAGE_SIZE 4096    // минимальный размер принимаемого файла прошивки, байт: короче отбраковывается до активации образа

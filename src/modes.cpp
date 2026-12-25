#include "modes.h"
#include "config.h"
#include "display.h"
#include "emoticons.h"
#include "font.h"
#include "storage.h"
#include <esp_system.h>

// Режимы работы маски. Анимации перенесены из Wrench Mask 1.6,
// счетчики итераций loop заменены на тайминги от millis().
// Кадры пишутся в back-буфер Display и отдаются задаче развертки
// вызовом present() строго после полного формирования кадра.

namespace Modes {

// Сдвиг глифа вниз не должен выводить строки глифа за пределы матрицы.
static_assert(FONT_VERTICAL_OFFSET >= 0 && FONT_VERTICAL_OFFSET <= MATRIX_ROWS - FONT_ROWS,
              "FONT_VERTICAL_OFFSET смещает глиф за пределы матрицы");

// Таблица картинок для листания и веб-выбора.
// Порядок соответствует листанию по ASCII-кодам из 1.6,
// invaders2 и invaders3 возвращены в строй сразу после invaders.
struct PicEntry {
  const char* name;
  const uint8_t (*frame)[MATRIX_BYTES];
};

static const PicEntry picTable[] = {
  {"Кресты", crosses},
  {"Круги", circles},
  {"ТЕСТ", test},
  {"О", oo},
  {"ОО", ooes},
  {"Равенства", equalz},
  {"Наклон влево", browns},
  {"Наклон вправо", brownz},
  {"Дефисы", defis},
  {"Зигзаги", zz},
  {"Точки с запятой", semicolon},
  {"Проценты", percent},
  {"Решетки", octotorp},
  {"Собаки", at},
  {"Доллары", bucks},
  {"Скобки", spares},
  {"Волны", lines},
  {"Волна", mig},
  {"Лисы", fox},
  {"Полосы", cyber},
  {"Восклицания", alert},
  {"Вопросы", questions},
  {"Пришелец", invaders},
  {"Пришелец 2", invaders2},
  {"Пришелец 3", invaders3},
  {"Пакман", pacman},
  {"Фак", fuck},
  {"Козел", goat},
  {"Сердца мини", heartsmini},
  {"Сердца", hearts},
  {"Батарея", lowbatt},
  {"Полный экран", lantern},
};

static const uint8_t PIC_COUNT = sizeof(picTable) / sizeof(picTable[0]);

static const char* const modeNames[MODE_COUNT] = {
  "Главная анимация",
  "Бегущая строка",
  "Мимими",
  "Миг",
  "Тревога",
  "Вопрос",
  "Сердца",
  "Козел",
  "Фак",
  "Скобки",
  "Картинка",
  "Батарея разряжена",
};

// ----- состояние режимов -----
static uint8_t mode = MODE_MAIN;     // текущий режим
static uint8_t baseMode = MODE_MAIN; // постоянный режим: возврат после временных анимаций
static uint8_t picIndex = 0;         // индекс картинки в таблице
static char text[TEXT_BUFFER_SIZE];  // фраза бегущей строки
static float speedMul = ANIM_SPEED_DEFAULT; // множитель скорости всех анимаций

static uint32_t phaseStart = 0;   // millis() старта текущей фазы анимации
static uint8_t phaseRepeats = 0;  // счетчик повторов временных анимаций

// Фазы главной анимации по спецификации пользователя, строго по порядку:
// длинные кресты -> блэк-аут -> повтор крестов -> блэк-аут -> нули ->
// блэк-аут -> снова кресты. Круги (кадр circles) пользователь называет
// нулями: это нолики в игре.
enum MainPhase : uint8_t {
  MAIN_PH_CROSSES_LONG,        // длинные кресты, длительность случайная
  MAIN_PH_BLANK_SHORT,         // короткий блэк-аут
  MAIN_PH_CROSSES_SECOND,      // повтор крестов
  MAIN_PH_BLANK_AFTER_CROSSES, // блэк-аут после повторных крестов
  MAIN_PH_ZEROS,               // нули (кадр circles), длительность случайная
  MAIN_PH_BLANK_AFTER_ZEROS,   // блэк-аут после нулей
};
static MainPhase mainPhase = MAIN_PH_CROSSES_LONG; // текущая фаза главной анимации
static uint32_t crossesDurMs = MAIN_CROSSES_MIN_MS; // случайная длительность крестов, базовые мс
static uint32_t zerosDurMs = MAIN_ZEROS_MIN_MS;     // случайная длительность нулей, базовые мс
static uint32_t textTimer = 0;    // время последнего шага бегущей строки
static uint8_t textCol = 0;       // номер выводимого пикселя глифа
static uint16_t textPos = 0;      // позиция символа во фразе
static uint8_t textTail = 0;      // оставшихся пустых шагов до полного выезда хвоста

// Шаг advance на глиф (A73): при жирности проход занимает 8 колонок -
// 7 видимых плюс обязательную пустую колонку 7 (бит 7 закрыта от
// растяжки), которая работает разделителем букв: утолщенные штрихи
// соседних глифов не слипаются. Тонкий шрифт идет 7 колонок
// (FONT_ADVANCE_STEPS). Проход при 8 колонках длиннее - это осознанно.
static const uint8_t fontAdvance = FONT_BOLD ? 8 : FONT_ADVANCE_STEPS;

// Фазы бегущей строки: чистый экран -> проход фразы (колонки глифов, затем
// выезд хвоста пустыми колонками) -> снова чистый экран. Очистка отделяет
// проходы друг от друга и снимает мусор с прежнего режима.
enum TextPhase : uint8_t {
  TEXT_PH_CLEAR,  // пауза чистого экрана перед въездом строки
  TEXT_PH_SCROLL, // прокрутка фразы до полного выезда
};
static TextPhase textPhase = TEXT_PH_CLEAR; // текущая фаза бегущей строки

// Признак "кадр уже на экране": кадр перерисовывается и отдается на показ
// только при реальном изменении, present() не чаще готового кадра.
static bool frameShown = false; // для статичных кадров и фаз main
static bool blinkOn = false;    // последняя показанная фаза мигающих режимов

// Временные режимы: анимации с автовозвратом в постоянный режим.
// Они не пишутся в NVS и не становятся baseMode, поэтому зацикливание
// (возврат временного режима в самого себя) исключено.
static bool isTemporaryMode(uint8_t m) {
  return m == MODE_MIMIMI || m == MODE_MIMIMIG || m == MODE_LOWBATT;
}

// Приведение базового тайминга к текущей скорости: множитель > 1 ускоряет
// анимацию (период делится), < 1 замедляет. Менее 1 мс не отдаем.
static uint32_t animMs(uint32_t base) {
  float ms = base / speedMul;
  return (ms < 1.0f) ? 1 : (uint32_t)(ms + 0.5f);
}

// Полная перерисовка кадра из таблицы картинок с передачей задаче развертки.
static void showFrame(const uint8_t (*src)[MATRIX_BYTES]) {
  Display::copy(Display::buff, src);
  Display::present();
}

// Равномерно случайная длительность в диапазоне [minMs, maxMs], базовые мс.
static uint32_t randomDuration(uint32_t minMs, uint32_t maxMs) {
  return minMs + esp_random() % (maxMs - minMs + 1);
}

// Вход в фазу главной анимации: сброс таймера фазы и флага кадра,
// для случайных по длительности фаз - новый рандом (каждый цикл свой).
static void enterMainPhase(MainPhase next) {
  mainPhase = next;
  phaseStart = millis();
  frameShown = false; // первый service() новой фазы нарисует и покажет кадр
  if (next == MAIN_PH_CROSSES_LONG) {
    crossesDurMs = randomDuration(MAIN_CROSSES_MIN_MS, MAIN_CROSSES_MAX_MS);
  } else if (next == MAIN_PH_ZEROS) {
    zerosDurMs = randomDuration(MAIN_ZEROS_MIN_MS, MAIN_ZEROS_MAX_MS);
  }
}

// Вход в фазу чистого экрана бегущей строки: пустой кадр сразу на показ,
// фраза сбрасывается на первый символ. Вызывается при входе в режим
// (вместе с resetAnimation) и после полного выезда каждого прохода.
static void enterTextClear() {
  textPhase = TEXT_PH_CLEAR;
  textTimer = millis();
  textPos = 0;
  textCol = 0;
  textTail = 0;
  Display::copy(Display::buff, zeros);
  // Отдать пустой кадр немедленно: без этого прежний кадр висел бы
  // до конца паузы очистки (A52)
  Display::present();
}

static void resetAnimation() {
  phaseRepeats = 0;
  // смена режима и сброс начинают с длинных крестов, длительность - новый рандом
  enterMainPhase(MAIN_PH_CROSSES_LONG);
  textTimer = millis();
  textCol = 0;
  textPos = 0;
  blinkOn = false;
  Display::copy(Display::buff, zeros); // текст начинается с чистого экрана
  if (mode == MODE_TEXT) {
    // Живой MODE_TEXT при любом сбросе (вход в режим кнопкой или вебом,
    // возврат из временной анимации, смена скорости) идет с фазы очистки
    enterTextClear();
  }
}

// Сброс флага перерисовки: следующий service() снова нарисует и покажет кадр.
// Нужен при смене picIndex при уже активном MODE_PIC: setMode здесь не вызывается,
// resetAnimation не проходит, и статичный кадр оставался бы прежним (A49).
static void requestRedraw() {
  frameShown = false;
}

// Сохранение состояния в NVS. Вызывается только для постоянных режимов.
static void saveState() {
  Storage::setMode(mode);
  Storage::setPic(picIndex);
}

// Завершение временной анимации: возврат в постоянный режим без записи NVS.
static void finishAnimation() {
  mode = baseMode;
  resetAnimation();
}

// Обрезка висячих lead-байтов кириллицы (D0/D1) в конце фразы (A68):
// обрыв двухбайтовой пары UTF-8 на конце в скролле сворачивал проход
// на начало, и строка крутилась вечно, без хвоста и фазы очистки.
// Если после обрезки фраза пуста - дефолтная: пустой буфер недопустим,
// getFont ушел бы за массив.
static void sanitizeTextTail() {
  size_t len = strlen(text);
  while (len > 0 && ((uint8_t)text[len - 1] == UTF8_CYR_LEAD_1 ||
                     (uint8_t)text[len - 1] == UTF8_CYR_LEAD_2)) {
    text[--len] = 0;
  }
  if (text[0] == 0) strcpy(text, TEXT_DEFAULT);
}

// Пары UTF-8 Ё (D0 81) и ё (D1 91): единственная кириллица вне блока А-я,
// рендерится собственными глифами 160/161 в конце таблицы шрифта (A74).
static bool isYoPair(uint16_t pos) {
  uint8_t lead = (uint8_t)text[pos];
  uint8_t second = (uint8_t)text[pos + 1];
  return (lead == UTF8_CYR_LEAD_1 && second == 0x81) ||
         (lead == UTF8_CYR_LEAD_2 && second == 0x91);
}

// Результат одного базового шага бегущей строки.
enum TextStep : uint8_t {
  TEXT_STEP_GO,     // шаг выполнен, тик может продолжаться
  TEXT_STEP_BREAK,  // шаг выполнен, тик завершить и отдать кадр (A68)
  TEXT_STEP_CLEARED // проход завершен, фаза очистки начата и показана
};

// Один базовый шаг бегущей строки: сдвиг экрана на колонку и вывод
// очередной колонки глифа в правый край (или пустая колонка хвоста).
// Механика состояний перенесена из service() без изменения порядка:
// исчерпание колонок глифа -> следующий символ или хвост; хвост ->
// пустые колонки до полной очистки экрана.
static TextStep textBaseStep() {
  // Сравнение >= вместо == и сброс textCol в обеих ветках: раньше после
  // последнего символа фразы textCol не сбрасывался, дорастал до
  // переполнения uint8_t, и условие == шага advance не срабатывало
  // ~15 с темноты между проходами строки (A16).
  if (textCol >= fontAdvance) {
    // Ё/ё занимают два байта UTF-8: после своего глифа сдвигаемся сразу
    // за пару, иначе младший байт пары отрисовался бы вторым знаком (A74).
    uint8_t step = isYoPair(textPos) ? 2 : 1;
    if (text[textPos + step] != 0) {
      textPos += step;
    } else {
      // последний символ фразы исчерпан: хвост выезжает шириной экрана
      textTail = MATRIX_BYTES * 8;
    }
    textCol = 0;
  }

  if (textTail > 0) {
    // Выезд хвоста: входит пустая колонка, строка покидает экран.
    textTail--;
    Display::shift();
    if (textTail == 0) {
      enterTextClear(); // хвост выехал: очистка и пауза перед новым проходом
      return TEXT_STEP_CLEARED;
    }
    return TEXT_STEP_GO;
  }

  // Кириллица UTF-8 двухбайтна. Пары Ё/ё распознаются ДО пропуска
  // lead-байта и рендерятся собственными глифами таблицы шрифта
  // (getFont код 192/193 = индексы 160/161); остальные пары D0/D1
  // выводятся младшим байтом, lead-байт пропускается (как в 1.6).
  uint8_t ch = (uint8_t)text[textPos];
  if (isYoPair(textPos)) {
    ch = ((uint8_t)text[textPos] == UTF8_CYR_LEAD_1) ? 192 : 193;
  } else if (ch == UTF8_CYR_LEAD_1 || ch == UTF8_CYR_LEAD_2) {
    textPos++;
    if (text[textPos] == 0) {
      // Защитный уровень (A68): за lead-байтом стоит терминатор - это
      // висячий хвост конца фразы, проход исчерпан. Раньше textPos
      // сворачивался на 0 и строка крутилась вечно без хвоста и CLEAR.
      // Завершаем проход: хвост, затем фаза очистки. Текущий тик
      // отрабатываем как шаг хвоста - пустая колонка со сдвигом.
      textPos = 0;
      textTail = MATRIX_BYTES * 8;
      Display::shift();
      return TEXT_STEP_BREAK;
    }
    ch = (uint8_t)text[textPos];
  }
  Display::shift();
  // Вывод очередной колонки глифа в правый край буфера. Жирность
  // (FONT_BOLD) и вертикальный сдвиг (FONT_VERTICAL_OFFSET) действуют
  // только на бегущую строку: статичные кадры emoticons нарисованы под
  // полную высоту матрицы и рендером глифов не проходят. Растяжка
  // считается по целым строкам глифа и от номера колонки не зависит,
  // поэтому строки готовятся целиком до вывода битов в буфер.
  uint8_t dil[FONT_ROWS];
  if (FONT_BOLD) {
    // Жирность без слияний (A72, A73, A77, A78, A79).
    // Горизонталь тянет штрих вправо не далее колонки 6: колонка 7
    // (бит 7) у глифа всегда пуста и при advance 8 работает настоящим
    // разделителем букв - слипание пар вроде ОО/ММ исключено (A73).
    // Вертикаль дублирует штрих вниз и вверх: свободные горизонтальные
    // кромки становятся 2px, читаемость с расстояния растет.
    uint8_t prevDil = 0; // уже растянутая строка глифа выше (для тяги вверх)
    for (int i = 0; i < FONT_ROWS; i++) {
      uint8_t let = getFont(ch, i);
      uint8_t above = (i > 0) ? getFont(ch, i - 1) : 0; // строка глифа выше
      uint8_t below = getFont(ch, i + 1);               // ниже; за 8-й строкой пусто
      uint8_t horiz = ((let << 1) & ~(let >> 1)) & 0x7F; // вправо: бит c из бита c-1
      uint8_t vertDn = above & ~below;                   // вниз: из строки i-1
      uint8_t vertUp = below & ~above;                   // вверх: из строки i+1
      // Иммунитет просветов: пиксель с горящими соседями по обе стороны
      // горизонтали или вертикали не зажигается НИ одной осью растяжки,
      // иначе вертикальная тяга заливала бы горизонтальный просвет (Ж
      // под средней чертой, И на диагонали) и наоборот. Сюда же входит
      // защита "кандидат между двумя изолированными пикселями строки"
      // (стойки Ш, колонки 1/3/5): изолированные пиксели горят, значит
      // такой кандидат - частный случай hgap, отдельная маска не нужна.
      uint8_t hgap = (let << 1) & (let >> 1); // просвет: соседи слева и справа горят
      uint8_t vgap = above & below;           // просвет: соседи сверху и снизу горят
      // Хвостики и диакритики - изолированные пиксели строки (оба соседа
      // пусты): хвостики Щ/Ц, бревис й, точки Ё/ё, стойки Ш и Т-образных
      // узлов. Хвостик отличается от штриха с продолжением: строка ЗА
      // перекладиной (below для тяги вниз, above для тяги вверх) в этом
      // столбце пуста (A79). Горизонтальные соседи маскируются только у
      // настоящих хвостиков: у стоек Т/Н/П/J перекладина утолщается
      // полностью, а хвостик Щ не срастается с утолщенной базой.
      uint8_t iso = let & ~(let << 1) & ~(let >> 1);
      uint8_t isoUp = above & ~(above << 1) & ~(above >> 1);
      uint8_t isoDn = below & ~(below << 1) & ~(below >> 1);
      uint8_t tailDn = iso & ~below; // хвостик под перекладиной сверху
      uint8_t tailUp = iso & ~above; // хвостик над перекладиной снизу
      uint8_t tailDnV = tailDn | (tailDn << 1) | (tailDn >> 1);
      uint8_t tailUpV = tailUp | (tailUp << 1) | (tailUp >> 1);
      // Диакритика строки выше (A78): изолированный пиксель, НЕ
      // продолжающийся в текущую строку (точки Ё/ё, головка j). Тяга
      // вверх не зажигает его горизонтальных соседей - иначе деталь
      // срастается с телом по диагонали (8-связность). Стойки букв
      // (Н, U, Ш) продолжаются в текущую строку и маской не задеты.
      uint8_t diaUp = isoUp & ~let;
      uint8_t diaUpV = diaUp | (diaUp << 1) | (diaUp >> 1);
      // Вертикальные тяги не подклеиваются к уже растянутым пикселям
      // соседних строк: тяга вверх - к итоговой строке выше, тяга вниз -
      // к растяжке строки ниже; иначе точка Ё срасталась бы с выросшей
      // вверх крышкой Е в один столбец.
      vertDn &= ~(((below << 1) & ~(below >> 1)) & 0x7F) & ~isoUp;
      vertUp &= ~prevDil & ~isoDn & ~diaUpV;
      let |= horiz & ~(hgap | vgap);
      let |= vertDn & ~(hgap | vgap | tailDnV);
      let |= vertUp & ~(hgap | vgap | tailUpV);
      dil[i] = let;
      prevDil = let;
    }
  } else {
    for (int i = 0; i < FONT_ROWS; i++) dil[i] = getFont(ch, i);
  }
  for (int i = 0; i < FONT_ROWS; i++) {
    Display::buff[i + FONT_VERTICAL_OFFSET][2] |= 0b00000001 & (dil[i] >> textCol);
  }
  textCol++;
  return TEXT_STEP_GO;
}

void begin() {
  strncpy(text, Storage::getText().c_str(), TEXT_BUFFER_SIZE - 1);
  text[TEXT_BUFFER_SIZE - 1] = 0;
  sanitizeTextTail(); // фраза из NVS проходит ту же обрезку хвоста (A68)
  picIndex = Storage::getPic();
  if (picIndex >= PIC_COUNT) picIndex = 0;
  mode = Storage::getMode();
  // временной или некорректный режим не восстанавливаем
  if (mode >= MODE_COUNT || isTemporaryMode(mode)) mode = MODE_MAIN;
  baseMode = mode;
  speedMul = Storage::getSpeed();
  resetAnimation();
}

void service() {
  switch (mode) {
    case MODE_MAIN: {
      uint32_t now = millis();
      uint32_t elapsed = now - phaseStart;
      switch (mainPhase) {
        case MAIN_PH_CROSSES_LONG: // длинные кресты: статичный кадр, длительность случайная
          if (!frameShown) {
            frameShown = true;
            showFrame(crosses);
          }
          if (elapsed >= animMs(crossesDurMs)) {
            enterMainPhase(MAIN_PH_BLANK_SHORT);
          }
          break;

        case MAIN_PH_BLANK_SHORT: // блэк-аут после длинных крестов
          if (!frameShown) {
            frameShown = true;
            showFrame(zeros);
          }
          if (elapsed >= animMs(MAIN_BLANK_SHORT_MS)) {
            enterMainPhase(MAIN_PH_CROSSES_SECOND);
          }
          break;

        case MAIN_PH_CROSSES_SECOND: // повторный короткий показ крестов
          if (!frameShown) {
            frameShown = true;
            showFrame(crosses);
          }
          if (elapsed >= animMs(MAIN_CROSSES_SECOND_MS)) {
            enterMainPhase(MAIN_PH_BLANK_AFTER_CROSSES);
          }
          break;

        case MAIN_PH_BLANK_AFTER_CROSSES: // блэк-аут после повторных крестов
          if (!frameShown) {
            frameShown = true;
            showFrame(zeros);
          }
          if (elapsed >= animMs(MAIN_BLANK_LONG_MS)) {
            enterMainPhase(MAIN_PH_ZEROS);
          }
          break;

        case MAIN_PH_ZEROS: // нули: кадр circles (круги-нолики), длительность случайная
          if (!frameShown) {
            frameShown = true;
            showFrame(circles);
          }
          if (elapsed >= animMs(zerosDurMs)) {
            enterMainPhase(MAIN_PH_BLANK_AFTER_ZEROS);
          }
          break;

        case MAIN_PH_BLANK_AFTER_ZEROS: // блэк-аут, затем новый цикл с новых крестов
          if (!frameShown) {
            frameShown = true;
            showFrame(zeros);
          }
          if (elapsed >= animMs(MAIN_BLANK_LONG_MS)) {
            enterMainPhase(MAIN_PH_CROSSES_LONG);
          }
          break;
      }
      break;
    }

    case MODE_TEXT: {
      // перенос showtext из 1.6: вывод глифа по колонкам со сдвигом буфера.
      // Цикл прохода: фаза очистки -> колонки глифов всей фразы -> выезд
      // хвоста пустыми колонками -> снова фаза очистки.

      // Фаза очистки: пустой кадр отдан при входе в фазу, выдерживаем
      // паузу TEXT_CLEAR_MS, затем начинаем проход с первого символа.
      if (textPhase == TEXT_PH_CLEAR) {
        if (millis() - textTimer >= animMs(TEXT_CLEAR_MS)) {
          textPhase = TEXT_PH_SCROLL;
          textTimer = millis(); // первый шаг строки - через полный шаг
        }
        break;
      }

      // Накопительный таймер шага: отсчет от прошлого шага, а не от момента
      // вызова service, поэтому джиттер loop не накапливается и не съедает
      // шаги - средняя скорость прокрутки держится точной.
      uint32_t stepMs = animMs(TEXT_STEP_MS);
      uint32_t now = millis();
      uint32_t elapsed = now - textTimer;
      if (elapsed < stepMs) break;
      // После длинной задержки loop не догоняем упущенное очередью тиков
      // (это дало бы рывки): максимум один тик на service - до
      // TEXT_SCROLL_COLS базовых шагов и один present кадра, отсчет
      // возобновляется с одного невыполненного тика.
      textTimer = (elapsed >= 2 * stepMs) ? (now - stepMs) : (textTimer + stepMs);

      // За тик выполняем TEXT_SCROLL_COLS базовых шагов подряд - текст
      // смещается сразу на N колонок при том же интервале TEXT_STEP_MS,
      // колонки глифа обходятся по одной, межбуквенная механика не
      // меняется. Итоговый кадр отдаем одним present(): промежуточные
      // позиции на экран не попадают. При N=1 это побитово прежний
      // одиночный шаг строки.
      bool cleared = false;
      for (uint8_t n = 0; n < TEXT_SCROLL_COLS; n++) {
        TextStep r = textBaseStep();
        if (r == TEXT_STEP_CLEARED) {
          cleared = true; // enterTextClear уже показал пустой кадр
          break;
        }
        if (r == TEXT_STEP_BREAK) break; // защитный уровень A68: тик завершен
      }
      if (!cleared) {
        Display::present(); // тик сформирован: отдаем кадр на показ
      }
      break;
    }

    case MODE_MIMIMI: {
      uint32_t onMs = animMs(MIMIMI_ON_MS);
      uint32_t period = onMs + animMs(MIMIMI_OFF_MS);
      uint32_t elapsed = millis() - phaseStart;
      if (elapsed >= period) {
        phaseStart += period;
        elapsed = 0;
        phaseRepeats++;
        if (phaseRepeats >= MIMIMI_REPEATS) {
          phaseRepeats = 0;
          finishAnimation();
          return;
        }
      }
      bool on = elapsed < onMs;
      if (on != blinkOn) { // кадр меняется только при смене фазы мигания
        blinkOn = on;
        showFrame(on ? lines : zeros);
      }
      break;
    }

    case MODE_MIMIMIG: {
      if (millis() - phaseStart >= animMs(MIMIMIG_MS)) {
        finishAnimation();
        return;
      }
      if (!frameShown) { // вспышка рисуется один раз при входе
        frameShown = true;
        showFrame(mig);
      }
      break;
    }

    case MODE_ALERT:
    case MODE_QUESTION: {
      uint32_t onMs = animMs(BLINK_ON_MS);
      uint32_t period = onMs + animMs(BLINK_OFF_MS);
      uint32_t elapsed = millis() - phaseStart;
      if (elapsed >= period) {
        phaseStart += period;
        elapsed = 0;
      }
      const uint8_t (*frame)[MATRIX_BYTES] =
          (mode == MODE_ALERT) ? alert : questions;
      bool on = elapsed < onMs;
      if (on != blinkOn) {
        blinkOn = on;
        showFrame(on ? frame : zeros);
      }
      break;
    }

    case MODE_HEARTS: {
      uint32_t bigMs = animMs(HEARTS_BIG_MS);
      uint32_t period = bigMs + animMs(HEARTS_MINI_MS);
      uint32_t elapsed = millis() - phaseStart;
      if (elapsed >= period) {
        phaseStart += period;
        elapsed = 0;
      }
      bool big = elapsed < bigMs;
      if (big != blinkOn) {
        blinkOn = big;
        showFrame(big ? hearts : heartsmini);
      }
      break;
    }

    case MODE_GOAT:
    case MODE_FUCK:
    case MODE_SPARES:
    case MODE_PIC: {
      if (!frameShown) { // статичный кадр рисуем один раз при входе в режим
        frameShown = true;
        const uint8_t (*frame)[MATRIX_BYTES] =
            (mode == MODE_GOAT) ? goat
          : (mode == MODE_FUCK) ? fuck
          : (mode == MODE_SPARES) ? spares
          : picTable[picIndex].frame;
        showFrame(frame);
      }
      break;
    }

    case MODE_LOWBATT: {
      uint32_t onMs = animMs(LOWBATT_ON_MS);
      uint32_t period = onMs + animMs(LOWBATT_OFF_MS);
      uint32_t elapsed = millis() - phaseStart;
      if (elapsed >= period) {
        phaseStart += period;
        elapsed = 0;
        phaseRepeats++;
        if (phaseRepeats >= LOWBATT_REPEATS) {
          phaseRepeats = 0;
          finishAnimation();
          return;
        }
      }
      bool on = elapsed < onMs;
      if (on != blinkOn) {
        blinkOn = on;
        showFrame(on ? lowbatt : zeros);
      }
      break;
    }

    default:
      setMode(MODE_MAIN);
      break;
  }
}

void setMode(uint8_t newMode) {
  if (newMode >= MODE_COUNT) newMode = MODE_MAIN;
  mode = newMode;
  if (!isTemporaryMode(newMode)) {
    baseMode = newMode; // постоянный режим запоминается и пишется в NVS
    saveState();
  }
  resetAnimation();
}

uint8_t getMode() {
  return mode;
}

const char* getModeName() {
  return modeNames[mode];
}

void setPic(uint8_t pic) {
  if (pic >= PIC_COUNT) pic = 0;
  picIndex = pic;
  if (mode != MODE_PIC) setMode(MODE_PIC); // resetAnimation там сбросит frameShown
  else {
    requestRedraw(); // индекс сменился при активном MODE_PIC: перерисовать кадр (A49)
    saveState();
  }
}

uint8_t getPic() {
  return picIndex;
}

uint8_t getPicCount() {
  return PIC_COUNT;
}

const char* getPicName() {
  return picTable[picIndex].name;
}

void nextPic() {
  picIndex = (picIndex + 1) % PIC_COUNT;
  if (mode == MODE_PIC) {
    requestRedraw(); // без сброса флага экран не обновился бы (A49)
    saveState();
  }
}

void prevPic() {
  picIndex = (picIndex == 0) ? (PIC_COUNT - 1) : (picIndex - 1);
  if (mode == MODE_PIC) {
    requestRedraw(); // без сброса флага экран не обновился бы (A49)
    saveState();
  }
}

// Листание кнопками, как nextmode/prevmode из 1.6: ходит по картинкам.
// Если текущий режим не картинка, открывает последнюю выбранную картинку.
void nextMode() {
  if (mode != MODE_PIC) setMode(MODE_PIC);
  else nextPic();
}

void prevMode() {
  if (mode != MODE_PIC) setMode(MODE_PIC);
  else prevPic();
}

void setText(const String& newText) {
  strncpy(text, newText.c_str(), TEXT_BUFFER_SIZE - 1);
  text[TEXT_BUFFER_SIZE - 1] = 0;
  sanitizeTextTail(); // висячий lead-байт конца и пустота заменяются дефолтом (A68)
  Storage::setText(text);
}

// Смена множителя скорости: клампим и пишем в NVS. При фактическом
// изменении сбрасываем фазы анимации: старый elapsed против нового периода
// давал бы скачок кадров при смене скорости на лету (A39).
void setSpeed(float s) {
  if (!isfinite(s)) return;
  if (s < ANIM_SPEED_MIN) s = ANIM_SPEED_MIN;
  if (s > ANIM_SPEED_MAX) s = ANIM_SPEED_MAX;
  if (s == speedMul) return; // без изменения скорость и фазы не трогаем
  speedMul = s;
  Storage::setSpeed(s);
  resetAnimation();
}

float getSpeed() {
  return speedMul;
}

const char* getText() {
  return text;
}

void triggerLowBatt() {
  if (mode == MODE_LOWBATT) return;
  mode = MODE_LOWBATT; // baseMode не трогаем: возврат в постоянный режим
  resetAnimation();
}

// Маппинг кнопок, перенесен из 1.6 с исправлением бага:
// в 1.6 длинные 4 и 5 вели в мертвые режимы, здесь это листание картинок.
void onKeyShort(uint8_t keyNum) {
  switch (keyNum) {
    case 1: setMode(MODE_MAIN); break;
    case 2: setMode(MODE_ALERT); break;
    case 3: setMode(MODE_MIMIMIG); break;
    case 4: setMode(MODE_MIMIMI); break;
    case 5: nextMode(); break;
    default: break;
  }
}

void onKeyLong(uint8_t keyNum) {
  switch (keyNum) {
    case 1: setMode(MODE_TEXT); break;
    case 2: setMode(MODE_QUESTION); break;
    case 3: setMode(MODE_HEARTS); break;
    case 4: prevMode(); break;
    case 5: nextMode(); break;
    default: break;
  }
}

} // namespace Modes

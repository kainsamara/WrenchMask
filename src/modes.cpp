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
static uint32_t textTimer = 0;     // время последнего тика бегущей строки
static uint16_t textScrollPos = 0; // позиция прохода: сколько колонок виртуальной строки проехало с начала прохода

// Ширина экрана в колонках (24): колонка c экрана живет в байте c / 8,
// бите 7 - (c % 8); бит 0 байта 2 - правый край 23, левый край - бит 7
// байта 0. Колонки виртуальной строки нумеруются слева направо.
static const uint8_t screenCols = MATRIX_BYTES * 8;

// Зазор между буквами: advance каждого глифа на 1 колонку больше его
// значащей ширины, поэтому между крайними занятыми колонками соседних
// букв ровно один пустой столбец - узкие глифы (I, 1, Г) не таскают
// лишних пустот клетки фиксированного шага. Пробел и прочие пустые
// глифы идут шириной TEXT_SPACE_COLS плюс тот же гарантированный зазор
// (между словами 1 + TEXT_SPACE_COLS + 1 пустых столбцов). При жирности
// горизонтальная тяга занимает добавленную колонку advance, слияние
// крайних штрихов соседних букв исключено.

// Фазы бегущей строки: чистый экран -> проход фразы полными кадрами от
// въезда первой колонки справа до выезда последней за левый край ->
// снова чистый экран. Очистка отделяет проходы друг от друга и снимает
// мусор с прежнего режима.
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
// проход сбрасывается в начало (scrollPos 0). Вызывается при входе в режим
// (вместе с resetAnimation) и после полного выезда каждого прохода.
static void enterTextClear() {
  textPhase = TEXT_PH_CLEAR;
  textTimer = millis();
  textScrollPos = 0;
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
  textScrollPos = 0;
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

// Выбранный глиф фразы в текущей точке обхода.
struct TextGlyph {
  uint8_t ch;    // код для getFont: латиница и младший байт кириллицы напрямую, пары Ё/ё - 192/193
  uint8_t bytes; // байт фразы, занятых глифом: 1, пары Ё/ё - 2; 0 - глифа нет (A68)
};

// Выбор очередного глифа фразы с позиции pos (механика взята из прежнего
// пошагового рендера и переиспользуется полным кадром). Кириллица UTF-8
// двухбайтна. Пары Ё/ё распознаются ДО пропуска lead-байта и рендерятся
// собственными глифами таблицы шрифта (getFont код 192/193 = индексы
// 160/161); остальные пары D0/D1 выводятся младшим байтом, lead-байт
// пропускается (как в 1.6).
// Защитный уровень (A68): за lead-байтом стоит терминатор - это висячий
// хвост конца фразы, глифа нет, обход фразы завершается. Раньше такой
// хвост сворачивал проход на начало, и строка крутилась вечно, без
// хвоста и фазы очистки.
static TextGlyph textGlyphAt(uint16_t pos) {
  TextGlyph gl = {0, 1};
  uint8_t lead = (uint8_t)text[pos];
  if (isYoPair(pos)) {
    // Ё/ё занимают два байта UTF-8 и дают один глиф (A74)
    gl.ch = (lead == UTF8_CYR_LEAD_1) ? 192 : 193;
    gl.bytes = 2;
  } else if (lead == UTF8_CYR_LEAD_1 || lead == UTF8_CYR_LEAD_2) {
    if (text[pos + 1] == 0) {
      gl.bytes = 0; // A68: висячий lead-байт конца фразы не рендерится
      return gl;
    }
    gl.ch = (uint8_t)text[pos + 1];
    gl.bytes = 2; // пара целиком занимает один глиф, младший байт не рендерится дважды
  } else {
    gl.ch = lead;
  }
  return gl;
}

// Метрики глифа по занятым битам всех его строк (бит 0 - левая колонка):
// leftTrim - пустые колонки клетки до первого значащего бита, width -
// число значащих колонок. Для пустого глифа (пробел, управляющие, код
// вне таблицы шрифта) width = 0. Жирный шрифт тянет штрихи вправо на
// одну колонку (не далее колонки 6), поэтому ширина жирного на 1 больше
// тонкого, а leftTrim не меняется. Считается на лету при обходе фразы:
// 8 чтений таблицы на глиф, кэш не нужен.
struct GlyphMetrics {
  uint8_t leftTrim; // пустые колонки клетки глифа до значащих
  uint8_t width;    // значащие колонки глифа, 0 - глиф пуст
};

static GlyphMetrics glyphMetrics(uint8_t ch) {
  GlyphMetrics m = {0, 0};
  uint8_t left = 8;
  uint8_t right = 0;
  for (uint8_t i = 0; i < FONT_ROWS; i++) {
    uint8_t row = getFont(ch, i);
    for (uint8_t b = 0; b < 8; b++) {
      if ((row >> b) & 1) {
        if (b < left) left = b;
        if (b > right) right = b;
      }
    }
  }
  if (left <= right) {
    m.leftTrim = left;
    m.width = right - left + 1;
    // Жирная горизонтальная тяга занимает колонку right+1, но не далее
    // колонки 6 (бит 7 закрыт маской 0x7F растяжки). У глифа, чей штрих
    // и так доходит до колонки 6, добавленной колонки нет - без этой
    // проверки advance рос на 1 и зазор между такими буквами разбухал
    // бы до 2 пустых столбцов.
    if (FONT_BOLD && right < 6) m.width += 1;
  }
  return m;
}

// Advance глифа в колонках виртуальной строки: значащая ширина плюс
// ровно один пустой столбец - гарантированный зазор между крайними
// занятыми колонками соседних букв. Пустые глифы (пробел и байты с
// пустой картой) раздвигают слова на TEXT_SPACE_COLS сверх
// гарантированных зазоров и не дают фразе с мусором схлопываться.
static uint16_t glyphAdvance(const GlyphMetrics& m) {
  return (m.width == 0) ? (uint16_t)TEXT_SPACE_COLS + 1
                        : (uint16_t)m.width + 1;
}

// Ширина фразы в колонках виртуальной строки: сумма advance всех глифов
// (у каждого свой, по метрикам; пары Ё/ё дают один глиф, висячий lead-байт
// конца обрывает подсчет - A68).
static uint16_t textTotalCols() {
  uint16_t cols = 0;
  uint16_t pos = 0;
  while (text[pos] != 0) {
    TextGlyph gl = textGlyphAt(pos);
    if (gl.bytes == 0) break;
    cols += glyphAdvance(glyphMetrics(gl.ch));
    pos += gl.bytes;
  }
  return cols;
}

// Строки глифа для вывода в кадр строки: тонкий шрифт напрямую из таблицы,
// жирность (FONT_BOLD) растягивает штрихи. Логика перенесена из прежнего
// пошагового рендера без изменений, жирный вариант остается рабочим.
// Жирность и вертикальный сдвиг (FONT_VERTICAL_OFFSET) действуют только
// на бегущую строку: статичные кадры emoticons нарисованы под полную
// высоту матрицы и рендером глифов не проходят. Растяжка считается по
// целым строкам глифа и от номера колонки не зависит, поэтому строки
// готовятся целиком до вывода битов в буфер.
static void glyphRows(uint8_t ch, uint8_t dil[FONT_ROWS]) {
  if (FONT_BOLD) {
    // Жирность без слияний (A72, A73, A77, A78, A79).
    // Горизонталь тянет штрих вправо не далее колонки 6: растяжка
    // укладывается в добавленную колонку advance, и гарантированный
    // пустой столбец между буквами остается пустым - слипание пар
    // вроде ОО/ММ исключено (A73).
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
}

// Полный кадр бегущей строки для позиции scrollPos. Подход: сначала весь
// кадр, потом вывод - back очищается и заново собирается целиком по всем
// видимым глифам фразы, затем единственный present() отдает готовый кадр
// задаче развертки. Промежуточных состояний буфера нет ни в одном тике:
// прежняя инкрементальная схема (сдвиг всего буфера + дозапись очередной
// колонки за тик) при уменьшенных TEXT_STEP_MS рябила.
//
// Координаты: виртуальная строка - фраза шириной totalCols колонок,
// глобальная колонка глифа g растет слева направо и указывает на ЛЕВУЮ
// значащую колонку глифа (пустую часть клетки слева отбрасывает leftTrim).
// Экранная колонка c = 23 - (scrollPos - (g0 + i - leftTrim)) для колонки i
// клетки глифа. При scrollPos 0 первая значащая колонка первого глифа стоит на
// правом краю (экран чист, текст въезжает справа), с ростом scrollPos
// колонки уходят к левому краю и за него.
static void renderTextFrame(uint16_t scrollPos) {
  memset(Display::buff, 0, MATRIX_ROWS * MATRIX_BYTES);
  uint16_t pos = 0;
  uint16_t g = 0; // глобальная колонка левого значащего края текущего глифа
  while (text[pos] != 0) {
    TextGlyph gl = textGlyphAt(pos);
    if (gl.bytes == 0) break; // A68: висячий lead-байт конца фразы
    GlyphMetrics m = glyphMetrics(gl.ch);
    if (m.width > 0) {
      int16_t c0 = (screenCols - 1) + (int16_t)g - (int16_t)scrollPos;
      if (c0 > screenCols - 1) break; // глиф и все следующие (g растет) правее экрана
      if (c0 + m.width - 1 >= 0) { // целиком левее экрана - пропустить отрисовку
        uint8_t dil[FONT_ROWS];
        glyphRows(gl.ch, dil);
        for (uint8_t col = 0; col < m.width; col++) {
          int16_t c = c0 + col;
          if (c < 0 || c > screenCols - 1) continue;
          uint8_t mask = 0x80 >> (c & 7);
          for (uint8_t i = 0; i < FONT_ROWS; i++) {
            if ((dil[i] >> (m.leftTrim + col)) & 1) {
              Display::buff[i + FONT_VERTICAL_OFFSET][c >> 3] |= mask;
            }
          }
        }
      }
    }
    pos += gl.bytes;
    g += glyphAdvance(m); // пустой глиф не рисуется, только занимает место
  }
  Display::present(); // кадр собран полностью: единственный вывод за тик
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
      // перенос showtext из 1.6 на полный рендер кадра: за тик собирается
      // весь кадр текущей позиции прохода и отдается одним present().
      // Цикл прохода: фаза очистки -> полные кадры от въезда первой колонки
      // справа до выезда последней за левый край -> снова фаза очистки.

      // Фаза очистки: пустой кадр отдан при входе в фазу, выдерживаем
      // паузу TEXT_CLEAR_MS, затем начинаем проход с scrollPos 0.
      if (textPhase == TEXT_PH_CLEAR) {
        if (millis() - textTimer >= animMs(TEXT_CLEAR_MS)) {
          textPhase = TEXT_PH_SCROLL;
          textTimer = millis(); // первый кадр прохода - через полный шаг
        }
        break;
      }

      // Накопительный таймер тика: отсчет от прошлого тика, а не от момента
      // вызова service, поэтому джиттер loop не накапливается и не съедает
      // шаги - средняя скорость прокрутки держится точной.
      // Нижний предел - период прохода развертки: present() отдает кадр
      // свапом не чаще одного прохода (MATRIX_REFRESH_MS), сдвиг быстрее
      // периода физически не отображается и рябит, поэтому зажимаем.
      uint32_t stepMs = animMs(TEXT_STEP_MS);
      const uint32_t minStepMs = MATRIX_REFRESH_MS + 1;
      if (stepMs < minStepMs) stepMs = minStepMs;
      uint32_t now = millis();
      uint32_t elapsed = now - textTimer;
      if (elapsed < stepMs) break;
      // После длинной задержки loop не догоняем упущенное очередью тиков
      // (это дало бы рывки): максимум один тик на service, отсчет
      // возобновляется с одного невыполненного тика.
      textTimer = (elapsed >= 2 * stepMs) ? (now - stepMs) : (textTimer + stepMs);

      // Один тик - ровно одна полная отрисовка кадра позиции textScrollPos
      // и один present(): текст смещается на TEXT_SCROLL_COLS колонок,
      // промежуточные позиции не существуют даже в буфере. Проход
      // завершен, когда последняя значащая колонка фразы
      // (g = totalCols-2, advance замыкающего глифа несет хвостовой зазор)
      // ушла за левый край: ее экранная колонка отрицательна при
      // scrollPos > totalCols + 21; запас еще на ширину экрана держит
      // полное выезжание, дальше фаза очистки и новый проход с scrollPos 0.
      renderTextFrame(textScrollPos);
      textScrollPos += TEXT_SCROLL_COLS;
      if (textScrollPos > textTotalCols() + screenCols) {
        enterTextClear();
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

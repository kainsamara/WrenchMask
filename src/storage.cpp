#include <Preferences.h>
#include "storage.h"
#include "config.h"

namespace Storage {

static Preferences prefs;
static int16_t savedMode = -1;   // режим, последний раз записанный или прочитанный из NVS
static float savedSpeed = NAN;   // множитель скорости, записанный или прочитанный из NVS
static int16_t savedPic = -1;    // индекс картинки, записанный или прочитанный из NVS

// Лог неудачной записи в NVS: имя ключа без секретных значений.
static void logPutFail(const char* key) {
  Serial.print("NVS: не удалось записать ");
  Serial.println(key);
}

void begin() {
  if (!prefs.begin(NVS_NAMESPACE, false)) {
    Serial.print("NVS: не удалось открыть пространство ");
    Serial.println(NVS_NAMESPACE);
  }
}

String getApPass() {
  String pass = prefs.getString(NVS_KEY_APASS, "");
  if (pass.length() < AP_PASS_MIN) return AP_PASS_DEFAULT;
  return pass;
}

void setApPass(const String& pass) {
  if (prefs.putString(NVS_KEY_APASS, pass) == 0) logPutFail(NVS_KEY_APASS);
}

String getText() {
  String text = prefs.getString(NVS_KEY_TEXT, "");
  if (text.length() == 0) return TEXT_DEFAULT;
  return text;
}

void setText(const String& text) {
  if (prefs.putString(NVS_KEY_TEXT, text) == 0) logPutFail(NVS_KEY_TEXT);
}

uint8_t getMode() {
  uint8_t m = prefs.getUChar(NVS_KEY_MODE, 0);
  savedMode = m; // кэш соответствует тому, что лежит в NVS
  return m;
}

uint8_t getPic() {
  uint8_t p = prefs.getUChar(NVS_KEY_PIC, 0);
  savedPic = p; // кэш соответствует тому, что лежит в NVS
  return p;
}

// Множитель скорости анимаций. Испорченное значение заменяется дефолтом,
// а кэш сбрасывается в NAN: следующий setSpeed с дефолтом не совпадет с кэшем
// и перезапишет мусор в NVS (A46).
float getSpeed() {
  float s = prefs.getFloat(NVS_KEY_ASPEED, ANIM_SPEED_DEFAULT);
  if (!isfinite(s) || s < ANIM_SPEED_MIN || s > ANIM_SPEED_MAX) {
    savedSpeed = NAN;
    return ANIM_SPEED_DEFAULT;
  }
  savedSpeed = s; // кэш соответствует тому, что лежит в NVS
  return s;
}

// Скорость пишется только при изменении (A36): меньше износа флеш и записей
// в NVS, серии одинаковых значений от ползунка не штампуют страницу памяти.
void setSpeed(float speed) {
  if (speed == savedSpeed) return;
  if (prefs.putFloat(NVS_KEY_ASPEED, speed) == 0) {
    logPutFail(NVS_KEY_ASPEED);
    return;
  }
  savedSpeed = speed;
}

// Режим пишется только при изменении: меньше износа флеш и записей в NVS.
void setMode(uint8_t mode) {
  if ((int16_t)mode == savedMode) return;
  if (prefs.putUChar(NVS_KEY_MODE, mode) == 0) {
    logPutFail(NVS_KEY_MODE);
    return;
  }
  savedMode = mode;
}

void setPic(uint8_t pic) {
  if ((int16_t)pic == savedPic) return;
  if (prefs.putUChar(NVS_KEY_PIC, pic) == 0) {
    logPutFail(NVS_KEY_PIC);
    return;
  }
  savedPic = pic;
}

String getHistory() {
  return prefs.getString(NVS_KEY_HISTORY, "");
}

// Новая фраза попадает наверх списка. Уже существующая поднимается наверх
// без дублирования. Список обрезается до HISTORY_MAX записей.
void pushHistory(const String& text) {
  if (text.length() == 0) return;

  String list = getHistory();
  String out = "";
  int start = 0;
  bool first = true;
  int count = 0;

  // старых строк оставляем не больше HISTORY_MAX-1: новая займет верхнюю позицию
  while (start < (int)list.length() && count < HISTORY_MAX - 1) {
    int end = list.indexOf('\n', start);
    String line = (end < 0) ? list.substring(start) : list.substring(start, end);
    if (line.length() > 0) {
      if (line == text) {
        // дубликат: пропускаем на старой позиции, он уже вставлен сверху
      } else {
        if (!first) out += '\n';
        out += line;
        first = false;
        count++;
      }
    }
    if (end < 0) break;
    start = end + 1;
  }

  String result = text;
  if (out.length() > 0) {
    result += '\n';
    result += out;
  }
  if (prefs.putString(NVS_KEY_HISTORY, result) == 0) logPutFail(NVS_KEY_HISTORY);
}

} // namespace Storage

#include <Preferences.h>
#include "storage.h"
#include "config.h"

namespace Storage {

static Preferences prefs;

void begin() {
  prefs.begin(NVS_NAMESPACE, false);
}

String getApPass() {
  String pass = prefs.getString(NVS_KEY_APASS, "");
  if (pass.length() < AP_PASS_MIN) return AP_PASS_DEFAULT;
  return pass;
}

void setApPass(const String& pass) {
  prefs.putString(NVS_KEY_APASS, pass);
}

String getText() {
  String text = prefs.getString(NVS_KEY_TEXT, "");
  if (text.length() == 0) return TEXT_DEFAULT;
  return text;
}

void setText(const String& text) {
  prefs.putString(NVS_KEY_TEXT, text);
}

uint8_t getMode() {
  return prefs.getUChar(NVS_KEY_MODE, 0);
}

uint8_t getPic() {
  return prefs.getUChar(NVS_KEY_PIC, 0);
}

void setMode(uint8_t mode) {
  prefs.putUChar(NVS_KEY_MODE, mode);
}

void setPic(uint8_t pic) {
  prefs.putUChar(NVS_KEY_PIC, pic);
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
  prefs.putString(NVS_KEY_HISTORY, result);
}

} // namespace Storage

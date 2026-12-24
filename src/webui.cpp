#include <WiFi.h>
#include <WebServer.h>
#include "webui.h"
#include "page.h"
#include "config.h"
#include "modes.h"
#include "storage.h"

// Точка доступа и API. JSON собирается вручную конкатенацией строк.

namespace WebUi {

static WebServer server(WEB_PORT);
static float batteryVoltage = 0.0;

// Экранирование символов для вставки строки в JSON.
static String jsonEscape(const String& s) {
  String out;
  out.reserve(s.length() + 4);
  for (size_t i = 0; i < s.length(); i++) {
    char c = s[i];
    if (c == '"' || c == '\\') {
      out += '\\';
      out += c;
    } else if ((uint8_t)c < 0x20) {
      out += ' ';
    } else {
      out += c;
    }
  }
  return out;
}

// Обрезка строки до maxBytes байт без разрыва многобайтового символа UTF-8.
static String cutUtf8(const String& s, size_t maxBytes) {
  if (s.length() <= maxBytes) return s;
  String out = s.substring(0, maxBytes);
  while (out.length() > 0 && (uint8_t)out[out.length() - 1] >= 0x80) {
    out.remove(out.length() - 1);
  }
  return out;
}

static void sendOk(bool ok, const char* error = "") {
  String s = "{\"ok\":";
  s += ok ? "true" : "false";
  if (!ok && error[0]) {
    s += ",\"error\":\"";
    s += jsonEscape(error);
    s += "\"";
  }
  s += "}";
  server.send(ok ? 200 : 400, "application/json", s);
}

static void handleState() {
  String s = "{\"mode\":";
  s += String(Modes::getMode());
  s += ",\"modename\":\"";
  s += jsonEscape(Modes::getModeName());
  s += "\",\"pic\":";
  s += String(Modes::getPic());
  s += ",\"picname\":\"";
  s += jsonEscape(Modes::getPicName());
  s += "\",\"text\":\"";
  s += jsonEscape(Modes::getText());
  s += "\",\"vbat\":";
  s += String(batteryVoltage, VBAT_DECIMALS);
  s += ",\"ssid\":\"";
  s += AP_SSID;
  s += "\"}";
  server.send(200, "application/json", s);
}

static void handleMode() {
  long id = server.arg("id").toInt();
  if (id < 0 || id >= MODE_COUNT) {
    sendOk(false, "Недопустимый режим");
    return;
  }
  if (id == MODE_PIC) {
    String pic = server.arg("pic");
    if (pic == "next") {
      Modes::nextPic();
    } else if (pic == "prev") {
      Modes::prevPic();
    } else {
      long p = pic.toInt();
      if (p >= 0) Modes::setPic((uint8_t)p);
    }
  } else {
    Modes::setMode((uint8_t)id);
  }
  sendOk(true);
}

static void handleText() {
  String text = server.arg("text");
  text.trim();
  if (text.length() == 0) {
    sendOk(false, "Пустая фраза");
    return;
  }
  text = cutUtf8(text, TEXT_BUFFER_SIZE - 1);
  Modes::setText(text);
  Storage::pushHistory(text);
  sendOk(true);
}

static void handleHistory() {
  String raw = Storage::getHistory();
  String s = "[";
  int start = 0;
  bool first = true;
  while (start < (int)raw.length()) {
    int end = raw.indexOf('\n', start);
    String line = (end < 0) ? raw.substring(start) : raw.substring(start, end);
    if (line.length() > 0) {
      if (!first) s += ',';
      s += '"';
      s += jsonEscape(line);
      s += '"';
      first = false;
    }
    if (end < 0) break;
    start = end + 1;
  }
  s += "]";
  server.send(200, "application/json", s);
}

static void handlePassword() {
  String pass = server.arg("pass");
  if (pass.length() < AP_PASS_MIN || pass.length() > AP_PASS_MAX) {
    sendOk(false, "Пароль должен быть от 8 до 63 символов");
    return;
  }
  for (size_t i = 0; i < pass.length(); i++) {
    uint8_t c = (uint8_t)pass[i];
    if (c < AP_PASS_CHAR_MIN || c > AP_PASS_CHAR_MAX) {
      sendOk(false, "Только латинские символы и цифры без пробелов");
      return;
    }
  }
  Storage::setApPass(pass);
  // перезапуск точки доступа с новым паролем
  WiFi.softAPdisconnect(true);
  WiFi.softAP(AP_SSID, pass.c_str());
  sendOk(true);
}

void begin(const String& apPass) {
  WiFi.mode(WIFI_AP);
  WiFi.softAP(AP_SSID, apPass.c_str());
  Serial.print("AP: ");
  Serial.print(AP_SSID);
  Serial.print(" pass: ");
  Serial.println(apPass);
  Serial.print("IP: ");
  Serial.println(WiFi.softAPIP());

  server.on("/", HTTP_GET, []() {
    server.send(200, "text/html", PAGE);
  });
  server.on("/api/state", HTTP_GET, handleState);
  server.on("/api/mode", HTTP_POST, handleMode);
  server.on("/api/text", HTTP_POST, handleText);
  server.on("/api/history", HTTP_GET, handleHistory);
  server.on("/api/password", HTTP_POST, handlePassword);
  server.onNotFound([]() {
    server.send(404, "application/json", "{\"ok\":false,\"error\":\"Не найдено\"}");
  });
  server.begin();
}

void handleClient() {
  server.handleClient();
}

void setBatteryVoltage(float v) {
  batteryVoltage = v;
}

} // namespace WebUi

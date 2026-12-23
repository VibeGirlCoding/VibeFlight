#pragma once
// Network picker and on-screen keyboard. Include after "CYD lcd;".
#include <WiFi.h>
#include <Preferences.h>

static void key(int x, int y, int w, int h, const String &s, uint16_t c = TFT_DARKGREY) {
  lcd.fillRoundRect(x + 1, y + 1, w - 2, h - 2, 4, c);
  lcd.setTextColor(TFT_WHITE, c);
  lcd.setTextDatum(middle_center);
  lcd.drawString(s, x + w / 2, y + h / 2);
  lcd.setTextDatum(top_left);
  lcd.setTextColor(TFT_WHITE, TFT_BLACK);
}

// Waits for a new press. Returns false on timeout (0 = wait forever).
static bool waitTap(int32_t &x, int32_t &y, uint32_t timeout = 0) {
  uint32_t start = millis();
  while (lcd.getTouch(&x, &y)) delay(10);   // wait for release
  delay(30);
  while (!lcd.getTouch(&x, &y)) {
    if (timeout && millis() - start > timeout) return false;
    delay(10);
  }
  return true;
}

static bool tryConnect(const String &ssid, const String &pass) {
  lcd.fillScreen(TFT_BLACK);
  lcd.drawString("Connecting to " + ssid, 10, 110);
  WiFi.disconnect();
  delay(100);
  WiFi.begin(ssid.c_str(), pass.c_str());
  for (int i = 0; i < 30; i++) {
    if (WiFi.status() == WL_CONNECTED) return true;
    delay(500);
  }
  WiFi.disconnect();
  return false;
}

static bool keyboard(const String &ssid, String &pass) {
  const char *layers[] = {
    "1234567890qwertyuiopasdfghjkl-zxcvbnm_.@",
    "1234567890QWERTYUIOPASDFGHJKL-ZXCVBNM_.@",
    "!\"#$%&'()*+,-./:;<=>?@[\\]^_`{|}~"};
  const char *fn[] = {"Back", "Shift", "#+=", "Space", "Del", "OK"};
  int layer = 0;
  pass = "";
  bool redraw = true;
  while (true) {
    if (redraw) {
      lcd.fillScreen(TFT_BLACK);
      lcd.drawString("Password for " + ssid, 5, 4);
      int len = strlen(layers[layer]);
      for (int i = 0; i < len; i++)
        key((i % 10) * 32, 60 + (i / 10) * 36, 32, 36, String(layers[layer][i]));
      for (int i = 0; i < 6; i++)
        key(i * 53, 204, 53, 36, fn[i], i == 5 ? TFT_DARKGREEN : TFT_NAVY);
      redraw = false;
    }
    lcd.fillRect(0, 28, 320, 24, TFT_BLACK);
    String shown = pass.length() > 38 ? pass.substring(pass.length() - 38) : pass;
    lcd.drawString(shown + "_", 5, 32);

    int32_t x, y;
    waitTap(x, y);
    if (y >= 204) {
      int f = min((int)x / 53, 5);
      if (f == 0) return false;
      if (f == 1) { layer = layer == 1 ? 0 : 1; redraw = true; }
      if (f == 2) { layer = layer == 2 ? 0 : 2; redraw = true; }
      if (f == 3 && pass.length() < 63) pass += ' ';
      if (f == 4 && pass.length()) pass.remove(pass.length() - 1);
      if (f == 5) return true;
    } else if (y >= 60) {
      int i = (y - 60) / 36 * 10 + min((int)x / 32, 9);
      if (i < (int)strlen(layers[layer]) && pass.length() < 63) pass += layers[layer][i];
    }
  }
}

// Returns once connected, or when Back is pressed.
static void wifiPicker() {
  Preferences wp;
  wp.begin("wifi", false);
  String saved = wp.getString("ssid", ""), savedPass = wp.getString("pass", "");
  const int MAX_NETS = 30;
  String names[MAX_NETS];
  bool open[MAX_NETS];
  int n = 0, page = 0;
  bool scan = true;

  while (true) {
    if (scan) {
      lcd.fillScreen(TFT_BLACK);
      lcd.drawString("Scanning...", 120, 110);
      WiFi.disconnect();
      int found = WiFi.scanNetworks();
      n = 0;
      for (int i = 0; i < found && n < MAX_NETS; i++) {
        String s = WiFi.SSID(i);
        bool dup = s.isEmpty();
        for (int j = 0; j < n; j++) dup |= names[j] == s;
        if (dup) continue;
        names[n] = s;
        open[n++] = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
      }
      WiFi.scanDelete();
      page = 0;
      scan = false;
    }
    lcd.fillScreen(TFT_BLACK);
    lcd.drawString(n ? "Choose a network" : "No networks found", 10, 6);
    key(250, 0, 70, 27, "Back");
    for (int i = 0; i < 5 && page * 5 + i < n; i++) {
      int k = page * 5 + i;
      key(0, 28 + i * 35, 320, 35, names[k] + (open[k] ? "  (open)" : ""));
    }
    key(0, 204, 106, 36, "Rescan", TFT_NAVY);
    key(107, 204, 106, 36, "More", TFT_NAVY);
    if (saved.length()) key(214, 204, 106, 36, "Retry saved", TFT_DARKGREEN);

    int32_t x, y;
    // after 30 s idle, retry the saved network (e.g. the router was rebooting)
    if (!waitTap(x, y, 30000)) {
      if (saved.length() && tryConnect(saved, savedPass)) return;
      scan = true;
      continue;
    }
    if (y >= 204) {
      if (x < 106) scan = true;
      else if (x < 213) page = (page + 1) * 5 < n ? page + 1 : 0;
      else if (saved.length() && tryConnect(saved, savedPass)) return;
    } else if (y < 28) {
      if (x >= 250) {
        if (saved.length()) WiFi.begin(saved.c_str(), savedPass.c_str());
        return;
      }
    } else {
      int k = page * 5 + (y - 28) / 35;
      if (k >= n) continue;
      String pass;
      if (!open[k] && !keyboard(names[k], pass)) continue;
      if (tryConnect(names[k], pass)) {
        wp.putString("ssid", names[k]);
        wp.putString("pass", pass);
        return;
      }
      lcd.drawString("Failed. Check the password.", 10, 140);
      delay(2000);
    }
  }
}

// Use the saved network if it works, otherwise show the picker.
static void wifiStart() {
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  Preferences wp;
  wp.begin("wifi", false);
  String s = wp.getString("ssid", ""), p = wp.getString("pass", "");
  wp.end();
  if (s.isEmpty() || !tryConnect(s, p)) wifiPicker();
}

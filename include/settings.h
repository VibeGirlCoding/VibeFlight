#pragma once
// Settings menu. Include after wifi_setup.h.

float homeLat = NAN, homeLon = NAN;
int brightness = 200;

static void calibrateTouch() {
  uint16_t cal[8];
  lcd.fillScreen(TFT_BLACK);
  lcd.drawString("Touch each arrow tip", 90, 110);
  lcd.calibrateTouch(cal, TFT_YELLOW, TFT_BLACK, 20);
  Preferences p;
  p.begin("cyd", false);
  p.putBytes("cal", cal, sizeof(cal));
}

// Numeric keypad. Returns false if Back is pressed.
static bool numberPad(const char *title, float &value, float limit) {
  const char *keys[] = {"1", "2", "3", "Del", "4", "5", "6", "-",
                        "7", "8", "9", ".", "Back", "0", "Clear", "OK"};
  String s = isnan(value) ? String() : String(value, 4);
  lcd.fillScreen(TFT_BLACK);
  lcd.drawString(title, 8, 4);
  for (int i = 0; i < 16; i++)
    key((i % 4) * 80, 64 + (i / 4) * 44, 80, 44, keys[i],
        i == 15 ? TFT_DARKGREEN : TFT_NAVY);
  while (true) {
    lcd.fillRect(0, 30, 320, 30, TFT_BLACK);
    lcd.drawString(s + "_", 8, 36);
    int32_t x, y;
    waitTap(x, y);
    if (y < 64) continue;
    int i = min((int)(y - 64) / 44, 3) * 4 + min((int)x / 80, 3);
    if (i == 12) return false;
    if (i == 3) { if (s.length()) s.remove(s.length() - 1); }
    else if (i == 14) s = "";
    else if (i == 15) {
      char *end;
      float v = strtof(s.c_str(), &end);
      if (s.length() && *end == 0 && fabsf(v) <= limit) { value = v; return true; }
      lcd.drawString("Not valid", 230, 4);
    } else if (s.length() < 11) s += keys[i];
  }
}

static void setLocation() {
  float lat = homeLat, lon = homeLon;
  if (!numberPad("Latitude (north +, south -)", lat, 90)) return;
  if (!numberPad("Longitude (east +, west -)", lon, 180)) return;
  homeLat = lat;
  homeLon = lon;
  Preferences p;
  p.begin("cfg", false);
  p.putFloat("lat", lat);
  p.putFloat("lon", lon);
}

static void setBrightnessScreen() {
  lcd.fillScreen(TFT_BLACK);
  key(20, 100, 90, 60, "-", TFT_NAVY);
  key(210, 100, 90, 60, "+", TFT_NAVY);
  key(100, 190, 120, 45, "Done", TFT_DARKGREEN);
  while (true) {
    lcd.fillRect(115, 110, 90, 40, TFT_BLACK);
    lcd.drawString(String(brightness * 100 / 250) + " %", 145, 122);
    int32_t x, y;
    waitTap(x, y);
    if (y >= 190) break;
    if (y >= 100 && y < 160) {
      if (x < 120) brightness = max(brightness - 25, 25);
      if (x > 200) brightness = min(brightness + 25, 250);
      lcd.setBrightness(brightness);
    }
  }
  Preferences p;
  p.begin("cfg", false);
  p.putInt("bright", brightness);
}

static void settingsMenu() {
  lcd.setBrightness(brightness);
  while (true) {
    bool located = !isnan(homeLat);
    lcd.fillScreen(TFT_BLACK);
    lcd.drawString("Settings", 135, 6);
    String rows[] = {"Calibrate touch", "Brightness",
      WiFi.status() == WL_CONNECTED ? "Wi-Fi: " + WiFi.SSID() : String("Wi-Fi: not connected"),
      located ? "Location: " + String(homeLat, 4) + ", " + String(homeLon, 4)
              : String("Location: not set"),
      "Preferences"};
    for (int i = 0; i < 5; i++) key(10, 26 + i * 34, 300, 34, rows[i]);
    key(10, 200, 300, 40, located ? "Done" : "Set location to finish",
        located ? TFT_DARKGREEN : TFT_MAROON);
    int32_t x, y;
    waitTap(x, y);
    if (y >= 200) { if (located) break; continue; }
    if (y < 26 || y >= 196) continue;
    switch ((y - 26) / 34) {
      case 0: calibrateTouch(); break;
      case 1: setBrightnessScreen(); break;
      case 2: wifiPicker(); break;
      case 3: setLocation(); break;
      case 4: optionsScreen(); break;
    }
  }
  Preferences p;
  p.begin("cfg", false);
  p.putBool("done", true);
}

// Load saved values; open the menu on first boot.
static void settingsStart() {
  Preferences p;
  p.begin("cfg", false);
  homeLat = p.getFloat("lat", NAN);
  homeLon = p.getFloat("lon", NAN);
  brightness = p.getInt("bright", 200);
  bool done = p.getBool("done", false);
  p.end();
  lcd.setBrightness(brightness);
  loadOptions();

  Preferences c;
  c.begin("cyd", false);
  uint16_t cal[8];
  if (c.getBytes("cal", cal, sizeof(cal)) == sizeof(cal)) lcd.setTouchCalibrate(cal);
  else calibrateTouch();   // menus need accurate touch

  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  if (done) wifiStart();
  else {
    Preferences w;
    w.begin("wifi", false);
    if (w.isKey("ssid")) wifiStart();
    settingsMenu();
  }
}

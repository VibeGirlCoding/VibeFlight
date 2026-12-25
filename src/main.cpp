#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include "display.h"
#include "config.h"

CYD lcd;
#include "wifi_setup.h"
#include "options.h"
#include "settings.h"
LGFX_Sprite radar(&lcd);

struct Plane {
  String hex, call, type, reg;
  float dist, brg, track, gs;
  int alt, rate;
};
const int MAX_PLANES = 40;
Plane planes[MAX_PLANES];
int count = 0;
int rangeIdx = 1;
String selected;              // hex of tapped plane; empty = none
String status = "Starting";
bool alerting = false;
String inZone;               // planes already announced
uint32_t wakeUntil = 0;

void applySettings() {
  rangeIdx = opt[O_RANGE];
  selected = "";
  count = 0;
  alerting = false;
  configTzTime(TZ_RULE[opt[O_TZ]], "pool.ntp.org", "time.nist.gov");
}

void checkAlert() {
  String now;
  bool fresh = false;
  for (int i = 0; i < count; i++) {
    if (!opt[O_ALERT] || planes[i].dist > ALERT_DIST[opt[O_ALERT]]) continue;
    String id = planes[i].hex + ",";
    fresh |= inZone.indexOf(id) < 0;
    now += id;
  }
  inZone = now;
  alerting = now.length();
  if (fresh && opt[O_BEEP]) tone(26, 1500, 150);
}
const int CX = 160, CY = 120, R = 108;

void toScreen(const Plane &p, int &x, int &y) {
  float r = p.dist / RANGES[rangeIdx] * R, a = radians(p.brg);
  x = CX + r * sin(a);
  y = CY - r * cos(a);
}

int current() {
  if (selected.isEmpty()) return -1;
  for (int i = 0; i < count; i++) {
    if (planes[i].hex == selected) return i;
  }
  return -1;
}

void draw() {
  int sel = current();
  radar.fillScreen(TFT_BLACK);
  radar.drawCircle(CX, CY, R, TFT_DARKGREEN);
  radar.drawCircle(CX, CY, R / 2, TFT_DARKGREEN);
  radar.fillCircle(CX, CY, 2, TFT_WHITE);
  radar.setTextColor(TFT_GREEN);
  radar.drawString("N", CX - 3, 0);
  for (int i = 0; i < count; i++) {
    int x, y;
    toScreen(planes[i], x, y);
    uint16_t c = i == sel ? TFT_YELLOW : TFT_CYAN;
    float a = radians(planes[i].track);
    radar.fillCircle(x, y, 3, c);
    radar.drawLine(x, y, x + 10 * sin(a), y - 10 * cos(a), c);
    radar.setTextColor(c);
    int labelX = x > CX ? max(0, x - (int)radar.textWidth(planes[i].call) - 5) : x + 5;
    int labelY = constrain(y - 4, 0, 224);
    radar.drawString(planes[i].call, labelX, labelY);
  }
  radar.setTextColor(TFT_WHITE, TFT_BLACK);
  radar.drawString(String("Planes: ") + count + "  " + status, 4, 4);
  auto drawKey = [&](int x, int y, int w, int h, const String &text, uint16_t color) {
    radar.fillRoundRect(x + 1, y + 1, w - 2, h - 2, 4, color);
    radar.setTextColor(TFT_WHITE, color);
    radar.setTextDatum(middle_center);
    radar.drawString(text, x + w / 2, y + h / 2);
    radar.setTextDatum(top_left);
    radar.setTextColor(TFT_WHITE, TFT_BLACK);
  };
  drawKey(236, 0, 84, 20,
          String(RANGES[rangeIdx]) + " " + DIST_UNIT[opt[O_UNITS]], TFT_DARKGREY);
  if (sel >= 0) {
    Plane &p = planes[sel];
    const char *dirs[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    radar.fillRoundRect(40, 20, 240, 190, 8, TFT_NAVY);
    radar.drawRoundRect(40, 20, 240, 190, 8, TFT_CYAN);
    radar.setTextColor(TFT_WHITE, TFT_NAVY);
    radar.drawString("Flight details", 52, 29);
    drawKey(244, 24, 28, 26, "X", TFT_MAROON);
    int y = 58;
    auto detail = [&](const String &s) { radar.drawString(s, 52, y); y += 22; };
    detail(p.call);
    detail(p.type + " " + p.reg);
    detail(opt[O_UNITS] == 2 ? String((int)(p.alt * 0.3048)) + " m" : String(p.alt) + " ft");
    detail(p.rate > 250 ? "Climbing" : p.rate < -250 ? "Descending" : "Level");
    detail(String((int)(p.gs * UNIT_PER_NM[opt[O_UNITS]])) + " " + SPEED_UNIT[opt[O_UNITS]]);
    detail(String(p.dist, 1) + " " + DIST_UNIT[opt[O_UNITS]] + " " + dirs[((int)(p.brg + 22.5) / 45) % 8]);
  } else {
    drawKey(4, 212, 78, 26, "Settings", TFT_DARKGREY);
  }
  radar.pushSprite(0, 0);
}

void fetch() {
  if (WiFi.status() != WL_CONNECTED) { status = "No Wi-Fi"; return; }
  WiFiClientSecure client;
  client.setInsecure();       // skips certificate check (public data only)
  HTTPClient http;
  String url = String("https://api.adsb.lol/v2/lat/") + String(homeLat, 4) +
               "/lon/" + String(homeLon, 4) + "/dist/" + (int)ceil(RANGES[rangeIdx] / UNIT_PER_NM[opt[O_UNITS]]);
  http.begin(client, url);
  http.setUserAgent("CYD-PlaneTracker/1.0");
  int code = http.GET();
  Serial.printf("GET %d heap %u\n", code, ESP.getFreeHeap());
  if (code != 200) { status = String("HTTP ") + code; http.end(); return; }

  JsonDocument filter, doc;
  for (const char *k : {"hex", "flight", "t", "r", "lat", "lon", "alt_baro",
                        "gs", "track", "baro_rate"})
    filter["ac"][0][k] = true;
  String payload = http.getString();
  http.end();
  DeserializationError err =
      deserializeJson(doc, payload, DeserializationOption::Filter(filter));
  if (err) { status = "Bad data"; Serial.println(err.c_str()); return; }

  count = 0;
  for (JsonObject a : doc["ac"].as<JsonArray>()) {
    // skip aircraft on the ground or without a position
    if (!a["alt_baro"].is<int>() || !a["lat"].is<float>()) continue;
    Plane p;
    // flat-earth maths is accurate enough at these ranges
    float north = (a["lat"].as<float>() - homeLat) * 60;
    float east = (a["lon"].as<float>() - homeLon) * 60 * cos(radians(homeLat));
    p.dist = hypot(north, east) * UNIT_PER_NM[opt[O_UNITS]];
    if (p.dist > RANGES[rangeIdx]) continue;
    int maxAlt = MAX_ALT[opt[O_MAXALT]];
    if (maxAlt && a["alt_baro"].as<int>() > maxAlt) continue;
    p.brg = fmod(degrees(atan2(east, north)) + 360, 360);
    p.hex = a["hex"] | "";
    p.call = a["flight"] | "";
    p.call.trim();
    if (p.call.isEmpty()) p.call = p.hex;
    p.type = a["t"] | "?";
    p.reg = a["r"] | "";
    p.alt = a["alt_baro"];
    p.gs = a["gs"] | 0.0;
    p.track = a["track"] | 0.0;
    p.rate = a["baro_rate"] | 0;
    // keep the closest MAX_PLANES
    int slot = count;
    if (count == MAX_PLANES) {
      slot = 0;
      for (int i = 1; i < count; i++)
        if (planes[i].dist > planes[slot].dist) slot = i;
      if (p.dist >= planes[slot].dist) continue;
    } else count++;
    planes[slot] = p;
  }
  if (current() < 0) selected = "";
  status = "Live";
}

void setup() {
  Serial.begin(115200);
  lcd.init();
  lcd.setRotation(1);
  lcd.setFont(&fonts::Font2);
  radar.setColorDepth(8);
  radar.createSprite(320, 240);
  radar.setFont(&fonts::Font2);
  pinMode(0, INPUT_PULLUP);   // BOOT button
  for (int pin : {4, 16, 17}) {   // RGB LED off (active LOW)
    pinMode(pin, OUTPUT);
    digitalWrite(pin, HIGH);
  }
  settingsStart();
  applySettings();
}

void loop() {
  static uint32_t last = 0;
  static bool was = false;
  static uint32_t online = 0;
  static int appliedBrightness = -1;
  if (WiFi.status() == WL_CONNECTED) online = millis();
  if (digitalRead(0) == LOW) {   // BOOT: tap = settings, hold 1 s = calibrate
    uint32_t t = millis();
    while (digitalRead(0) == LOW) delay(10);
    if (millis() - t > 1000) calibrateTouch();
    settingsMenu();
    applySettings();
    last = 0;
  } else if (millis() - online > 60000) {  // lost for 1 minute
    wifiStart();
    online = millis();
    last = 0;
  }
  if (!last || millis() - last >= REFRESH_MS) {
    fetch();
    checkAlert();
    draw();
    last = millis();
  }
  digitalWrite(4, !(alerting && millis() / 300 % 2));  // flash red
  bool dark = isNight() && millis() > wakeUntil;
  int targetBrightness = dark ? NIGHT_LEVEL[opt[O_NIGHT]] : brightness;
  if (targetBrightness != appliedBrightness) {
    lcd.setBrightness(targetBrightness);
    appliedBrightness = targetBrightness;
  }

  int32_t x, y;
  bool touched = lcd.getTouch(&x, &y);
  if (touched && isNight()) {        // a touch wakes the screen for 30 s
    wakeUntil = millis() + 30000;
    if (dark) was = true;            // the waking tap does nothing else
  }
  if (touched && !was) {
    if (!selected.isEmpty() && x >= 244 && x < 272 && y >= 24 && y < 50) {
      selected = "";
    } else if (!selected.isEmpty() && x >= 40 && x < 280 && y >= 20 && y < 210) {
      // Ignore taps inside the open details window.
    } else if (x < 84 && y >= 212) {
      settingsMenu();
      applySettings();
      last = 0;
    } else if (x >= 236 && y < 20) {
      rangeIdx = (rangeIdx + 1) % 4;
      selected = "";
      count = 0;
      last = 0;
    } else {
      selected = "";
      float best = 20;
      for (int i = 0; i < count; i++) {
        int px, py;
        toScreen(planes[i], px, py);
        float d = hypot(x - px, y - py);
        if (d < best) { best = d; selected = planes[i].hex; }
      }
    }
    draw();
  }
  was = touched;
  delay(20);
}

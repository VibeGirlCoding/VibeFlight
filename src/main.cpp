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
String selected;              // hex of tapped plane; empty = nearest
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
const int CX = 100, CY = 120, R = 108;

void toScreen(const Plane &p, int &x, int &y) {
  float r = p.dist / RANGES[rangeIdx] * R, a = radians(p.brg);
  x = CX + r * sin(a);
  y = CY - r * cos(a);
}

int current() {               // selected plane, else nearest
  int best = -1;
  for (int i = 0; i < count; i++) {
    if (planes[i].hex == selected) return i;
    if (best < 0 || planes[i].dist < planes[best].dist) best = i;
  }
  return best;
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
    if (i == sel) radar.drawString(planes[i].call, x + 5, y + 3);
  }
  radar.pushSprite(0, 0);

  lcd.fillRect(200, 0, 120, 240, TFT_NAVY);
  lcd.setTextColor(TFT_WHITE, TFT_NAVY);
  int y = 4;
  auto line = [&](const String &s) { lcd.drawString(s, 205, y); y += 18; };
  line(String("Range ") + RANGES[rangeIdx] + " " + DIST_UNIT[opt[O_UNITS]]);
  line(String("Planes: ") + count);
  y += 8;
  if (sel >= 0) {
    Plane &p = planes[sel];
    const char *dirs[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    line(p.call);
    line(p.type + " " + p.reg);
    line(opt[O_UNITS] == 2 ? String((int)(p.alt * 0.3048)) + " m" : String(p.alt) + " ft");
    line(p.rate > 250 ? "Climbing" : p.rate < -250 ? "Descending" : "Level");
    line(String((int)(p.gs * UNIT_PER_NM[opt[O_UNITS]])) + " " + SPEED_UNIT[opt[O_UNITS]]);
    line(String(p.dist, 1) + " " + DIST_UNIT[opt[O_UNITS]] + " " + dirs[((int)(p.brg + 22.5) / 45) % 8]);
  } else line("Sky clear");
  lcd.drawString(status, 205, 180);
  key(204, 202, 112, 36, "Settings");
}

void fetch() {
  if (WiFi.status() != WL_CONNECTED) { status = "No Wi-Fi"; return; }
  WiFiClientSecure client;
  client.setInsecure();       // skips certificate check (public data only)
  HTTPClient http;
  http.useHTTP10(true);       // no chunking, so we can parse the stream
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
  DeserializationError err =
      deserializeJson(doc, http.getStream(), DeserializationOption::Filter(filter));
  http.end();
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
    p.call = a["flight"] | p.hex.c_str();
    p.call.trim();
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
  status = "Live";
}

void setup() {
  Serial.begin(115200);
  lcd.init();
  lcd.setRotation(1);
  lcd.setFont(&fonts::Font2);
  radar.setColorDepth(8);
  radar.createSprite(200, 240);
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
  lcd.setBrightness(dark ? NIGHT_LEVEL[opt[O_NIGHT]] : brightness);

  int32_t x, y;
  bool touched = lcd.getTouch(&x, &y);
  if (touched && isNight()) {        // a touch wakes the screen for 30 s
    wakeUntil = millis() + 30000;
    if (dark) was = true;            // the waking tap does nothing else
  }
  if (touched && !was) {
    if (x >= 200 && y >= 200) {
      settingsMenu();
      applySettings();
      last = 0;
    } else if (x >= 200) {    // side panel: change range
      rangeIdx = (rangeIdx + 1) % 4;
      selected = "";
      count = 0;
      last = 0;
    } else {                  // radar: select a plane, or clear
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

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
  String hex, call, type, reg, company, squawk;
  float dist, brg, track, gs;
  int alt, rate;
};
const int MAX_PLANES = 40;
Plane planes[MAX_PLANES];
int count = 0;
int rangeIdx = 1;
String selected;              // hex of tapped plane; empty = none
String routeCall, routeOrigin, routeDestination;
String routeOriginName, routeDestinationName, airportPopupName;
bool airportPopupVisible = false;
bool routeLookupPending = false;
String status = "Starting";
bool alerting = false;
String inZone;               // planes already announced
uint32_t wakeUntil = 0;

void applySettings() {
  rangeIdx = opt[O_RANGE];
  selected = "";
  routeLookupPending = false;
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

static String companyFromCallsign(String callsign) {
  struct Carrier {
    const char *code;
    const char *company;
  };
  static const Carrier carriers[] = {
      {"UPS", "UPS Airlines"}, {"FDX", "FedEx Express"},
      {"DAL", "Delta Air Lines"}, {"RYR", "Ryanair"},
      {"PDT", "Piedmont Airlines"},
      {"JIA", "American Eagle"},
      {"AAL", "American Airlines"}, {"UAL", "United Airlines"},
      {"SWA", "Southwest Airlines"}, {"JBU", "JetBlue Airways"},
      {"ASA", "Alaska Airlines"}, {"NKS", "Spirit Airlines"},
      {"FFT", "Frontier Airlines"}, {"AAY", "Allegiant Air"},
      {"ACA", "Air Canada"}, {"BAW", "British Airways"},
      {"DLH", "Lufthansa"}, {"EZY", "easyJet"},
      {"WZZ", "Wizz Air"}, {"KLM", "KLM"},
      {"AFR", "Air France"}, {"UAE", "Emirates"},
      {"QTR", "Qatar Airways"}, {"THY", "Turkish Airlines"}};
  callsign.trim();
  callsign.toUpperCase();
  for (const Carrier &carrier : carriers) {
    size_t prefixLength = strlen(carrier.code);
    if (callsign.startsWith(carrier.code) && callsign.length() > prefixLength &&
        callsign[prefixLength] >= '0' && callsign[prefixLength] <= '9')
      return carrier.company;
  }
  return "";
}

static void drawAirportPopup(const String &name) {
  const int x = 10, y = 76, w = 300, h = 88;
  radar.fillRoundRect(x, y, w, h, 6, TFT_DARKGREY);
  radar.drawRoundRect(x, y, w, h, 6, TFT_GREEN);
  radar.setTextDatum(middle_center);
  radar.setTextColor(TFT_GREEN, TFT_DARKGREY);
  radar.drawString("Airport", 160, 90);

  String lines[3], line, remaining = name;
  int lineCount = 0;
  bool truncated = false;
  while (remaining.length() && lineCount < 3) {
    int split = remaining.indexOf(' ');
    String word = split < 0 ? remaining : remaining.substring(0, split);
    String candidate = line.isEmpty() ? word : line + " " + word;
    if (!line.isEmpty() && radar.textWidth(candidate) > 280) {
      lines[lineCount++] = line;
      line = word;
      if (lineCount == 3) {
        truncated = true;
        break;
      }
    } else {
      line = candidate;
    }
    remaining = split < 0 ? "" : remaining.substring(split + 1);
  }
  if (line.length() && lineCount < 3) lines[lineCount++] = line;
  if ((truncated || remaining.length()) && lineCount) {
    while (lines[lineCount - 1].length() &&
           radar.textWidth(lines[lineCount - 1] + "...") > 280)
      lines[lineCount - 1].remove(lines[lineCount - 1].length() - 1);
    lines[lineCount - 1] += "...";
  }

  radar.setTextColor(TFT_WHITE, TFT_DARKGREY);
  int firstY = lineCount == 1 ? 119 : lineCount == 2 ? 112 : 105;
  for (int i = 0; i < lineCount; i++)
    radar.drawString(lines[i], 160, firstY + i * 15);
  radar.setTextDatum(top_left);
  radar.setTextColor(TFT_WHITE, TFT_BLACK);
}

void draw() {
  int sel = current();
  auto drawKey = [&](int x, int y, int w, int h, const String &text, uint16_t color) {
    radar.fillRoundRect(x + 1, y + 1, w - 2, h - 2, 4, color);
    radar.setTextColor(TFT_WHITE, color);
    radar.setTextDatum(middle_center);
    radar.drawString(text, x + w / 2, y + h / 2);
    radar.setTextDatum(top_left);
    radar.setTextColor(TFT_WHITE, TFT_BLACK);
  };

  if (sel >= 0) {
    const Plane &p = planes[sel];
    const char *dirs[] = {"N", "NE", "E", "SE", "S", "SW", "W", "NW"};
    radar.fillScreen(TFT_BLACK);
    radar.setTextColor(TFT_WHITE, TFT_BLACK);
    radar.drawString("Flight details", 10, 8);
    drawKey(246, 0, 74, 34, "Back", TFT_DARKGREY);
    radar.drawLine(8, 38, 312, 38, TFT_DARKGREEN);

    radar.setTextColor(TFT_CYAN, TFT_BLACK);
    radar.drawString(p.call, 12, 45);
    radar.setTextColor(TFT_WHITE, TFT_BLACK);
    radar.drawString(p.company.isEmpty() ? "Unknown" : p.company, 12, 64);
    radar.drawString(p.type + "  " + p.reg, 12, 83);
    radar.drawString(p.squawk.isEmpty() ? "Unknown" : p.squawk, 166, 45);
    radar.setTextColor(TFT_CYAN, TFT_BLACK);
    radar.drawString(routeOrigin.isEmpty() ? "Loading..." : routeOrigin, 166, 64);
    radar.drawString(routeDestination.isEmpty() ? "Loading..." : routeDestination, 166, 83);
    radar.setTextColor(TFT_WHITE, TFT_BLACK);
    radar.drawLine(8, 104, 312, 104, TFT_DARKGREEN);

    auto field = [&](const char *label, const String &value, int x, int y) {
      radar.setTextColor(TFT_GREEN, TFT_BLACK);
      radar.drawString(label, x, y);
      radar.setTextColor(TFT_WHITE, TFT_BLACK);
      radar.drawString(value, x, y + 17);
    };
    field("ALTITUDE",
          opt[O_UNITS] == 2 ? String((int)(p.alt * 0.3048)) + " m"
                            : String(p.alt) + " ft",
          12, 112);
    field("VERTICAL TREND",
          p.rate > 250 ? "Climbing" : p.rate < -250 ? "Descending" : "Level",
          166, 112);
    field("SPEED",
          String((int)(p.gs * UNIT_PER_NM[opt[O_UNITS]])) + " " + SPEED_UNIT[opt[O_UNITS]],
          12, 154);
    field("DISTANCE",
          String(p.dist, 1) + " " + DIST_UNIT[opt[O_UNITS]],
          166, 154);
    field("BEARING",
          String((int)p.brg) + " deg " + dirs[((int)(p.brg + 22.5) / 45) % 8],
          12, 196);
    field("TRACK",
          String((int)p.track) + " deg " + dirs[((int)(p.track + 22.5) / 45) % 8],
          166, 196);
    if (airportPopupVisible) drawAirportPopup(airportPopupName);
    radar.pushSprite(0, 0);
    return;
  }

  radar.fillScreen(TFT_BLACK);
  radar.drawCircle(CX, CY, R, TFT_DARKGREEN);
  radar.drawCircle(CX, CY, R / 2, TFT_DARKGREEN);
  radar.fillCircle(CX, CY, 2, TFT_WHITE);
  radar.setTextColor(TFT_GREEN);
  radar.drawString("N", CX - 3, 0);
  for (int i = 0; i < count; i++) {
    int x, y;
    toScreen(planes[i], x, y);
    uint16_t c = TFT_CYAN;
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
  drawKey(236, 0, 84, 20,
          String(RANGES[rangeIdx]) + " " + DIST_UNIT[opt[O_UNITS]], TFT_DARKGREY);
  drawKey(4, 212, 78, 26, "Settings", TFT_DARKGREY);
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
  Serial.printf("GET %d heap %lu\n", code,
                static_cast<unsigned long>(ESP.getFreeHeap()));
  if (code != 200) { status = String("HTTP ") + code; http.end(); return; }

  JsonDocument filter, doc;
  for (const char *k : {"hex", "flight", "t", "r", "squawk", "lat", "lon", "alt_baro",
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
    p.company = companyFromCallsign(p.call);
    p.type = a["t"] | "?";
    p.reg = a["r"] | "";
    p.squawk = a["squawk"] | "";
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

void lookupRoute() {
  int sel = current();
  if (sel < 0) return;
  routeOriginName = routeDestinationName = "";
  String call = routeCall;
  call.trim();
  call.toUpperCase();
  if (call.isEmpty() || call == planes[sel].hex) {
    routeOrigin = routeDestination = "Unknown";
    return;
  }
  for (size_t i = 0; i < call.length(); i++) {
    if (!((call[i] >= 'A' && call[i] <= 'Z') || (call[i] >= '0' && call[i] <= '9'))) {
      routeOrigin = routeDestination = "Unknown";
      Serial.println("Skipping route lookup for invalid callsign");
      return;
    }
  }

  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  String url = "https://api.adsbdb.com/v0/callsign/" + call;
  if (!http.begin(client, url)) {
    routeOrigin = routeDestination = "Unavailable";
    Serial.println("Could not start route lookup");
    return;
  }
  http.setUserAgent("CYD-PlaneTracker/1.0");
  int code = http.GET();
  if (code != 200) {
    Serial.printf("Route GET %d\n", code);
    routeOrigin = routeDestination = code == 404 ? "Unknown" : "Unavailable";
    http.end();
    return;
  }

  String payload = http.getString();
  http.end();
  JsonDocument doc;
  DeserializationError err = deserializeJson(doc, payload);
  if (err) {
    Serial.printf("Bad route data: %s\n", err.c_str());
    routeOrigin = routeDestination = "Unavailable";
    return;
  }
  if (doc["response"]["flightroute"].isNull()) {
    routeOrigin = routeDestination = "Unknown";
    return;
  }
  routeOrigin = doc["response"]["flightroute"]["origin"]["iata_code"] | "";
  if (routeOrigin.isEmpty())
    routeOrigin = doc["response"]["flightroute"]["origin"]["icao_code"] | "";
  routeDestination = doc["response"]["flightroute"]["destination"]["iata_code"] | "";
  if (routeDestination.isEmpty())
    routeDestination = doc["response"]["flightroute"]["destination"]["icao_code"] | "";
  routeOriginName = doc["response"]["flightroute"]["origin"]["name"] | "";
  routeDestinationName = doc["response"]["flightroute"]["destination"]["name"] | "";
  if (routeOrigin.isEmpty()) routeOrigin = "Unknown";
  if (routeDestination.isEmpty()) routeDestination = "Unknown";
}

void showLoadingScreen() {
  radar.fillScreen(TFT_BLACK);
  const int x = 160, y = 112;
  radar.drawCircle(x, y, 66, TFT_DARKGREEN);
  radar.drawCircle(x, y, 44, TFT_DARKGREEN);
  radar.drawCircle(x, y, 22, TFT_DARKGREEN);
  radar.drawLine(x - 66, y, x + 66, y, TFT_DARKGREEN);
  radar.drawLine(x, y - 66, x, y + 66, TFT_DARKGREEN);
  radar.drawLine(x, y - 32, x, y + 26, TFT_CYAN);
  radar.drawLine(x, y - 25, x - 24, y + 1, TFT_CYAN);
  radar.drawLine(x, y - 25, x + 24, y + 1, TFT_CYAN);
  radar.drawLine(x - 24, y + 1, x - 9, y - 2, TFT_CYAN);
  radar.drawLine(x + 24, y + 1, x + 9, y - 2, TFT_CYAN);
  radar.drawLine(x - 13, y + 20, x + 13, y + 20, TFT_CYAN);

  radar.setTextDatum(middle_center);
  radar.setTextColor(TFT_WHITE, TFT_BLACK);
  radar.drawString("VibeFlight", x, 18);
  radar.setTextColor(TFT_GREEN, TFT_BLACK);
  radar.drawString("By: VibeGirlCoding and Copilot", x, 36);
  radar.setTextColor(TFT_CYAN, TFT_BLACK);
  radar.drawString("Watching the skies above you", x, 197);
  radar.setTextColor(TFT_GREEN, TFT_BLACK);
  radar.drawString("Loading nearby aircraft...", x, 220);
  radar.setTextDatum(top_left);
  radar.setTextColor(TFT_DARKGREY, TFT_BLACK);
  const String version = "v1.2.0";
  radar.drawString(version, 316 - radar.textWidth(version), 223);
  radar.pushSprite(0, 0);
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
  showLoadingScreen();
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
  if (routeLookupPending) {
    routeLookupPending = false;
    if (!selected.isEmpty() && current() >= 0) {
      lookupRoute();
      draw();
    }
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
    if (!selected.isEmpty()) {
      if (x >= 246 && x < 320 && y < 34) {
        selected = "";
        airportPopupVisible = false;
      } else if (airportPopupVisible) {
        airportPopupVisible = false;
      } else if (x >= 160 && y >= 58 && y < 78 &&
                 !routeOrigin.isEmpty() && routeOrigin != "Unknown" &&
                 routeOrigin != "Unavailable") {
        airportPopupName = routeOriginName.isEmpty()
                               ? "Airport name unavailable"
                               : routeOriginName;
        airportPopupVisible = true;
      } else if (x >= 160 && y >= 78 && y < 99 &&
                 !routeDestination.isEmpty() && routeDestination != "Unknown" &&
                 routeDestination != "Unavailable") {
        airportPopupName = routeDestinationName.isEmpty()
                               ? "Airport name unavailable"
                               : routeDestinationName;
        airportPopupVisible = true;
      }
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
      if (!selected.isEmpty()) {
        int sel = current();
        routeCall = planes[sel].call;
        routeOrigin = routeDestination = "";
        routeOriginName = routeDestinationName = airportPopupName = "";
        airportPopupVisible = false;
        routeLookupPending = true;
      }
    }
    draw();
  }
  was = touched;
  delay(20);
}

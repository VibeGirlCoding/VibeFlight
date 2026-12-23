#pragma once
// Preference screen. Include before settings.h.
#include <time.h>

enum { O_RANGE, O_UNITS, O_MAXALT, O_ALERT, O_BEEP, O_TZ, O_DIM, O_FROM, O_TO, O_NIGHT, O_COUNT };
int opt[O_COUNT] = {1, 0, 0, 0, 0, 0, 0, 22, 7, 2};
const int OPT_N[O_COUNT] = {4, 3, 5, 5, 2, 6, 2, 24, 24, 5};

const int RANGES[] = {5, 10, 25, 50};            // in the chosen unit
const float UNIT_PER_NM[] = {1.0, 1.15078, 1.852};
const char *DIST_UNIT[] = {"nm", "mi", "km"};
const char *SPEED_UNIT[] = {"kt", "mph", "km/h"};
const int MAX_ALT[] = {0, 5000, 10000, 20000, 30000};  // feet, 0 = off
const int ALERT_DIST[] = {0, 1, 2, 3, 5};        // 0 = off
const int NIGHT_LEVEL[] = {0, 10, 25, 60, 100};  // 0 = screen off
const char *TZ_NAME[] = {"Eastern", "Central", "Mountain", "Arizona", "Pacific", "UTC"};
const char *TZ_RULE[] = {"EST5EDT,M3.2.0,M11.1.0", "CST6CDT,M3.2.0,M11.1.0",
  "MST7MDT,M3.2.0,M11.1.0", "MST7", "PST8PDT,M3.2.0,M11.1.0", "UTC0"};

static String optText(int i) {
  int v = opt[i];
  String unit = DIST_UNIT[opt[O_UNITS]];
  switch (i) {
    case O_RANGE: return "Range " + String(RANGES[v]) + " " + unit;
    case O_UNITS: return "Units " + unit;
    case O_MAXALT: return !v ? String("Max alt off")
        : "Below " + (opt[O_UNITS] == 2 ? String((int)(MAX_ALT[v] * 0.3048)) + " m"
                                        : String(MAX_ALT[v]) + " ft");
    case O_ALERT: return v ? "Alert " + String(ALERT_DIST[v]) + " " + unit : String("Alert off");
    case O_BEEP: return v ? "Beep on" : "Beep off";
    case O_TZ: return TZ_NAME[v];
    case O_DIM: return v ? "Night dim on" : "Night dim off";
    case O_FROM: return "Dim at " + String(v) + ":00";
    case O_TO: return "Wake at " + String(v) + ":00";
    default: return v ? "Night light " + String(NIGHT_LEVEL[v] * 100 / 250) + "%"
                      : String("Night: screen off");
  }
}

static void loadOptions() {
  Preferences p;
  p.begin("cfg", false);
  int saved[O_COUNT];
  if (p.getBytes("opt", saved, sizeof(saved)) == sizeof(saved))
    for (int i = 0; i < O_COUNT; i++)
      if (saved[i] >= 0 && saved[i] < OPT_N[i]) opt[i] = saved[i];
}

static void optionsScreen() {
  while (true) {
    lcd.fillScreen(TFT_BLACK);
    lcd.drawString("Tap an item to change it", 70, 4);
    for (int i = 0; i < O_COUNT; i++)
      key((i % 2) * 160, 24 + (i / 2) * 35, 160, 35, optText(i), TFT_NAVY);
    key(100, 202, 120, 38, "Done", TFT_DARKGREEN);
    int32_t x, y;
    waitTap(x, y);
    if (y >= 202) break;
    if (y < 24 || y >= 199) continue;
    int i = (y - 24) / 35 * 2 + (x >= 160);
    opt[i] = (opt[i] + 1) % OPT_N[i];
  }
  Preferences p;
  p.begin("cfg", false);
  p.putBytes("opt", opt, sizeof(opt));
}

static bool isNight() {
  struct tm t;
  if (!opt[O_DIM] || !getLocalTime(&t, 0)) return false;
  int from = opt[O_FROM], to = opt[O_TO], h = t.tm_hour;
  return from <= to ? (h >= from && h < to) : (h >= from || h < to);
}

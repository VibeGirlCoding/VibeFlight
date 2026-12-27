# VibeFlight

VibeFlight is an ESP32-based aircraft radar for a Cheap Yellow Display (CYD). It retrieves nearby aircraft from the public [adsb.lol](https://adsb.lol/) API and plots them on the CYD's touchscreen.

**Current version: v1.2.0** · [Release notes](RELEASE_NOTES_v1.2.0.md) · [Changelog](CHANGELOG.md)

## Features

- Full-screen radar with a label beside each aircraft blip
- Themed startup screen crediting VibeGirlCoding and Copilot while nearby aircraft data loads
- Select a blip to view full-screen details: callsign, recognized airline, type, registration, squawk, route airports, altitude, vertical trend, speed, distance, bearing, and track. Tap a route airport code to see its name.
- Airline names are inferred from recognized callsign prefixes; unrecognized airlines are shown as unknown
- Configurable range, units, altitude filter, proximity alerts, time zone, and night-dimming options
- Touchscreen controls, with the BOOT button as an alternative way to open settings
- Wi-Fi credentials and preferences saved in ESP32 non-volatile storage

Aircraft data refreshes every 15 seconds. The display shows up to the 40 closest aircraft within the selected range. Aircraft without a position or barometric altitude are omitted.

## Hardware

- ESP32 CYD with a 320x240 touchscreen
- USB cable for programming and serial monitoring
- Stable 5 V USB power and a short cable to prevent backlight flicker during Wi-Fi activity
- Wi-Fi access

The display configuration in [`include/display.h`](include/display.h) selects an ST7789 panel by default and configures the XPT2046 touchscreen. For a CYD variant with an ILI9341 panel, set `PANEL_ST7789` to `0` in that file. Other panel variants may require different display settings.

## Build and upload

Install [PlatformIO Core](https://platformio.org/install/cli) or use the PlatformIO extension for VS Code, then open this project directory.

Build the firmware:

```sh
pio run -e cyd
```

Upload it to the connected board:

```sh
pio run -e cyd -t upload
```

If PlatformIO does not select the correct serial port, specify it:

```sh
pio run -e cyd -t upload --upload-port /dev/ttyUSB0
```

To view serial output (115200 baud):

```sh
pio device monitor -e cyd
```

The environment, board, framework, upload speed, and library dependencies are defined in [`platformio.ini`](platformio.ini).

## First-time setup

1. Power on the board. On first setup, the settings menu opens.
2. Select the Wi-Fi row, choose a network, and enter its password.
3. Set your home latitude and longitude in decimal degrees. North and east are positive; south and west are negative.
4. Select **Done** to start the radar.

The network credentials, location, and preferences are stored on the device. To reopen settings, tap **Settings** on the radar or briefly press the BOOT button.

## Using the radar

- Tap near an aircraft blip to open its details on a full-screen view.
- Tap **Back** in the upper-right to return to the radar.
- Tap the range control at the upper-right to cycle through 5, 10, 25, and 50 of the selected distance unit.
- Tap **Settings** at the lower-left to change preferences.
- Hold the BOOT button for about one second to calibrate touch; the settings menu opens afterward.

The default range is 10 nautical miles. The settings menu includes distance and speed units, maximum altitude, proximity alert distance and beep, time zone, and night display options.

## Data and privacy

Aircraft data is requested from `https://api.adsb.lol/v2/lat/{latitude}/lon/{longitude}/dist/{distance}`. The device sends its configured location to that service to retrieve nearby aircraft; latitude and longitude are formatted to four decimal places in the request URL.

When an aircraft is selected, its callsign is sent to `https://api.adsbdb.com/v0/callsign/{callsign}` to look up the route. Airport IATA codes are shown when available, with ICAO codes as a fallback; route data may be unavailable for some flights.

The firmware uses HTTPS but currently skips TLS certificate verification. The feed is public aircraft data, but the connection's server identity is not verified. Do not treat this device or its data as a certified navigation or collision-avoidance system; public ADS-B data may be delayed or incomplete.

## Project layout

- [`src/main.cpp`](src/main.cpp) — application, aircraft requests, radar rendering, and touch controls
- [`include/display.h`](include/display.h) — CYD display and touchscreen configuration
- [`include/wifi_setup.h`](include/wifi_setup.h) — Wi-Fi picker and on-screen password keyboard
- [`include/settings.h`](include/settings.h) — location, brightness, and settings screens
- [`include/options.h`](include/options.h) — radar and display preferences
- [`include/config.h`](include/config.h) — refresh interval

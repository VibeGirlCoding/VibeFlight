# Changelog

## v1.2.0 - 2026-12-26

### Added

- Show an airport's name in a popup when its origin or destination code is tapped.

### Changed

- Display the startup screen as soon as the display initializes and leave it visible while Wi-Fi connects; remove the "Connecting to ..." message.
- Refresh aircraft data and the display every 15 seconds, reducing API polling from every 10 seconds.

## v1.1.0 - 2026-12-24

### Added

- Added a full-screen aircraft details view with a Back button.
- Added airline names inferred from recognized callsign prefixes, including Piedmont Airlines (PDT) and American Eagle (JIA).
- Added squawk and departure/arrival airport codes to flight details. Route lookups use ADSBdb when an aircraft is selected, preferring IATA codes and falling back to ICAO codes.
- Added compass directions to track information.
- Added a themed startup screen with a creator byline and version number.

### Fixed

- Corrected the heap-size format specifier in serial logging.

## v1.0.1 - 2026-12-24

### Fixed

- Resolved backlight flicker during aircraft updates by powering the CYD from a stable 5 V USB supply with a short cable. The flicker was associated with Wi-Fi refreshes and was caused by insufficient or unstable USB power.

### Changed

- Render the radar, status, controls, and flight details into one sprite frame before sending it to the display.
- Update the backlight PWM only when the requested brightness changes.

# Changelog

## v1.0.1 - 2026-12-24

### Fixed

- Resolved backlight flicker during aircraft updates by powering the CYD from a stable 5 V USB supply with a short cable. The flicker was associated with Wi-Fi refreshes and was caused by insufficient or unstable USB power.

### Changed

- Render the radar, status, controls, and flight details into one sprite frame before sending it to the display.
- Update the backlight PWM only when the requested brightness changes.

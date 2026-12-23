#pragma once
#include <Arduino.h>
#include <LovyanGFX.hpp>

// ---- Change these if the picture looks wrong ----
#define PANEL_ST7789 1   // 1 = ST7789 board (some two-USB versions)
#define TFT_INVERT   0   // 1 if colours look like a photo negative
#define TFT_BGR_SWAP 0   // 1 if red and blue are swapped
#define TFT_OFFSET_ROT 0 // 0-7: change if still mirrored or turned

class CYD : public lgfx::LGFX_Device {
#if PANEL_ST7789
  lgfx::Panel_ST7789 panel;
#else
  lgfx::Panel_ILI9341 panel;
#endif
  lgfx::Bus_SPI bus;
  lgfx::Light_PWM light;
  lgfx::Touch_XPT2046 touch;
public:
  CYD() {
    auto b = bus.config();
    b.spi_host = SPI2_HOST; b.freq_write = 40000000; b.freq_read = 16000000;
    b.pin_sclk = 14; b.pin_mosi = 13; b.pin_miso = 12; b.pin_dc = 2;
    bus.config(b); panel.setBus(&bus);

    auto p = panel.config();
    p.pin_cs = 15; p.pin_rst = -1;
    p.panel_width = 240; p.panel_height = 320;
    p.offset_rotation = TFT_OFFSET_ROT;
    p.invert = TFT_INVERT; p.rgb_order = TFT_BGR_SWAP;
    panel.config(p);

    auto l = light.config();
    l.pin_bl = 21; l.freq = 12000; l.pwm_channel = 7;
    light.config(l); panel.setLight(&light);

    auto t = touch.config();
    t.spi_host = -1;  // software SPI, leaves VSPI free for the SD card
    t.freq = 1000000; t.bus_shared = false; t.pin_int = -1;
    t.pin_sclk = 25; t.pin_mosi = 32; t.pin_miso = 39; t.pin_cs = 33;
    t.x_min = 300; t.x_max = 3900; t.y_min = 200; t.y_max = 3800;
    touch.config(t); panel.setTouch(&touch);
    setPanel(&panel);
  }
};


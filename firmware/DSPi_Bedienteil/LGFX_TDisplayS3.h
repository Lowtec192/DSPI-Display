// LGFX_TDisplayS3.h - LovyanGFX-Konfiguration fuer LilyGO T-Display S3 (nicht AMOLED)
// ST7789, 170x320, 8-Bit-Parallelbus (Intel 8080) ueber das LCD_CAM-Peripheral.
// Pinbelegung laut LilyGO pin_config.h.
#pragma once
#include <LovyanGFX.hpp>

class LGFX_TDisplayS3 : public lgfx::LGFX_Device {
  lgfx::Panel_ST7789  _panel;
  lgfx::Bus_Parallel8 _bus;

 public:
  LGFX_TDisplayS3() {
    {
      auto cfg = _bus.config();
      cfg.freq_write = 20000000;
      cfg.pin_wr = 8;
      cfg.pin_rd = 9;
      cfg.pin_rs = 7;   // D/C
      cfg.pin_d0 = 39;
      cfg.pin_d1 = 40;
      cfg.pin_d2 = 41;
      cfg.pin_d3 = 42;
      cfg.pin_d4 = 45;
      cfg.pin_d5 = 46;
      cfg.pin_d6 = 47;
      cfg.pin_d7 = 48;
      _bus.config(cfg);
      _panel.setBus(&_bus);
    }
    {
      auto cfg = _panel.config();
      cfg.pin_cs   = 6;
      cfg.pin_rst  = 5;
      cfg.pin_busy = -1;
      cfg.memory_width  = 240;   // ST7789-RAM ist 240x320, sichtbar sind 170 Spalten
      cfg.memory_height = 320;
      cfg.panel_width   = 170;
      cfg.panel_height  = 320;
      cfg.offset_x = 35;
      cfg.offset_y = 0;
      cfg.offset_rotation = 0;
      cfg.readable   = false;
      cfg.invert     = true;
      cfg.rgb_order  = false;
      cfg.dlen_16bit = false;
      cfg.bus_shared = false;
      _panel.config(cfg);
    }
    setPanel(&_panel);
    // Hintergrundbeleuchtung (GPIO38) schaltet der Sketch selbst per digitalWrite.
  }
};

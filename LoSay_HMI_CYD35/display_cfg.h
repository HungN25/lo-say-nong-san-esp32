// =============================================================================
//  display_cfg.h - Cau hinh LovyanGFX cho ESP32 CYD 3.5" (ESP32-3248S035)
//
//  Man hinh : ST7796 480x320, SPI  (SCK 14, MOSI 13, MISO 12, CS 15, DC 2, den nen 27)
//  Cam ung  : ESP32-3248S035R = dien tro XPT2046 (chung bus SPI, CS 33, IRQ 36)
//             ESP32-3248S035C = dien dung GT911   (I2C SDA 33, SCL 32, RST 25)
// =============================================================================
#pragma once
#define LGFX_USE_V1
#include <LovyanGFX.hpp>

// ---------------------------- TUY CHON ------------------------------------
#define TOUCH_CAPACITIVE   0     // 0 = ban "R" cam ung dien tro (pho bien) | 1 = ban "C" cam ung dien dung
#define SCREEN_ROTATION    1     // 1 hoac 3: xoay ngang (doi neu hinh bi nguoc 180 do)
#define PANEL_INVERT       0     // doi thanh 1 neu mau bi dao (nen trang, chu den)
#define PANEL_RGB_ORDER    0     // doi thanh 1 neu do <-> xanh duong bi trao
#define BACKLIGHT_FULL     255
#define BACKLIGHT_DIM      50    // do sang khi khong cham man hinh mot luc
#define BACKLIGHT_DIM_MS   180000
// ---------------------------------------------------------------------------

class LGFX : public lgfx::LGFX_Device {
  lgfx::Panel_ST7796 _panel;
  lgfx::Bus_SPI      _bus;
  lgfx::Light_PWM    _light;
#if TOUCH_CAPACITIVE
  lgfx::Touch_GT911   _touch;
#else
  lgfx::Touch_XPT2046 _touch;
#endif

public:
  LGFX(void) {
    {
      auto cfg = _bus.config();
      cfg.spi_host    = SPI2_HOST;      // HSPI
      cfg.spi_mode    = 0;
      cfg.freq_write  = 40000000;
      cfg.freq_read   = 16000000;
      cfg.spi_3wire   = false;
      cfg.use_lock    = true;
      cfg.dma_channel = SPI_DMA_CH_AUTO;
      cfg.pin_sclk    = 14;
      cfg.pin_mosi    = 13;
      cfg.pin_miso    = 12;
      cfg.pin_dc      = 2;
      _bus.config(cfg);
      _panel.setBus(&_bus);
    }
    {
      auto cfg = _panel.config();
      cfg.pin_cs           = 15;
      cfg.pin_rst          = -1;
      cfg.pin_busy         = -1;
      cfg.panel_width      = 320;
      cfg.panel_height     = 480;
      cfg.offset_x         = 0;
      cfg.offset_y         = 0;
      cfg.offset_rotation  = 0;
      cfg.dummy_read_pixel = 8;
      cfg.dummy_read_bits  = 1;
      cfg.readable         = false;
      cfg.invert           = PANEL_INVERT;
      cfg.rgb_order        = PANEL_RGB_ORDER;
      cfg.dlen_16bit       = false;
      cfg.bus_shared       = true;       // XPT2046 dung chung bus SPI
      _panel.config(cfg);
    }
    {
      auto cfg = _light.config();
      cfg.pin_bl      = 27;
      cfg.invert      = false;
      cfg.freq        = 12000;
      cfg.pwm_channel = 7;
      _light.config(cfg);
      _panel.setLight(&_light);
    }
    {
      auto cfg = _touch.config();
#if TOUCH_CAPACITIVE
      cfg.x_min = 0;   cfg.x_max = 319;
      cfg.y_min = 0;   cfg.y_max = 479;
      cfg.pin_int    = -1;               // chan INT cua GT911 khong noi tren board nay
      cfg.pin_rst    = 25;
      cfg.bus_shared = false;
      cfg.offset_rotation = 0;
      cfg.i2c_port   = 1;
      cfg.i2c_addr   = 0x5D;             // mot so board dung 0x14
      cfg.pin_sda    = 33;
      cfg.pin_scl    = 32;
      cfg.freq       = 400000;
#else
      cfg.x_min = 300;  cfg.x_max = 3900;   // gia tri tho - se duoc can chinh lai khi chay lan dau
      cfg.y_min = 200;  cfg.y_max = 3800;
      cfg.pin_int    = 36;
      cfg.bus_shared = true;
      cfg.offset_rotation = 0;
      cfg.spi_host   = SPI2_HOST;
      cfg.freq       = 1000000;
      cfg.pin_sclk   = 14;
      cfg.pin_mosi   = 13;
      cfg.pin_miso   = 12;
      cfg.pin_cs     = 33;
#endif
      _touch.config(cfg);
      _panel.setTouch(&_touch);
    }
    setPanel(&_panel);
  }
};

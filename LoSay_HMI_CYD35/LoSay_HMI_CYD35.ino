// =============================================================================
//  LoSay_HMI_CYD35.ino  -  MAN HINH DIEU KHIEN LO SAY  (ESP32 CYD 3.5" - ESP32-035 / ESP32-3248S035)
//
//  Man hinh nay chi lam giao dien: moi viec do, dieu khien, Wi-Fi, Web do ESP32-S3 dam nhan.
//  Hai board noi voi nhau bang UART 115200 (giao thuc trong losay_proto.h).
//
//  Board trong Arduino IDE : "ESP32 Dev Module"   (Partition Scheme mac dinh la du: ~820 KB)
//  Thu vien can cai        : "lvgl" 9.x  +  "LovyanGFX"
//  QUAN TRONG              : chep file lv_conf.h (kem theo) vao thu muc Arduino/libraries/
//                            (ngang hang voi thu muc lvgl) - xem HUONG_DAN.md
//
//  Dau day UART: cong P3 tren CYD (KHONG phai P1 - P1 la UART0, dung chung voi cong USB):
//      CYD GPIO22 (TX)  ---->  ESP32-S3 GPIO15 (RX)
//      CYD GPIO35 (RX)  <----  ESP32-S3 GPIO16 (TX)
//      CYD GND          -----  ESP32-S3 GND
//
//  Can lai cam ung : Menu > He thong > "Chinh cam ung", hoac GIU NUT BOOT 2 giay khi dang chay.
//  Khi co truc trac: mo Serial Monitor 115200 - chuong trinh tu bao tinh trang man hinh va UART.
// =============================================================================
#include <lvgl.h>
#include <Preferences.h>
#include "display_cfg.h"
#include "losay_proto.h"
#include "ui.h"

#define PIN_UART_RX   35      // cong P3 (chan chi doc)
#define PIN_UART_TX   22      // cong P3
#define PIN_BOOT      0       // nut BOOT tren board
#define PIN_LED_R     4       // LED RGB tren board: muc THAP = sang
#define PIN_LED_G     16
#define PIN_LED_B     17
#define DRAW_LINES    40      // so dong ve moi lan (bo dem = 480 x 40 x 2 byte)

// Ve giao dien LVGL can nhieu stack hon muc mac dinh 8 KB cua Arduino
SET_LOOP_TASK_STACK_SIZE(16 * 1024);

static LGFX        lcd;
static LsRx        rx;
static Preferences prefs;
static bool        dimmed = false;
static uint32_t    nFlush = 0;        // so vung LVGL da day ra man hinh
static uint32_t    nRxByte = 0;       // so byte UART da nhan
static uint32_t    nRxFrame = 0;      // so khung hop le da nhan

// Bo dem ve. BAT BUOC can le theo LV_DRAW_BUF_ALIGN (4 byte): neu nam o dia chi le,
// LVGL tu choi bo dem ma khong bao gi -> man hinh den hoan toan.
static uint8_t drawBuf[UI_W * DRAW_LINES * 2] __attribute__((aligned(LV_DRAW_BUF_ALIGN)));

// ------------------------------ LVGL <-> phan cung --------------------------
static uint32_t tick_cb(void) { return millis(); }

static void flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px) {
  uint32_t w = lv_area_get_width(area), h = lv_area_get_height(area);
  lcd.startWrite();
  lcd.setAddrWindow(area->x1, area->y1, w, h);
  lcd.writePixels((lgfx::rgb565_t *)px, w * h);
  lcd.endWrite();
  nFlush++;
  lv_display_flush_ready(disp);
}

static void touch_cb(lv_indev_t *indev, lv_indev_data_t *data) {
  (void)indev;
  int32_t x = 0, y = 0;
  if (lcd.getTouch(&x, &y)) {
    // cham sat mep co the cho toa do am / vuot man hinh -> dua ve trong man hinh
    data->point.x = constrain(x, (int32_t)0, (int32_t)(UI_W - 1));
    data->point.y = constrain(y, (int32_t)0, (int32_t)(UI_H - 1));
    data->state = LV_INDEV_STATE_PRESSED;
  } else {
    data->state = LV_INDEV_STATE_RELEASED;
  }
}

#if LV_USE_LOG
static void log_cb(lv_log_level_t level, const char *msg) { (void)level; Serial.print("[LVGL] "); Serial.print(msg); }
#endif

// ------------------------------ Ham ui.h yeu cau ----------------------------
void hmi_send(const char *body) {
  char frame[LS_MAX_FRAME + 8];
  size_t n = ls_frame(frame, sizeof(frame), body);
  if (n) Serial2.write((const uint8_t *)frame, n);
}

bool hmi_touch_is_resistive(void) { return TOUCH_CAPACITIVE == 0; }

#if !TOUCH_CAPACITIVE
// So lieu can chinh hop le khi 2 cap goc doi dien cach nhau du xa (thang do cua XPT2046: 0..4095)
static bool cal_ok(const uint16_t *c) {
  auto dist = [c](int a, int b) {
    int dx = (int)c[a * 2] - (int)c[b * 2], dy = (int)c[a * 2 + 1] - (int)c[b * 2 + 1];
    return (int)sqrtf((float)dx * dx + (float)dy * dy);
  };
  return dist(0, 3) > 2000 && dist(1, 2) > 2000;
}
#endif

// Can chinh cam ung dien tro: cham lan luot vao dau trang o 4 goc. Ket qua luu vao bo nho.
void hmi_touch_calibrate(void) {
#if !TOUCH_CAPACITIVE
  uint16_t cal[8];
  for (int lan = 1; lan <= 3; lan++) {
    lcd.fillScreen(TFT_BLACK);
    lcd.setTextColor(TFT_WHITE, TFT_BLACK);
    lcd.setTextDatum(middle_center);
    lcd.setTextSize(2);
    lcd.drawString(lan == 1 ? "CHAM VAO DAU TRANG O TUNG GOC" : "CHUA DUNG - CHAM LAI TUNG GOC", lcd.width() / 2, lcd.height() / 2);
    lcd.calibrateTouch(cal, TFT_WHITE, TFT_BLACK, 24);
    Serial.printf("[HMI] can cam ung: (%u,%u) (%u,%u) (%u,%u) (%u,%u) -> %s\n", cal[0], cal[1], cal[2], cal[3],
                  cal[4], cal[5], cal[6], cal[7], cal_ok(cal) ? "dat" : "khong dat");
    if (cal_ok(cal)) { prefs.putBytes("cal", cal, sizeof(cal)); break; }
  }
  lcd.fillScreen(TFT_BLACK);
#endif
}

static void touch_setup(void) {
#if !TOUCH_CAPACITIVE
  uint16_t cal[8];
  if (prefs.getBytesLength("cal") == sizeof(cal) && prefs.getBytes("cal", cal, sizeof(cal)) == sizeof(cal) && cal_ok(cal)) {
    lcd.setTouchCalibrate(cal);
  } else {
    hmi_touch_calibrate();              // lan dau bat may
  }
#endif
}

// ------------------------------ Tu kiem tra + chan doan ---------------------
// 2 giay sau khi khoi dong: neu LVGL chua ve gi thi bao loi thang len man hinh (khong de man hinh den).
static void self_check(void) {
  static bool     done = false;
  static uint32_t t0 = 0;
  if (done) return;
  if (t0 == 0) { t0 = millis() | 1; return; }
  if (millis() - t0 < 2000) return;
  done = true;
  Serial.printf("[HMI] LVGL %d.%d.%d da ve %lu vung | RAM trong %lu | stack con %lu byte\n",
                lv_version_major(), lv_version_minor(), lv_version_patch(), (unsigned long)nFlush,
                (unsigned long)ESP.getFreeHeap(), (unsigned long)uxTaskGetStackHighWaterMark(NULL));
  if (nFlush == 0) {
    Serial.println("[HMI] LOI: LVGL khong ve duoc man hinh nao (kiem tra lv_conf.h va phien ban thu vien lvgl)");
    lcd.fillScreen(TFT_RED);
    lcd.setTextColor(TFT_WHITE, TFT_RED);
    lcd.setTextDatum(middle_center);
    lcd.setTextSize(2);
    lcd.drawString("LOI: LVGL KHONG VE DUOC", lcd.width() / 2, lcd.height() / 2 - 14);
    lcd.drawString("XEM SERIAL MONITOR 115200", lcd.width() / 2, lcd.height() / 2 + 14);
  }
}

// Bao tinh trang UART: khi co ket noi, khi mat ket noi va moi 10 giay neu chua ket noi
static void uart_report(void) {
  static uint32_t tLast = 0, frameLast = 0, byteLast = 0;
  static bool     up = false;
  if (!up && nRxFrame != frameLast) { up = true; Serial.println("[UART] da nhan du lieu tu ESP32-S3"); }
  if (millis() - tLast < 10000) return;
  tLast = millis();
  if (nRxFrame == frameLast) {
    up = false;
    Serial.printf("[UART] CHUA nhan duoc khung nao trong 10 giay (byte la: %lu, khung loi: %lu)%s\n",
                  (unsigned long)(nRxByte - byteLast), (unsigned long)rx.badFrames,
                  nRxByte == byteLast ? " -> kiem tra: S3 da chay chua; cap cam cong P3 (khong phai P1); S3 GPIO16 -> CYD GPIO35; GND chung" : "");
  }
  frameLast = nRxFrame; byteLast = nRxByte;
}

// Giu nut BOOT 2 giay khi dang chay -> can lai cam ung (dung khi can sai den muc khong bam duoc menu)
static void boot_button(void) {
#if !TOUCH_CAPACITIVE
  static uint32_t t0 = 0;
  static bool     armed = false;        // phai thay nut nha ra truoc, tranh kich nham khi chan bi keo thap san
  if (digitalRead(PIN_BOOT) == HIGH) { armed = true; t0 = 0; return; }
  if (!armed) return;
  if (t0 == 0) { t0 = millis() | 1; return; }
  if (millis() - t0 < 2000) return;
  armed = false;
  hmi_touch_calibrate();
  lv_obj_invalidate(lv_screen_active());
#endif
}

// LED RGB: xanh la = san sang, vang (do + xanh la) = dang say, do = loi hoac mat ket noi
static void led_update(void) {
  static int shown = -1;
  int c = ui_led();
  if (c == shown) return;
  shown = c;
  digitalWrite(PIN_LED_R, (c == UI_LED_RED || c == UI_LED_YELLOW) ? LOW : HIGH);
  digitalWrite(PIN_LED_G, (c == UI_LED_GREEN || c == UI_LED_YELLOW) ? LOW : HIGH);
  digitalWrite(PIN_LED_B, HIGH);
  static const char *ten[] = { "tat", "XANH LA (san sang)", "VANG (dang say)", "DO (loi / mat ket noi)" };
  Serial.printf("[LED] %s\n", ten[c]);
}

// =============================================================================
void setup() {
  Serial.begin(115200);
  Serial2.setRxBufferSize(2048);        // ve man hinh co the mat vai chuc ms -> can bo dem lon
  Serial2.begin(LS_BAUD, SERIAL_8N1, PIN_UART_RX, PIN_UART_TX);
  // Dong "gpio_pullup_en ... input-only pad has no internal PU" luc khoi dong la do GPIO35: vo hai.

  pinMode(PIN_BOOT, INPUT_PULLUP);
  const int led[3] = { PIN_LED_R, PIN_LED_G, PIN_LED_B };   // tat LED RGB, led_update() se dieu khien
  for (int i = 0; i < 3; i++) { pinMode(led[i], OUTPUT); digitalWrite(led[i], HIGH); }

  prefs.begin("losay-hmi", false);
  lcd.init();
  lcd.setRotation(SCREEN_ROTATION);
  lcd.setBrightness(BACKLIGHT_FULL);
  lcd.fillScreen(TFT_BLACK);
  touch_setup();

  lv_init();
#if LV_USE_LOG
  lv_log_register_print_cb(log_cb);
#endif
  lv_tick_set_cb(tick_cb);
  lv_display_t *disp = lv_display_create(UI_W, UI_H);
  lv_display_set_buffers(disp, drawBuf, NULL, sizeof(drawBuf), LV_DISPLAY_RENDER_MODE_PARTIAL);
  lv_display_set_flush_cb(disp, flush_cb);
  lv_indev_t *indev = lv_indev_create();
  lv_indev_set_type(indev, LV_INDEV_TYPE_POINTER);
  lv_indev_set_read_cb(indev, touch_cb);

  ui_init();
  Serial.println("[HMI] san sang");
}

void loop() {
  // nhan khung tu ESP32-S3
  while (Serial2.available()) {
    nRxByte++;
    if (rx.feed((char)Serial2.read())) { nRxFrame++; ui_on_frame(rx.buf); }
  }
  ui_bad_frames_set(rx.badFrames);
  ui_tick(millis());

  lv_timer_handler();

  led_update();
  self_check();
  uart_report();
  boot_button();

  // giam do sang khi khong ai cham (tiet kiem dien)
  bool idle = lv_display_get_inactive_time(NULL) > BACKLIGHT_DIM_MS;
  if (idle != dimmed) {
    dimmed = idle;
    lcd.setBrightness(dimmed ? BACKLIGHT_DIM : BACKLIGHT_FULL);
  }
  delay(5);
}

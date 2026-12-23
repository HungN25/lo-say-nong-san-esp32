// =============================================================================
//  ui.h - Giao dien LVGL cho man hinh lo say (ESP32 CYD 3.5", 480x320 ngang)
//  Phan giao dien khong phu thuoc phan cung: sketch chi can cung cap 3 ham ben duoi.
// =============================================================================
#pragma once
#include <lvgl.h>
#include "losay_proto.h"

#define UI_W           480
#define UI_H           320
#define UI_FW_VERSION  "1.2"
#define UI_LINK_TIMEOUT_MS  3000     // qua 3 s khong nhan khung S -> bao MAT KET NOI

// ---- Sketch (.ino) phai dinh nghia ----
void hmi_send(const char *body);         // gui 1 khung toi ESP32-S3 (them $...*HH\n)
bool hmi_touch_is_resistive(void);       // true: man hinh cam ung dien tro (can can chinh)
void hmi_touch_calibrate(void);          // chay can chinh cam ung roi ve lai man hinh

// ---- Sketch goi ----
void ui_init(void);                      // tao toan bo man hinh (sau khi lv_init + display)
void ui_on_frame(char *body);            // dua vao 1 khung hop le vua nhan (se bi sua noi dung)
void ui_tick(uint32_t now_ms);           // goi trong loop(): theo doi mat ket noi, het gio quet
enum UiLed { UI_LED_OFF, UI_LED_GREEN, UI_LED_YELLOW, UI_LED_RED };
UiLed ui_led(void);                      // mau LED trang thai: xanh = san sang, vang = dang say, do = loi
uint32_t ui_bad_frames_set(uint32_t n);  // bao so khung loi de hien o man hinh He thong

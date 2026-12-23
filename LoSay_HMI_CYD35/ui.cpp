// =============================================================================
//  ui.cpp - Giao dien LVGL 9.x cho lo say nong san
//
//  Man hinh chinh : widget NHIET DO, DO AM, THOI GIAN bam vao de doi thong so;
//                   CONG SUAT, LOAI NONG SAN, nut BAT DAU / DUNG.
//  Menu           : Loai nong san | Wi-Fi | PID Tuning | Ma QR Web | He thong
//
//  Quy uoc: moi thay doi chi gui sang ESP32-S3 khi bam "LUU".
// =============================================================================
#include "ui.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
#include <stdint.h>

LV_FONT_DECLARE(font_vn_14)
LV_FONT_DECLARE(font_vn_18)
LV_FONT_DECLARE(font_vn_24)
LV_FONT_DECLARE(font_num_30)
LV_FONT_DECLARE(font_num_46)
LV_FONT_DECLARE(font_icon_40)

#define F14  (&font_vn_14)
#define F18  (&font_vn_18)
#define F24  (&font_vn_24)
#define FN30 (&font_num_30)
#define FN46 (&font_num_46)
#define FI40 (&font_icon_40)

// ---- mau sac ----
#define C_BG     0x0F141A
#define C_CARD   0x1A222C
#define C_CARD2  0x26313E
#define C_LINE   0x2F3B49
#define C_TEXT   0xEEF2F6
#define C_MUTED  0x93A1B0
#define C_HOT    0xFF8A3D
#define C_WET    0x3DB8FF
#define C_OK     0x2FB872
#define C_BAD    0xE5484D
#define C_WARN   0xF5A524
#define C_DARK   0x06110B

// ---- bieu tuong (FontAwesome, da gop vao font_vn_xx / font_icon_40) ----
#define ICO_THERMO  "\xEF\x8B\x89"
#define ICO_TINT    "\xEF\x81\x83"
#define ICO_CLOCK   "\xEF\x80\x97"
#define ICO_FIRE    "\xEF\x81\xAD"
#define ICO_QR      "\xEF\x80\xA9"
#define ICO_SLIDERS "\xEF\x87\x9E"
#define ICO_SEED    "\xEF\x93\x98"
#define ICO_LOCK    "\xEF\x80\xA3"

enum { SCR_MAIN, SCR_MENU, SCR_PRESET, SCR_WIFI, SCR_PASS, SCR_PID, SCR_QR, SCR_SYS, SCR_COUNT };
static lv_obj_t *scr[SCR_COUNT];
static int       cur_scr = SCR_MAIN;

// ---- du lieu tu bo dieu khien ----
static LsStatus   st;
static bool       have_st = false, link_ok = false;
static uint32_t   now = 0, last_rx = 0;
static uint8_t    last_seq = 0;
static LsWifiInfo wf;
static bool       have_wf = false;
static float      pid_cur[3] = { LS_DEF_KP, LS_DEF_KI, LS_DEF_KD };
static float      pid_edit[3] = { LS_DEF_KP, LS_DEF_KI, LS_DEF_KD };
static bool       pid_dirty = false;
static uint32_t   bad_frames = 0;
static bool       s3_reboot = false;     // bo dieu khien tu khoi dong lai khi dang say

static bool live(void) { return link_ok && have_st; }

// Gui lenh can ESP32-S3 phan hoi (khung "A"). Neu khong thay phan hoi, ui_tick() se bao:
// truong hop hay gap la day chi thong mot chieu (man hinh nhan duoc nhung S3 khong nhan duoc).
static uint32_t ack_t0 = 0;
static void cmd(const char *body) { ack_t0 = now | 1; hmi_send(body); }

// LVGL 9.6 doi ten cac ham bat/tat co (flag); boc lai de chay duoc voi moi ban 9.x
#if LVGL_VERSION_MAJOR > 9 || (LVGL_VERSION_MAJOR == 9 && LVGL_VERSION_MINOR >= 6)
static void set_hidden(lv_obj_t *o, bool v)   { if (lv_obj_is_hidden(o) != v) lv_obj_set_hidden(o, v); }
static void o_clickable(lv_obj_t *o, bool v)  { lv_obj_set_clickable(o, v); }
static void o_scrollable(lv_obj_t *o, bool v) { lv_obj_set_scrollable(o, v); }
#else
static void o_flag(lv_obj_t *o, lv_obj_flag_t f, bool v) { if (v) lv_obj_add_flag(o, f); else lv_obj_remove_flag(o, f); }
static void set_hidden(lv_obj_t *o, bool v)   { if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN) != v) o_flag(o, LV_OBJ_FLAG_HIDDEN, v); }
static void o_clickable(lv_obj_t *o, bool v)  { o_flag(o, LV_OBJ_FLAG_CLICKABLE, v); }
static void o_scrollable(lv_obj_t *o, bool v) { o_flag(o, LV_OBJ_FLAG_SCROLLABLE, v); }
#endif

// =============================================================================
//  Ham dung chung
// =============================================================================
static lv_obj_t *box(lv_obj_t *parent, int x, int y, int w, int h, uint32_t bg, int radius) {
  lv_obj_t *o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_set_pos(o, x, y);
  lv_obj_set_size(o, w, h);
  lv_obj_set_style_bg_color(o, lv_color_hex(bg), 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(o, radius, 0);
  o_scrollable(o, false);
  o_clickable(o, false);
  return o;
}

static lv_obj_t *text(lv_obj_t *parent, const lv_font_t *f, uint32_t color, const char *s) {
  lv_obj_t *l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, f, 0);
  lv_obj_set_style_text_color(l, lv_color_hex(color), 0);
  lv_label_set_text(l, s);
  return l;
}

static lv_obj_t *text_at(lv_obj_t *parent, int x, int y, const lv_font_t *f, uint32_t color, const char *s) {
  lv_obj_t *l = text(parent, f, color, s);
  lv_obj_set_pos(l, x, y);
  return l;
}

// chi ve lai khi noi dung thay doi (man hinh SPI ve cham -> tranh ve thua)
static void set_text(lv_obj_t *l, const char *s) {
  if (strcmp(lv_label_get_text(l), s) != 0) lv_label_set_text(l, s);
}

static void set_color(lv_obj_t *o, lv_style_prop_t prop, uint32_t c) {
  lv_style_value_t v;
  lv_color_t n = lv_color_hex(c);
  if (lv_obj_get_local_style_prop(o, prop, &v, 0) == LV_STYLE_RES_FOUND && lv_color_eq(v.color, n)) return;
  v.color = n;
  lv_obj_set_local_style_prop(o, prop, v, 0);
}
static void set_bg(lv_obj_t *o, uint32_t c) { set_color(o, LV_STYLE_BG_COLOR, c); }
static void set_fg(lv_obj_t *o, uint32_t c) { set_color(o, LV_STYLE_TEXT_COLOR, c); }

static lv_obj_t *button(lv_obj_t *parent, int x, int y, int w, int h, uint32_t bg, const lv_font_t *f,
                        const char *s, lv_event_cb_t cb, void *ud) {
  lv_obj_t *b = lv_button_create(parent);
  lv_obj_set_pos(b, x, y);
  lv_obj_set_size(b, w, h);
  lv_obj_set_style_bg_color(b, lv_color_hex(bg), 0);
  lv_obj_set_style_radius(b, 10, 0);
  lv_obj_set_style_shadow_width(b, 0, 0);
  lv_obj_set_style_pad_all(b, 0, 0);
  lv_obj_t *l = text(b, f, C_TEXT, s);
  lv_obj_center(l);
  if (cb) lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, ud);
  return b;
}
static lv_obj_t *btn_label(lv_obj_t *b) { return lv_obj_get_child(b, 0); }

// "the" bam duoc: sang len khi nhan
static lv_obj_t *card(lv_obj_t *parent, int x, int y, int w, int h, lv_event_cb_t cb) {
  lv_obj_t *c = box(parent, x, y, w, h, C_CARD, 12);
  if (cb) {
    o_clickable(c, true);
    lv_obj_set_style_bg_color(c, lv_color_hex(C_CARD2), LV_STATE_PRESSED);
    lv_obj_add_event_cb(c, cb, LV_EVENT_CLICKED, NULL);
  }
  return c;
}

static void show(int idx);
static void go_cb(lv_event_t *e) { show((int)(intptr_t)lv_event_get_user_data(e)); }

static lv_obj_t *new_screen(void) {
  lv_obj_t *s = lv_obj_create(NULL);
  lv_obj_remove_style_all(s);
  lv_obj_set_style_bg_color(s, lv_color_hex(C_BG), 0);
  lv_obj_set_style_bg_opa(s, LV_OPA_COVER, 0);
  o_scrollable(s, false);
  return s;
}

// thanh tieu de cua man hinh con: [<] Tieu de
static void header(lv_obj_t *s, const char *title, int back_to) {
  box(s, 0, 0, UI_W, 40, C_CARD, 0);
  button(s, 4, 2, 60, 36, C_CARD2, F18, LV_SYMBOL_LEFT, go_cb, (void *)(intptr_t)back_to);
  text_at(s, 76, 9, F18, C_TEXT, title);
}

// =============================================================================
//  Thong bao ngan (toast)
// =============================================================================
static lv_obj_t   *toast_box, *toast_lbl;
static lv_timer_t *toast_tmr;

static void toast_hide_cb(lv_timer_t *t) { (void)t; set_hidden(toast_box, true); lv_timer_pause(toast_tmr); }

static void toast(const char *msg, uint32_t color) {
  lv_label_set_text(toast_lbl, msg);
  set_bg(toast_box, color);
  set_fg(toast_lbl, color == C_WARN || color == C_OK ? C_DARK : C_TEXT);
  lv_obj_align(toast_box, LV_ALIGN_TOP_MID, 0, 3);
  set_hidden(toast_box, false);
  lv_timer_reset(toast_tmr);
  lv_timer_resume(toast_tmr);
}

static void toast_build(void) {
  toast_box = lv_obj_create(lv_layer_top());
  lv_obj_remove_style_all(toast_box);
  lv_obj_set_size(toast_box, LV_SIZE_CONTENT, LV_SIZE_CONTENT);
  lv_obj_set_style_bg_opa(toast_box, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(toast_box, 10, 0);
  lv_obj_set_style_pad_hor(toast_box, 16, 0);
  lv_obj_set_style_pad_ver(toast_box, 7, 0);
  o_clickable(toast_box, false);
  toast_lbl = text(toast_box, F18, C_TEXT, "");
  set_hidden(toast_box, true);
  toast_tmr = lv_timer_create(toast_hide_cb, 2500, NULL);
  lv_timer_pause(toast_tmr);
}

static const char *ack_text(int code) {
  switch (code) {
    case LS_ACK_BUSY:   return "Đang sấy – bấm DỪNG trước khi đổi";
    case LS_ACK_RANGE:  return "Giá trị ngoài giới hạn";
    case LS_ACK_FORMAT: return "Lệnh sai định dạng";
    case LS_ACK_SENSOR: return "Cảm biến DHT22 chưa sẵn sàng";
    case LS_ACK_FAULT:  return "Không thực hiện được";
    default:            return "Đã lưu";
  }
}

// =============================================================================
//  Hop xac nhan
// =============================================================================
static lv_obj_t *cf_ov, *cf_msg;
static void (*cf_yes)(void) = NULL;

static void cf_close_cb(lv_event_t *e) {
  bool yes = (intptr_t)lv_event_get_user_data(e) != 0;
  set_hidden(cf_ov, true);
  if (yes && cf_yes) cf_yes();
}
static void confirm_open(const char *msg, void (*yes)(void)) {
  cf_yes = yes;
  lv_label_set_text(cf_msg, msg);
  set_hidden(cf_ov, false);
}
static void confirm_build(void) {
  cf_ov = box(lv_layer_top(), 0, 0, UI_W, UI_H, 0x000000, 0);
  lv_obj_set_style_bg_opa(cf_ov, LV_OPA_70, 0);
  o_clickable(cf_ov, true);              // chan cham xuong lop duoi
  lv_obj_t *p = box(cf_ov, 70, 70, 340, 180, C_CARD, 14);
  cf_msg = text(p, F18, C_TEXT, "");
  lv_obj_set_width(cf_msg, 300);
  lv_label_set_long_mode(cf_msg, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_align(cf_msg, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_pos(cf_msg, 20, 22);
  button(p, 20, 116, 144, 48, C_CARD2, F18, "HỦY", cf_close_cb, (void *)0);
  button(p, 176, 116, 144, 48, C_BAD, F18, "ĐỒNG Ý", cf_close_cb, (void *)1);
  set_hidden(cf_ov, true);
}

// =============================================================================
//  Ban phim so
// =============================================================================
typedef void (*num_cb_t)(float v);
static lv_obj_t *np_ov, *np_title, *np_val, *np_hint, *np_err;
static char      np_buf[8];
static float     np_min, np_max, np_step;
static int       np_dec;
static bool      np_zero_ok, np_fresh;
static num_cb_t  np_cb = NULL;

static void np_show(void) { lv_label_set_text(np_val, np_buf[0] ? np_buf : "0"); lv_label_set_text(np_err, ""); }

static void np_set(float v) {
  if (v < np_min) v = np_min;
  if (v > np_max) v = np_max;
  snprintf(np_buf, sizeof(np_buf), "%.*f", np_dec, (double)v);
  np_fresh = true;
  np_show();
}

static void np_key_cb(lv_event_t *e) {
  const char *k = (const char *)lv_event_get_user_data(e);
  size_t n = strlen(np_buf);
  if (k[0] == 'X') {                                   // HUY
    set_hidden(np_ov, true);
    return;
  }
  if (k[0] == 'S') {                                   // LUU
    float v = (float)atof(np_buf);
    bool ok = (v >= np_min - 1e-4f && v <= np_max + 1e-4f) || (np_zero_ok && v == 0.0f);
    if (!ok || n == 0) { lv_label_set_text(np_err, "Ngoài giới hạn!"); return; }
    set_hidden(np_ov, true);
    if (np_cb) np_cb(v);
    return;
  }
  if (k[0] == '+' || k[0] == '-') {                    // tang / giam theo buoc
    float v = (float)atof(np_buf);
    np_set(v + (k[0] == '+' ? np_step : -np_step));
    return;
  }
  if (k[0] == 'B') { if (n) np_buf[n - 1] = 0; np_fresh = false; np_show(); return; }   // xoa 1 ky tu
  if (k[0] == 'C') { np_buf[0] = 0; np_fresh = false; np_show(); return; }               // xoa het
  if (np_fresh) { np_buf[0] = 0; n = 0; np_fresh = false; }      // go so dau tien -> thay gia tri cu
  if (k[0] == '.') {
    if (np_dec == 0 || strchr(np_buf, '.')) return;
    if (n == 0) { strcpy(np_buf, "0"); n = 1; }
  } else {
    const char *dot = strchr(np_buf, '.');
    if (dot && (int)strlen(dot + 1) >= np_dec) return;           // du so le
    if (!dot && n >= 3) return;                                  // toi da 3 chu so phan nguyen
  }
  if (n + 1 < sizeof(np_buf)) { np_buf[n] = k[0]; np_buf[n + 1] = 0; }
  np_show();
}

static void numpad_open(const char *title, const char *hint, float cur, float minv, float maxv,
                        int decimals, float step, bool zero_ok, num_cb_t cb) {
  np_min = minv; np_max = maxv; np_dec = decimals; np_step = step; np_zero_ok = zero_ok; np_cb = cb;
  lv_label_set_text(np_title, title);
  lv_label_set_text(np_hint, hint);
  snprintf(np_buf, sizeof(np_buf), "%.*f", np_dec, (double)cur);
  np_fresh = true;
  np_show();
  set_hidden(np_ov, false);
}

static void numpad_build(void) {
  np_ov = box(lv_layer_top(), 0, 0, UI_W, UI_H, C_BG, 0);
  o_clickable(np_ov, true);

  // cot trai: tieu de, gia tri, gioi han, +/-
  np_title = text_at(np_ov, 12, 10, F18, C_MUTED, "");
  lv_obj_set_width(np_title, 190);
  lv_label_set_long_mode(np_title, LV_LABEL_LONG_WRAP);
  lv_obj_t *vb = box(np_ov, 10, 62, 192, 72, C_CARD, 12);
  lv_obj_set_style_border_color(vb, lv_color_hex(C_HOT), 0);
  lv_obj_set_style_border_width(vb, 2, 0);
  np_val = text(vb, FN46, C_TEXT, "0");
  lv_obj_center(np_val);
  np_hint = text_at(np_ov, 12, 142, F14, C_MUTED, "");
  lv_obj_set_width(np_hint, 190);
  lv_label_set_long_mode(np_hint, LV_LABEL_LONG_WRAP);
  np_err = text_at(np_ov, 12, 182, F18, C_BAD, "");
  button(np_ov, 10, 246, 92, 64, C_CARD2, F24, LV_SYMBOL_MINUS, np_key_cb, (void *)"-");
  button(np_ov, 110, 246, 92, 64, C_CARD2, F24, LV_SYMBOL_PLUS, np_key_cb, (void *)"+");

  // cot phai: ban phim 4 x 4
  static const char *keys[16] = { "7", "8", "9", "B", "4", "5", "6", "C", "1", "2", "3", ".", "X", "0", "S", NULL };
  const int x0 = 214, y0 = 10, kw = 60, kh = 70, gap = 6;
  for (int i = 0; i < 15; i++) {
    int r = i / 4, c = i % 4;
    const char *k = keys[i];
    const char *cap = k;
    uint32_t bg = C_CARD2;
    int w = kw;
    const lv_font_t *f = F24;
    if (k[0] == 'B') { cap = LV_SYMBOL_BACKSPACE; bg = C_CARD; }
    if (k[0] == 'C') { cap = "C"; bg = C_CARD; }
    if (k[0] == 'X') { cap = "HỦY"; bg = C_CARD; f = F18; }
    if (k[0] == 'S') { cap = "LƯU"; bg = C_OK; w = kw * 2 + gap; }
    lv_obj_t *b = button(np_ov, x0 + c * (kw + gap), y0 + r * (kh + gap), w, kh, bg, f, cap, np_key_cb, (void *)k);
    if (k[0] == 'S') set_fg(btn_label(b), C_DARK);
  }
  set_hidden(np_ov, true);
}

// =============================================================================
//  Gui lenh
// =============================================================================
static void send_cfg(float sv, int hs, int tm, int preset) {
  char b[48];
  snprintf(b, sizeof(b), "C,%d,%d,%d,%d", (int)lroundf(sv * 10), hs, tm, preset);
  cmd(b);
}

static bool params_locked(void) {
  if (!live()) { toast("Chưa kết nối bộ điều khiển", C_BAD); return true; }
  if (st.state == LS_RUN && st.lock) { toast(ack_text(LS_ACK_BUSY), C_WARN); return true; }
  return false;
}

// =============================================================================
//  MAN HINH CHINH
// =============================================================================
static lv_obj_t *m_pill, *m_pill_lbl, *m_note, *m_wifi;
static lv_obj_t *m_arc_t, *m_mark_t, *m_t, *m_sv;
static lv_obj_t *m_arc_h, *m_mark_h, *m_h, *m_hs;
static lv_obj_t *m_el, *m_tm, *m_bar_t;
static lv_obj_t *m_pw, *m_bar_p, *m_fire;
static lv_obj_t *m_preset, *m_run, *m_run_lbl;

#define T_ARC_MIN 20
#define T_ARC_MAX 80

static void ok_sv(float v)  { send_cfg(v, st.hs, st.tmin, LS_PRESET_CUSTOM); }
#if !LS_LOCK_HUMIDITY
static void ok_hs(float v)  { send_cfg(st.sv, (int)lroundf(v), st.tmin, LS_PRESET_CUSTOM); }
#endif
static void ok_tm(float v)  { send_cfg(st.sv, st.hs, ls_fix_time(lroundf(v)), LS_PRESET_CUSTOM); }

static void temp_cb(lv_event_t *e) {
  (void)e;
  if (params_locked()) return;
  numpad_open("Nhiệt độ sấy (°C)", "Giới hạn 25 – 75 °C", st.sv, LS_SV_MIN, LS_SV_MAX, 1, 1.0f, false, ok_sv);
}
static void hum_cb(lv_event_t *e) {
  (void)e;
#if LS_LOCK_HUMIDITY
  toast("Độ ẩm đã khóa – theo loại nông sản", C_WARN);
#else
  if (params_locked()) return;
  numpad_open("Độ ẩm kết thúc (%)", "Giới hạn 5 – 90 %\n0 = chỉ dừng theo thời gian", st.hs, LS_HS_MIN, LS_HS_MAX, 0, 1.0f, true, ok_hs);
#endif
}
static void time_cb(lv_event_t *e) {
  (void)e;
  if (params_locked()) return;
  numpad_open("Thời gian sấy (phút)", "Giới hạn 10 – 720 phút\n(bội số của 10)", st.tmin, LS_TM_MIN, LS_TM_MAX, 0, 10.0f, false, ok_tm);
}
static void preset_cb(lv_event_t *e) { (void)e; show(SCR_PRESET); }

static void run_cb(lv_event_t *e) {
  (void)e;
  if (!live()) { toast("Chưa kết nối bộ điều khiển", C_BAD); return; }
  if (st.state == LS_RUN)        cmd("R,0");
  else if (st.state == LS_FAULT) cmd("R,2");
  else                           cmd("R,1");
}

static lv_obj_t *gauge(lv_obj_t *parent, uint32_t color, int minv, int maxv) {
  lv_obj_t *a = lv_arc_create(parent);
  lv_obj_set_size(a, 118, 118);
  lv_obj_set_pos(a, 16, 30);
  lv_arc_set_rotation(a, 135);
  lv_arc_set_bg_angles(a, 0, 270);
  lv_arc_set_range(a, minv, maxv);
  lv_arc_set_value(a, minv);
  lv_obj_remove_style(a, NULL, LV_PART_KNOB);
  o_clickable(a, false);
  lv_obj_set_style_arc_width(a, 10, LV_PART_MAIN);
  lv_obj_set_style_arc_width(a, 10, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(a, lv_color_hex(C_LINE), LV_PART_MAIN);
  lv_obj_set_style_arc_color(a, lv_color_hex(color), LV_PART_INDICATOR);
  return a;
}

// vach trang nho danh dau gia tri DAT tren vong cung
static lv_obj_t *gauge_mark(lv_obj_t *parent) {
  lv_obj_t *a = lv_arc_create(parent);
  lv_obj_set_size(a, 118, 118);
  lv_obj_set_pos(a, 16, 30);
  lv_arc_set_rotation(a, 135);
  lv_arc_set_bg_angles(a, 0, 270);
  lv_obj_remove_style(a, NULL, LV_PART_KNOB);
  o_clickable(a, false);
  lv_obj_set_style_arc_opa(a, LV_OPA_TRANSP, LV_PART_MAIN);
  lv_obj_set_style_arc_width(a, 10, LV_PART_INDICATOR);
  lv_obj_set_style_arc_rounded(a, false, LV_PART_INDICATOR);
  lv_obj_set_style_arc_color(a, lv_color_hex(C_TEXT), LV_PART_INDICATOR);
  return a;
}
static void mark_set(lv_obj_t *a, float v, float minv, float maxv) {
  float f = (v - minv) / (maxv - minv);
  if (f < 0) f = 0;
  if (f > 1) f = 1;
  int c = (int)lroundf(f * 270.0f);
  int s = c - 2, e = c + 2;
  if (s < 0) { s = 0; e = 4; }
  if (e > 270) { e = 270; s = 266; }
  if ((int)lroundf((float)lv_arc_get_angle_start(a)) == s && (int)lroundf((float)lv_arc_get_angle_end(a)) == e) return;
  lv_arc_set_angles(a, s, e);
}

static void main_build(void) {
  lv_obj_t *s = scr[SCR_MAIN] = new_screen();

  // ---- thanh tren ----
  m_pill = box(s, 6, 6, 150, 30, C_CARD2, 15);
  m_pill_lbl = text(m_pill, F14, C_TEXT, "ĐANG KẾT NỐI…");
  lv_obj_center(m_pill_lbl);
  m_note = text_at(s, 164, 11, F14, C_MUTED, "LÒ SẤY NÔNG SẢN");
  lv_obj_set_size(m_note, 214, lv_font_get_line_height(F14) + 1);     // du cao de khong cat dau nang
  lv_label_set_long_mode(m_note, LV_LABEL_LONG_DOT);
  m_wifi = text_at(s, 384, 9, F18, C_MUTED, LV_SYMBOL_WIFI);
  button(s, 416, 2, 60, 36, C_CARD2, F18, LV_SYMBOL_BARS, go_cb, (void *)(intptr_t)SCR_MENU);

  // ---- NHIET DO ----
  lv_obj_t *c = card(s, 6, 44, 150, 180, temp_cb);
  text_at(c, 12, 8, F14, C_MUTED, "NHIỆT ĐỘ");
  text_at(c, 126, 7, F18, C_HOT, ICO_THERMO);
  m_arc_t = gauge(c, C_HOT, T_ARC_MIN, T_ARC_MAX);
  m_mark_t = gauge_mark(c);
  m_t = text(c, FN30, C_TEXT, "--");
  lv_obj_align(m_t, LV_ALIGN_TOP_MID, 0, 66);
  lv_obj_t *u = text(c, F14, C_MUTED, "°C");
  lv_obj_align(u, LV_ALIGN_TOP_MID, 0, 102);
  m_sv = text(c, F18, C_HOT, "Đặt --");
  lv_obj_align(m_sv, LV_ALIGN_BOTTOM_MID, 0, -8);

  // ---- DO AM ----
  c = card(s, 162, 44, 150, 180, hum_cb);
  text_at(c, 12, 8, F14, C_MUTED, LS_LOCK_HUMIDITY ? "ĐỘ ẨM  " ICO_LOCK : "ĐỘ ẨM");
  text_at(c, 126, 7, F18, C_WET, ICO_TINT);
  m_arc_h = gauge(c, C_WET, 0, 100);
  m_mark_h = gauge_mark(c);
  m_h = text(c, FN30, C_TEXT, "--");
  lv_obj_align(m_h, LV_ALIGN_TOP_MID, 0, 66);
  u = text(c, F14, C_MUTED, "%RH");
  lv_obj_align(u, LV_ALIGN_TOP_MID, 0, 102);
  m_hs = text(c, F18, C_WET, "Dừng --");
  lv_obj_align(m_hs, LV_ALIGN_BOTTOM_MID, 0, -8);

  // ---- THOI GIAN ----
  c = card(s, 318, 44, 156, 87, time_cb);
  text_at(c, 12, 8, F14, C_MUTED, "THỜI GIAN");
  text_at(c, 132, 7, F18, C_OK, ICO_CLOCK);
  m_el = text_at(c, 12, 30, F24, C_TEXT, "0:00:00");
  m_tm = text(c, F14, C_MUTED, "/ --");
  lv_obj_align(m_tm, LV_ALIGN_TOP_RIGHT, -12, 39);
  m_bar_t = lv_bar_create(c);
  lv_obj_set_pos(m_bar_t, 12, 68);
  lv_obj_set_size(m_bar_t, 132, 8);
  lv_bar_set_range(m_bar_t, 0, 1000);
  lv_obj_set_style_bg_color(m_bar_t, lv_color_hex(C_LINE), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(m_bar_t, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(m_bar_t, lv_color_hex(C_OK), LV_PART_INDICATOR);

  // ---- CONG SUAT ----
  c = card(s, 318, 137, 156, 87, NULL);
  text_at(c, 12, 8, F14, C_MUTED, "CÔNG SUẤT");
  m_fire = text_at(c, 132, 7, F18, C_LINE, ICO_FIRE);
  m_pw = text_at(c, 12, 30, F24, C_TEXT, "0 %");
  m_bar_p = lv_bar_create(c);
  lv_obj_set_pos(m_bar_p, 12, 68);
  lv_obj_set_size(m_bar_p, 132, 8);
  lv_bar_set_range(m_bar_p, 0, 100);
  lv_obj_set_style_bg_color(m_bar_p, lv_color_hex(C_LINE), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(m_bar_p, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(m_bar_p, lv_color_hex(C_HOT), LV_PART_INDICATOR);

  // ---- hang duoi: loai nong san + nut chay ----
  c = card(s, 6, 230, 228, 84, preset_cb);
  text_at(c, 14, 12, F14, C_MUTED, "LOẠI NÔNG SẢN");
  m_preset = text_at(c, 14, 38, F18, C_TEXT, "--");
  lv_obj_set_size(m_preset, 190, 27);
  lv_label_set_long_mode(m_preset, LV_LABEL_LONG_DOT);
  lv_obj_t *ch = text(c, F18, C_MUTED, LV_SYMBOL_RIGHT);
  lv_obj_align(ch, LV_ALIGN_RIGHT_MID, -12, 0);

  m_run = button(s, 240, 230, 234, 84, C_CARD2, F24, "", run_cb, NULL);
  lv_obj_set_style_radius(m_run, 12, 0);
  m_run_lbl = btn_label(m_run);
}

static void fmt_hms(char *b, size_t n, uint32_t sec) {
  snprintf(b, n, "%lu:%02lu:%02lu", (unsigned long)(sec / 3600), (unsigned long)((sec / 60) % 60), (unsigned long)(sec % 60));
}

static void main_update(void) {
  char b[64];
  bool ok = live();

  // ---- trang thai ----
  uint32_t pc = C_CARD2, tc = C_TEXT;
  const char *pt = "MẤT KẾT NỐI", *note = "LÒ SẤY NÔNG SẢN";
  if (!ok) { pc = C_BAD; note = "Kiểm tra dây UART (cổng P3)"; if (!have_st) { pt = "ĐANG KẾT NỐI…"; pc = C_CARD2; } }
  else switch (st.state) {
    case LS_RUN:   pt = "ĐANG SẤY"; pc = C_OK; tc = C_DARK; break;
    case LS_DONE:  pt = "HOÀN THÀNH"; pc = C_WET; tc = C_DARK;
                   note = st.done == LS_D_HUMID ? "Đã đạt độ ẩm cài đặt" : st.done == LS_D_TIME ? "Đã hết thời gian sấy" : "Đã dừng theo yêu cầu";
                   break;
    case LS_FAULT: pc = C_BAD;
                   if (st.fault == LS_F_OVERTEMP) { pt = "QUÁ NHIỆT"; note = "Đã tắt sưởi, chờ nguội"; }
                   else { pt = "LỖI CẢM BIẾN"; note = "Kiểm tra dây DHT22 (GPIO21)"; }
                   break;
    default:       pt = st.sensorOk ? "SẴN SÀNG" : "CHỜ CẢM BIẾN";
                   if (s3_reboot) note = "Lò vừa tự khởi động lại!";
                   break;
  }
  set_text(m_pill_lbl, pt);
  set_bg(m_pill, pc);
  set_fg(m_pill_lbl, tc);
  set_text(m_note, note);
  set_fg(m_note, ok && s3_reboot ? C_WARN : C_MUTED);
  set_fg(m_wifi, !ok ? C_LINE : st.wifi == LS_W_CONNECTED ? C_OK : st.wifi == LS_W_CONNECTING ? C_WARN : C_MUTED);

  // ---- nhiet do / do am ----
  if (ok && st.sensorOk) {
    snprintf(b, sizeof(b), "%.1f", (double)st.t);  set_text(m_t, b);
    snprintf(b, sizeof(b), "%.1f", (double)st.h);  set_text(m_h, b);
    lv_arc_set_value(m_arc_t, (int)lroundf(ls_clampf(st.t, T_ARC_MIN, T_ARC_MAX)));
    lv_arc_set_value(m_arc_h, (int)lroundf(ls_clampf(st.h, 0, 100)));
  } else {
    set_text(m_t, "--"); set_text(m_h, "--");
    lv_arc_set_value(m_arc_t, T_ARC_MIN); lv_arc_set_value(m_arc_h, 0);
  }
  if (ok) {
    snprintf(b, sizeof(b), "Đặt %.1f°C", (double)st.sv); set_text(m_sv, b);
    if (st.hs) snprintf(b, sizeof(b), "Dừng ≤ %u%%", st.hs); else snprintf(b, sizeof(b), "Không dùng");
    set_text(m_hs, b);
    mark_set(m_mark_t, st.sv, T_ARC_MIN, T_ARC_MAX);
    mark_set(m_mark_h, st.hs, 0, 100);
    set_hidden(m_mark_h, st.hs == 0);
    set_hidden(m_mark_t, false);

    // ---- thoi gian ----
    fmt_hms(b, sizeof(b), st.elapsed); set_text(m_el, b);
    snprintf(b, sizeof(b), "/ %u:%02u", st.tmin / 60, st.tmin % 60); set_text(m_tm, b);
    uint32_t total = (uint32_t)st.tmin * 60;
    lv_bar_set_value(m_bar_t, total ? (int)(ls_clampf((float)st.elapsed / total, 0, 1) * 1000) : 0, LV_ANIM_OFF);

    // ---- cong suat ----
    snprintf(b, sizeof(b), "%u %%", st.pwm); set_text(m_pw, b);
    lv_bar_set_value(m_bar_p, st.pwm, LV_ANIM_OFF);
    set_fg(m_fire, st.pwm > 0 ? C_HOT : C_LINE);
    set_text(m_preset, ls_preset_name(st.preset));
  } else {
    set_hidden(m_mark_t, true); set_hidden(m_mark_h, true);
    set_text(m_pw, "0 %"); lv_bar_set_value(m_bar_p, 0, LV_ANIM_OFF); set_fg(m_fire, C_LINE);
  }

  // ---- nut chay ----
  const char *rt = LV_SYMBOL_PLAY "  BẮT ĐẦU SẤY";
  uint32_t rc = C_OK, rtc = C_DARK;
  if (!ok)                        { rt = "CHƯA KẾT NỐI"; rc = C_CARD2; rtc = C_MUTED; }
  else if (st.state == LS_RUN)    { rt = LV_SYMBOL_STOP "  DỪNG SẤY"; rc = C_BAD; rtc = C_TEXT; }
  else if (st.state == LS_FAULT)  { rt = LV_SYMBOL_REFRESH "  XÓA LỖI"; rc = C_WARN; }
  else if (!st.sensorOk)          { rt = "CHỜ CẢM BIẾN"; rc = C_CARD2; rtc = C_MUTED; }
  set_text(m_run_lbl, rt);
  set_bg(m_run, rc);
  set_fg(m_run_lbl, rtc);
}

// =============================================================================
//  MENU
// =============================================================================
static void menu_build(void) {
  lv_obj_t *s = scr[SCR_MENU] = new_screen();
  header(s, "MENU", SCR_MAIN);
  static const struct { const char *ico; const char *name; uint32_t color; int to; } it[6] = {
    { ICO_SEED,          "Loại nông sản",  C_OK,    SCR_PRESET },
    { LV_SYMBOL_WIFI,    "Wi-Fi",          C_WET,   SCR_WIFI },
    { ICO_SLIDERS,       "PID Tuning",     C_HOT,   SCR_PID },
    { ICO_QR,            "Mã QR Web",      C_TEXT,  SCR_QR },
    { LV_SYMBOL_SETTINGS, "Hệ thống",      C_MUTED, SCR_SYS },
    { LV_SYMBOL_HOME,    "Màn hình chính", C_WARN,  SCR_MAIN },
  };
  for (int i = 0; i < 6; i++) {
    lv_obj_t *c = box(s, 7 + (i % 3) * 158, 46 + (i / 3) * 136, 150, 128, C_CARD, 12);
    o_clickable(c, true);
    lv_obj_set_style_bg_color(c, lv_color_hex(C_CARD2), LV_STATE_PRESSED);
    lv_obj_add_event_cb(c, go_cb, LV_EVENT_CLICKED, (void *)(intptr_t)it[i].to);
    lv_obj_t *ic = text(c, FI40, it[i].color, it[i].ico);
    lv_obj_align(ic, LV_ALIGN_TOP_MID, 0, 24);
    lv_obj_t *l = text(c, F18, C_TEXT, it[i].name);
    lv_obj_align(l, LV_ALIGN_BOTTOM_MID, 0, -16);
  }
}

// =============================================================================
//  LOAI NONG SAN
// =============================================================================
static lv_obj_t *pr_row[8], *pr_chk[8];

static void preset_pick_cb(lv_event_t *e) {
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  if (params_locked()) return;
  send_cfg(LS_PRESETS[i].sv, LS_PRESETS[i].hs, LS_PRESETS[i].tmin, i);
  show(SCR_MAIN);
}

static void preset_build(void) {
  lv_obj_t *s = scr[SCR_PRESET] = new_screen();
  header(s, "Loại nông sản", SCR_MENU);
  lv_obj_t *list = box(s, 0, 44, UI_W, UI_H - 44, C_BG, 0);
  o_scrollable(list, true);
  lv_obj_set_scroll_dir(list, LV_DIR_VER);
  for (int i = 0; i < LS_PRESET_COUNT && i < 8; i++) {
    const LsPreset &p = LS_PRESETS[i];
    lv_obj_t *r = pr_row[i] = box(list, 6, i * 62, UI_W - 12, 56, C_CARD, 10);
    o_clickable(r, true);
    lv_obj_set_style_bg_color(r, lv_color_hex(C_CARD2), LV_STATE_PRESSED);
    lv_obj_set_style_border_color(r, lv_color_hex(C_OK), 0);
    lv_obj_add_event_cb(r, preset_pick_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
    text_at(r, 14, 6, F18, C_TEXT, p.name);
    char b[64];
    snprintf(b, sizeof(b), "Khuyến nghị %s", p.range);
    text_at(r, 14, 31, F14, C_MUTED, b);
    if (p.tmin % 60) snprintf(b, sizeof(b), "%u°C  ·  %u%%  ·  %uh%02u", p.sv, p.hs, p.tmin / 60, p.tmin % 60);
    else             snprintf(b, sizeof(b), "%u°C  ·  %u%%  ·  %u giờ", p.sv, p.hs, p.tmin / 60);
    lv_obj_t *v = text(r, F18, C_HOT, b);
    lv_obj_align(v, LV_ALIGN_RIGHT_MID, -44, 0);
    pr_chk[i] = text(r, F18, C_OK, LV_SYMBOL_OK);
    lv_obj_align(pr_chk[i], LV_ALIGN_RIGHT_MID, -14, 0);
  }
  box(list, 0, LS_PRESET_COUNT * 62, 10, 6, C_BG, 0);       // dem cuoi danh sach
}

static void preset_update(void) {
  static int shown = -2;                              // muc dang danh dau tren man hinh
  int sel = (live() && st.preset < LS_PRESET_COUNT) ? st.preset : -1;
  if (sel == shown) return;
  shown = sel;
  for (int i = 0; i < LS_PRESET_COUNT && i < 8; i++) {
    set_hidden(pr_chk[i], i != sel);
    lv_obj_set_style_border_width(pr_row[i], i == sel ? 2 : 0, 0);
  }
}

// =============================================================================
//  WI-FI
// =============================================================================
#define NET_MAX 12
static lv_obj_t *w_home, *w_ap, *w_list, *w_hint, *w_spin, *w_forget;
static char      net_ssid[NET_MAX][33];
static uint8_t   net_enc[NET_MAX];
static int       net_cnt = 0;
static bool      w_scanning = false;
static uint32_t  w_scan_t0 = 0;
static char      sel_ssid[33];
static lv_obj_t *p_title, *p_ta, *p_kb;

static const char *wifi_state_text(uint8_t s) {
  switch (s) {
    case LS_W_CONNECTED:  return "Đã kết nối";
    case LS_W_CONNECTING: return "Đang kết nối…";
    case LS_W_FAILED:     return "Không kết nối được";
    default:              return "Chưa cài đặt";
  }
}

static void wifi_update(void) {
  char b[160];
  if (!have_wf) { set_text(w_home, "Đang đọc thông tin…"); set_text(w_ap, ""); return; }
  snprintf(b, sizeof(b), "%s\n%s\nIP: %s", wf.ssid[0] ? wf.ssid : "(chưa chọn mạng)", wifi_state_text(wf.sta),
           wf.sta == LS_W_CONNECTED ? wf.ip : "–");
  set_text(w_home, b);
  snprintf(b, sizeof(b), "%s\nMật khẩu: %s\nIP: %s", wf.apSsid, wf.apPass, wf.apIp);
  set_text(w_ap, b);
  set_hidden(w_forget, wf.ssid[0] == 0);
}

static void wifi_send_connect(const char *ssid, const char *pass) {
  char a[70], p[130], b[220];
  ls_hex_enc(ssid, a, sizeof(a));
  ls_hex_enc(pass, p, sizeof(p));
  snprintf(b, sizeof(b), "WC,%s,%s", a, p);
  cmd(b);
}

static void net_pick_cb(lv_event_t *e) {
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  if (i < 0 || i >= net_cnt) return;
  snprintf(sel_ssid, sizeof(sel_ssid), "%s", net_ssid[i]);
  if (!net_enc[i]) {                       // mang mo: noi luon
    wifi_send_connect(sel_ssid, "");
    return;
  }
  char b[64];
  snprintf(b, sizeof(b), "Mật khẩu: %s", sel_ssid);
  lv_label_set_text(p_title, b);
  lv_textarea_set_text(p_ta, "");
  show(SCR_PASS);
}

static void wifi_list_clear(const char *hint) {
  lv_obj_clean(w_list);
  net_cnt = 0;
  w_hint = text(w_list, F14, C_MUTED, hint);
  lv_obj_set_width(w_hint, 230);
  lv_label_set_long_mode(w_hint, LV_LABEL_LONG_WRAP);
  lv_obj_set_pos(w_hint, 12, 12);
}

static void wifi_scan_done(void) { w_scanning = false; set_hidden(w_spin, true); }

static void wifi_scan_cb(lv_event_t *e) {
  (void)e;
  if (!live()) { toast("Chưa kết nối bộ điều khiển", C_BAD); return; }
  wifi_list_clear("Đang quét mạng Wi-Fi…");
  w_scanning = true; w_scan_t0 = now;
  set_hidden(w_spin, false);
  cmd("WS");
}

static void wifi_add_net(int idx, int count, int rssi, int enc, const char *ssid) {
  if (count == 0) { wifi_scan_done(); wifi_list_clear("Không tìm thấy mạng nào.\nHãy thử quét lại."); return; }
  if (idx == 0) { lv_obj_clean(w_list); net_cnt = 0; }
  if (net_cnt >= NET_MAX) return;
  int i = net_cnt++;
  snprintf(net_ssid[i], sizeof(net_ssid[i]), "%s", ssid);
  net_enc[i] = (uint8_t)enc;
  lv_obj_t *r = box(w_list, 6, 6 + i * 50, 244, 44, C_CARD2, 8);
  o_clickable(r, true);
  lv_obj_set_style_bg_color(r, lv_color_hex(C_LINE), LV_STATE_PRESSED);
  lv_obj_add_event_cb(r, net_pick_cb, LV_EVENT_CLICKED, (void *)(intptr_t)i);
  text_at(r, 10, 11, F18, rssi > -65 ? C_OK : rssi > -80 ? C_WARN : C_BAD, LV_SYMBOL_WIFI);
  lv_obj_t *l = text_at(r, 40, 11, F18, C_TEXT, ssid);
  lv_obj_set_size(l, 170, 27);
  lv_label_set_long_mode(l, LV_LABEL_LONG_DOT);
  if (enc) { lv_obj_t *k = text(r, F14, C_MUTED, ICO_LOCK); lv_obj_align(k, LV_ALIGN_RIGHT_MID, -10, 0); }
  if (idx >= count - 1) wifi_scan_done();
}

static void do_forget(void) { cmd("WX"); }
static void wifi_forget_cb(lv_event_t *e) { (void)e; confirm_open("Quên mạng Wi-Fi đã lưu?\nLò sấy sẽ chỉ phát Wi-Fi riêng.", do_forget); }

static void wifi_build(void) {
  lv_obj_t *s = scr[SCR_WIFI] = new_screen();
  header(s, "Wi-Fi", SCR_MENU);
  w_spin = lv_spinner_create(s);
  lv_obj_set_size(w_spin, 26, 26);
  lv_obj_set_pos(w_spin, 440, 7);
  lv_obj_set_style_arc_width(w_spin, 4, LV_PART_MAIN);
  lv_obj_set_style_arc_width(w_spin, 4, LV_PART_INDICATOR);
  set_hidden(w_spin, true);

  lv_obj_t *l = box(s, 6, 46, 202, 268, C_CARD, 12);
  text_at(l, 12, 8, F14, C_MUTED, "WI-FI NHÀ");
  w_home = text_at(l, 12, 28, F14, C_TEXT, "");
  lv_obj_set_size(w_home, 180, 72);
  lv_label_set_long_mode(w_home, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_line_space(w_home, 3, 0);
  text_at(l, 12, 104, F14, C_MUTED, "WI-FI CỦA LÒ SẤY");
  w_ap = text_at(l, 12, 124, F14, C_TEXT, "");
  lv_obj_set_size(w_ap, 180, 72);
  lv_label_set_long_mode(w_ap, LV_LABEL_LONG_DOT);
  lv_obj_set_style_text_line_space(w_ap, 3, 0);
  lv_obj_t *sb = button(l, 10, 214, 110, 44, C_WET, F18, "Quét mạng", wifi_scan_cb, NULL);
  set_fg(btn_label(sb), C_DARK);
  w_forget = button(l, 126, 214, 66, 44, C_CARD2, F18, "Quên", wifi_forget_cb, NULL);

  w_list = box(s, 214, 46, 260, 268, C_CARD, 12);
  o_scrollable(w_list, true);
  lv_obj_set_scroll_dir(w_list, LV_DIR_VER);
  wifi_list_clear("Bấm \"Quét mạng\" để tìm Wi-Fi nhà.\n\nKhông cần Wi-Fi nhà vẫn dùng được: điện thoại kết nối thẳng vào Wi-Fi của lò sấy (xem Mã QR Web).");
}

// ---- nhap mat khau ----
static void pass_kb_cb(lv_event_t *e) {
  lv_event_code_t code = lv_event_get_code(e);
  if (code == LV_EVENT_READY) {
    const char *pw = lv_textarea_get_text(p_ta);
    if (strlen(pw) < 8) { toast("Mật khẩu Wi-Fi phải từ 8 ký tự", C_WARN); return; }
    wifi_send_connect(sel_ssid, pw);
    show(SCR_WIFI);
  } else if (code == LV_EVENT_CANCEL) {
    show(SCR_WIFI);
  }
}

static void pass_build(void) {
  lv_obj_t *s = scr[SCR_PASS] = new_screen();
  header(s, "", SCR_WIFI);
  p_title = text_at(s, 76, 9, F18, C_TEXT, "Mật khẩu");
  lv_obj_set_size(p_title, 390, 27);
  lv_label_set_long_mode(p_title, LV_LABEL_LONG_DOT);
  p_ta = lv_textarea_create(s);
  lv_obj_set_pos(p_ta, 6, 46);
  lv_obj_set_size(p_ta, UI_W - 12, 46);
  lv_textarea_set_one_line(p_ta, true);
  lv_textarea_set_max_length(p_ta, 63);
  lv_textarea_set_placeholder_text(p_ta, "Nhập mật khẩu rồi bấm " LV_SYMBOL_OK);
  lv_obj_set_style_text_font(p_ta, F18, 0);
  p_kb = lv_keyboard_create(s);
  lv_obj_set_size(p_kb, UI_W, UI_H - 98);
  lv_obj_align(p_kb, LV_ALIGN_BOTTOM_MID, 0, 0);
  lv_obj_set_style_text_font(p_kb, F18, 0);
  lv_keyboard_set_textarea(p_kb, p_ta);
  lv_obj_add_event_cb(p_kb, pass_kb_cb, LV_EVENT_READY, NULL);
  lv_obj_add_event_cb(p_kb, pass_kb_cb, LV_EVENT_CANCEL, NULL);
}

// =============================================================================
//  PID TUNING
// =============================================================================
static lv_obj_t *pd_val[3], *pd_save, *pd_chart, *pd_info, *pd_bar;
static lv_chart_series_t *pd_ser_pv, *pd_ser_sv;
static uint32_t  pd_last_pt = 0;
static int       pd_sel = 0;
static const char *pd_name[3] = { "Kp", "Ki", "Kd" };
static const float pd_max[3]  = { LS_KP_MAX, LS_KI_MAX, LS_KD_MAX };
static const float pd_step[3] = { 0.1f, 0.005f, 1.0f };
static const int   pd_dec[3]  = { 2, 3, 1 };
#define PD_POINTS     120
#define PD_PERIOD_MS  5000          // 120 diem x 5 s = 10 phut

static void pid_update(void) {
  char b[48];
  for (int i = 0; i < 3; i++) {
    snprintf(b, sizeof(b), "%.*f", pd_dec[i], (double)pid_edit[i]);
    set_text(btn_label(pd_val[i]), b);
    set_fg(btn_label(pd_val[i]), fabsf(pid_edit[i] - pid_cur[i]) > 1e-5f ? C_WARN : C_TEXT);
  }
  set_bg(pd_save, pid_dirty ? C_OK : C_CARD2);
  set_fg(btn_label(pd_save), pid_dirty ? C_DARK : C_MUTED);
  if (live()) {
    if (st.sensorOk) snprintf(b, sizeof(b), "PV %.1f°C   SV %.1f°C   %u%%", (double)st.t, (double)st.sv, st.pwm);
    else             snprintf(b, sizeof(b), "PV --   SV %.1f°C   %u%%", (double)st.sv, st.pwm);
    set_text(pd_info, b);
    lv_bar_set_value(pd_bar, st.pwm, LV_ANIM_OFF);
  }
}

static void pid_touch(void) {
  pid_dirty = false;
  for (int i = 0; i < 3; i++) if (fabsf(pid_edit[i] - pid_cur[i]) > 1e-5f) pid_dirty = true;
  pid_update();
}

static void pid_num_ok(float v) { pid_edit[pd_sel] = v; pid_touch(); }

static void pid_val_cb(lv_event_t *e) {
  int i = pd_sel = (int)(intptr_t)lv_event_get_user_data(e);
  char t[24], h[40];
  snprintf(t, sizeof(t), "Hệ số %s", pd_name[i]);
  snprintf(h, sizeof(h), "Giới hạn 0 – %g", (double)pd_max[i]);
  numpad_open(t, h, pid_edit[i], 0, pd_max[i], pd_dec[i] < 3 ? 2 : 3, pd_step[i], true, pid_num_ok);
}

static void pid_step_cb(lv_event_t *e) {
  int code = (int)(intptr_t)lv_event_get_user_data(e);     // i*2 + (0: giam, 1: tang)
  int i = code / 2;
  float v = pid_edit[i] + ((code & 1) ? pd_step[i] : -pd_step[i]);
  float q = 1.0f / pd_step[i];
  v = roundf(v * q) / q;                                   // bam theo luoi buoc
  pid_edit[i] = ls_clampf(v, 0, pd_max[i]);
  pid_touch();
}

static void pid_save_cb(lv_event_t *e) {
  (void)e;
  if (!live()) { toast("Chưa kết nối bộ điều khiển", C_BAD); return; }
  char b[64];
  snprintf(b, sizeof(b), "K,%.3f,%.4f,%.2f", (double)pid_edit[0], (double)pid_edit[1], (double)pid_edit[2]);
  cmd(b);
}

static void pid_default_cb(lv_event_t *e) {
  (void)e;
  pid_edit[0] = LS_DEF_KP; pid_edit[1] = LS_DEF_KI; pid_edit[2] = LS_DEF_KD;
  pid_touch();
}

// truc Y tu co gian: bao tron ca duong PV dang hien va SV, chua le 2 do C
static void pid_chart_range(void) {
  if (!live()) return;
  int lo = (int)lroundf((st.sv - 5.0f) * 10), hi = (int)lroundf((st.sv + 3.0f) * 10);
  const int32_t *y = lv_chart_get_series_y_array(pd_chart, pd_ser_pv);
  for (int i = 0; y && i < PD_POINTS; i++) {
    if (y[i] == LV_CHART_POINT_NONE) continue;
    if (y[i] - 20 < lo) lo = y[i] - 20;
    if (y[i] + 20 > hi) hi = y[i] + 20;
  }
  lv_chart_set_range(pd_chart, LV_CHART_AXIS_PRIMARY_Y, lo, hi);
}

static void pid_chart_add(void) {
  if (!live() || !st.sensorOk) return;
  if (pd_last_pt != 0 && now - pd_last_pt < PD_PERIOD_MS) return;
  pd_last_pt = now ? now : 1;
  lv_chart_set_next_value(pd_chart, pd_ser_pv, (int)lroundf(st.t * 10));
  lv_chart_set_next_value(pd_chart, pd_ser_sv, (int)lroundf(st.sv * 10));
  pid_chart_range();
}

static void pid_build(void) {
  lv_obj_t *s = scr[SCR_PID] = new_screen();
  header(s, "PID Tuning", SCR_MENU);

  lv_obj_t *l = box(s, 6, 46, 232, 268, C_CARD, 12);
  for (int i = 0; i < 3; i++) {
    int y = 10 + i * 62;
    text_at(l, 12, y + 14, F24, i == 0 ? C_HOT : i == 1 ? C_WET : C_OK, pd_name[i]);
    button(l, 52, y, 48, 52, C_CARD2, F24, LV_SYMBOL_MINUS, pid_step_cb, (void *)(intptr_t)(i * 2));
    pd_val[i] = button(l, 104, y, 72, 52, C_BG, F18, "0", pid_val_cb, (void *)(intptr_t)i);
    lv_obj_set_style_border_color(pd_val[i], lv_color_hex(C_LINE), 0);
    lv_obj_set_style_border_width(pd_val[i], 1, 0);
    button(l, 180, y, 48, 52, C_CARD2, F24, LV_SYMBOL_PLUS, pid_step_cb, (void *)(intptr_t)(i * 2 + 1));
  }
  pd_save = button(l, 8, 204, 122, 54, C_CARD2, F18, "LƯU PID", pid_save_cb, NULL);
  button(l, 136, 204, 88, 54, C_CARD2, F14, "Mặc định", pid_default_cb, NULL);

  lv_obj_t *r = box(s, 244, 46, 230, 268, C_CARD, 12);
  text_at(r, 12, 8, F14, C_MUTED, "NHIỆT ĐỘ – 10 PHÚT QUA");
  pd_chart = lv_chart_create(r);
  lv_obj_set_pos(pd_chart, 8, 30);
  lv_obj_set_size(pd_chart, 214, 172);
  lv_chart_set_type(pd_chart, LV_CHART_TYPE_LINE);
  lv_chart_set_point_count(pd_chart, PD_POINTS);
  lv_chart_set_div_line_count(pd_chart, 4, 0);
  lv_obj_set_style_bg_color(pd_chart, lv_color_hex(C_BG), 0);
  lv_obj_set_style_border_width(pd_chart, 0, 0);
  lv_obj_set_style_radius(pd_chart, 8, 0);
  lv_obj_set_style_pad_all(pd_chart, 6, 0);
  lv_obj_set_style_line_color(pd_chart, lv_color_hex(C_LINE), LV_PART_MAIN);
  lv_obj_set_style_size(pd_chart, 0, 0, LV_PART_INDICATOR);          // khong ve cham tron tai moi diem
  lv_obj_set_style_line_width(pd_chart, 2, LV_PART_ITEMS);
  o_clickable(pd_chart, false);
  pd_ser_sv = lv_chart_add_series(pd_chart, lv_color_hex(C_MUTED), LV_CHART_AXIS_PRIMARY_Y);
  pd_ser_pv = lv_chart_add_series(pd_chart, lv_color_hex(C_HOT), LV_CHART_AXIS_PRIMARY_Y);
  lv_chart_set_range(pd_chart, LV_CHART_AXIS_PRIMARY_Y, 400, 700);
  pd_info = text_at(r, 12, 210, F14, C_TEXT, "PV --   SV --");
  pd_bar = lv_bar_create(r);
  lv_obj_set_pos(pd_bar, 12, 240);
  lv_obj_set_size(pd_bar, 206, 12);
  lv_bar_set_range(pd_bar, 0, 100);
  lv_obj_set_style_bg_color(pd_bar, lv_color_hex(C_LINE), LV_PART_MAIN);
  lv_obj_set_style_bg_opa(pd_bar, LV_OPA_COVER, LV_PART_MAIN);
  lv_obj_set_style_bg_color(pd_bar, lv_color_hex(C_HOT), LV_PART_INDICATOR);
}

// =============================================================================
//  MA QR
// =============================================================================
static lv_obj_t *q_blk1, *q_qr1, *q_txt1, *q_blk2, *q_qr2, *q_txt2, *q_mode, *q_t1, *q_t2;
static bool      q_lan = false;        // true: dung Wi-Fi nha; false: dung Wi-Fi cua lo say
static bool      q_user = false;       // nguoi dung da tu chon che do

// ky tu dac biet trong chuoi "WIFI:" phai them dau '\'
static void qr_escape(const char *in, char *out, size_t cap) {
  size_t o = 0;
  for (; *in && o + 2 < cap; in++) {
    if (strchr("\\;,:\"", *in)) out[o++] = '\\';
    out[o++] = *in;
  }
  out[o] = 0;
}

// tinh ma QR ton thoi gian -> chi lam lai khi noi dung thay doi
static void qr_set(lv_obj_t *q, char *last, size_t cap, const char *s) {
  if (strcmp(last, s) == 0) return;
  snprintf(last, cap, "%s", s);
  lv_qrcode_update(q, s, (uint32_t)strlen(s));
}

static void qr_update(void) {
  static char last1[280] = "", last2[40] = "";
  static int  layout = -1;                            // 0: Wi-Fi cua lo, 1: Wi-Fi nha
  char a[70], p[130], b[280];
  if (!have_wf) { set_text(q_txt2, "Đang đọc thông tin…"); return; }
  bool can_lan = wf.sta == LS_W_CONNECTED;
  if (!q_user) q_lan = can_lan;
  if (!can_lan) q_lan = false;
  set_hidden(q_mode, !can_lan);
  set_text(btn_label(q_mode), q_lan ? "Dùng Wi-Fi của lò sấy" : "Dùng Wi-Fi nhà");

  if (q_lan) {
    set_hidden(q_qr1, true);
    set_text(q_t1, "1. Dùng chung Wi-Fi nhà");
    snprintf(b, sizeof(b), "Điện thoại vào mạng\n\"%s\"\n(cùng mạng với lò sấy)", wf.ssid);
    set_text(q_txt1, b);
    if (layout != 1) { layout = 1; lv_obj_align(q_txt1, LV_ALIGN_TOP_MID, 0, 80); }
    snprintf(b, sizeof(b), "http://%s/", wf.ip);
  } else {
    set_hidden(q_qr1, false);
    set_text(q_t1, "1. Quét để vào Wi-Fi của lò");
    qr_escape(wf.apSsid, a, sizeof(a));
    qr_escape(wf.apPass, p, sizeof(p));
    snprintf(b, sizeof(b), "WIFI:T:WPA;S:%s;P:%s;;", a, p);
    qr_set(q_qr1, last1, sizeof(last1), b);
    snprintf(b, sizeof(b), "%s\nMật khẩu: %s", wf.apSsid, wf.apPass);
    set_text(q_txt1, b);
    if (layout != 0) { layout = 0; lv_obj_align(q_txt1, LV_ALIGN_TOP_MID, 0, 186); }
    snprintf(b, sizeof(b), "http://%s/", wf.apIp);
  }
  qr_set(q_qr2, last2, sizeof(last2), b);
  set_text(q_txt2, b);
}

static void qr_mode_cb(lv_event_t *e) { (void)e; q_user = true; q_lan = !q_lan; qr_update(); }

static lv_obj_t *qr_make(lv_obj_t *parent) {
  lv_obj_t *q = lv_qrcode_create(parent);
  lv_qrcode_set_size(q, 136);
  lv_qrcode_set_dark_color(q, lv_color_black());
  lv_qrcode_set_light_color(q, lv_color_white());
  lv_obj_set_style_border_color(q, lv_color_white(), 0);
  lv_obj_set_style_border_width(q, 6, 0);
  lv_obj_align(q, LV_ALIGN_TOP_MID, 0, 32);
  return q;
}

static void qr_build(void) {
  lv_obj_t *s = scr[SCR_QR] = new_screen();
  header(s, "Mã QR Web", SCR_MENU);
  q_mode = button(s, 250, 2, 226, 36, C_CARD2, F14, "", qr_mode_cb, NULL);

  q_blk1 = box(s, 6, 46, 231, 268, C_CARD, 12);
  q_t1 = text(q_blk1, F14, C_MUTED, "");
  lv_obj_align(q_t1, LV_ALIGN_TOP_MID, 0, 8);
  q_qr1 = qr_make(q_blk1);
  q_txt1 = text(q_blk1, F18, C_TEXT, "");
  lv_obj_set_width(q_txt1, 215);
  lv_label_set_long_mode(q_txt1, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_align(q_txt1, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(q_txt1, LV_ALIGN_TOP_MID, 0, 186);

  q_blk2 = box(s, 243, 46, 231, 268, C_CARD, 12);
  q_t2 = text(q_blk2, F14, C_MUTED, "2. Quét để mở trang web");
  lv_obj_align(q_t2, LV_ALIGN_TOP_MID, 0, 8);
  q_qr2 = qr_make(q_blk2);
  q_txt2 = text(q_blk2, F18, C_WET, "");
  lv_obj_set_width(q_txt2, 215);
  lv_label_set_long_mode(q_txt2, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_align(q_txt2, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(q_txt2, LV_ALIGN_TOP_MID, 0, 198);
}

// =============================================================================
//  HE THONG
// =============================================================================
static lv_obj_t *sy_info;

static void sys_update(void) {
  char b[400];
  const char *stt = !live() ? "–" : st.state == LS_RUN ? "Đang sấy" : st.state == LS_DONE ? "Hoàn thành" :
                    st.state == LS_FAULT ? (st.fault == LS_F_OVERTEMP ? "LỖI: quá nhiệt" : "LỖI: cảm biến") : "Sẵn sàng";
  snprintf(b, sizeof(b),
           "Màn hình HMI v" UI_FW_VERSION "  ·  LVGL %d.%d.%d  ·  giao thức v%d\n"
           "UART tới ESP32-S3: %s  (khung lỗi: %lu)\n"
           "Cảm biến DHT22: %s\n"
           "Trạng thái lò: %s\n"
           "Khóa thông số khi đang sấy: %s\n"
           "Dây UART cắm ở cổng P3:  GPIO22 (TX) nối S3 GPIO15 (RX)\n"
           "GPIO35 (RX) nối S3 GPIO16 (TX)  ·  nối chung GND",
           lv_version_major(), lv_version_minor(), lv_version_patch(), LS_PROTO_VERSION,
           link_ok ? "đã kết nối" : "MẤT KẾT NỐI", (unsigned long)bad_frames,
           !live() ? "–" : st.sensorOk ? "hoạt động" : "KHÔNG ĐỌC ĐƯỢC",
           stt, !live() ? "–" : st.lock ? "bật" : "tắt");
  set_text(sy_info, b);
}

static void do_factory(void) { cmd("FR"); }
static void sys_factory_cb(lv_event_t *e) {
  (void)e;
  confirm_open("Khôi phục toàn bộ thông số về mặc định và xóa Wi-Fi đã lưu?", do_factory);
}
static void sys_clear_cb(lv_event_t *e) { (void)e; cmd("R,2"); }
static void sys_cal_cb(lv_event_t *e) { (void)e; hmi_touch_calibrate(); lv_obj_invalidate(lv_screen_active()); }

static void sys_build(void) {
  lv_obj_t *s = scr[SCR_SYS] = new_screen();
  header(s, "Hệ thống", SCR_MENU);
  lv_obj_t *p = box(s, 6, 46, UI_W - 12, 206, C_CARD, 12);
  sy_info = text_at(p, 14, 10, F14, C_TEXT, "");
  lv_obj_set_width(sy_info, UI_W - 40);
  lv_label_set_long_mode(sy_info, LV_LABEL_LONG_WRAP);
  lv_obj_set_style_text_line_space(sy_info, 5, 0);
  button(s, 6, 260, 132, 54, C_CARD2, F18, "Xóa lỗi", sys_clear_cb, NULL);
  lv_obj_t *c = button(s, 144, 260, 160, 54, C_CARD2, F18, "Chỉnh cảm ứng", sys_cal_cb, NULL);
  if (!hmi_touch_is_resistive()) set_hidden(c, true);
  button(s, 310, 260, 164, 54, C_BAD, F18, "Về mặc định", sys_factory_cb, NULL);
}

// =============================================================================
//  Dieu huong + cap nhat
// =============================================================================
static void refresh_current(void) {
  switch (cur_scr) {
    case SCR_MAIN:   main_update(); break;
    case SCR_PRESET: preset_update(); break;
    case SCR_WIFI:   wifi_update(); break;
    case SCR_PID:    pid_update(); break;
    case SCR_QR:     qr_update(); break;
    case SCR_SYS:    sys_update(); break;
    default: break;
  }
}

static void show(int idx) {
  if (idx < 0 || idx >= SCR_COUNT) return;
  if (idx == SCR_PID && cur_scr != SCR_PID && !pid_dirty) memcpy(pid_edit, pid_cur, sizeof(pid_edit));
  if ((idx == SCR_WIFI || idx == SCR_QR) && live()) hmi_send("G");     // lay thong tin Wi-Fi moi nhat
  if (idx == SCR_QR) q_user = false;
  cur_scr = idx;
  refresh_current();
  lv_screen_load(scr[idx]);
}

void ui_init(void) {
  memset(&st, 0, sizeof(st));
  memset(&wf, 0, sizeof(wf));
  lv_display_t *d = lv_display_get_default();
  lv_theme_t *th = lv_theme_default_init(d, lv_color_hex(C_WET), lv_color_hex(C_HOT), true, F18);
  lv_display_set_theme(d, th);

  main_build();
  menu_build();
  preset_build();
  wifi_build();
  pass_build();
  pid_build();
  qr_build();
  sys_build();
  numpad_build();
  confirm_build();
  toast_build();

  cur_scr = SCR_MAIN;
  main_update();
  lv_screen_load(scr[SCR_MAIN]);
}

UiLed ui_led(void) {
  if (!have_st && now < 5000) return UI_LED_OFF;            // vua bat may, dang cho ESP32-S3
  if (!live()) return UI_LED_RED;                           // mat ket noi voi bo dieu khien
  if (st.state == LS_FAULT) return UI_LED_RED;              // loi cam bien / qua nhiet
  if (st.state == LS_RUN) return UI_LED_YELLOW;
  return st.sensorOk ? UI_LED_GREEN : UI_LED_RED;           // CHO / HOAN THANH; mat cam bien thi chua san sang
}

uint32_t ui_bad_frames_set(uint32_t n) { bad_frames = n; return n; }

void ui_on_frame(char *body) {
  char *f[LS_MAX_FIELDS];
  int n = ls_split(body, f, LS_MAX_FIELDS);
  const char *c = f[0];

  if (!strcmp(c, "S")) {
    LsStatus s;
    if (!ls_parse_status(f, n, s)) return;
    // DANG SAY -> CHO ma khong qua HOAN THANH / LOI: chi xay ra khi ESP32-S3 bi khoi dong lai
    if (s.state != LS_IDLE) s3_reboot = false;
    else if (have_st && st.state == LS_RUN) s3_reboot = true;
    st = s; have_st = true; last_rx = now;
    bool was = link_ok;
    link_ok = true;
    if (!was || s.seq != last_seq) { last_seq = s.seq; hmi_send("G"); }
    pid_chart_add();
    refresh_current();
  } else if (!strcmp(c, "P") && n >= 4) {
    pid_cur[0] = strtof(f[1], NULL); pid_cur[1] = strtof(f[2], NULL); pid_cur[2] = strtof(f[3], NULL);
    if (!pid_dirty) memcpy(pid_edit, pid_cur, sizeof(pid_edit));
    if (cur_scr == SCR_PID) pid_touch();
  } else if (!strcmp(c, "W")) {
    if (ls_parse_wifi(f, n, wf)) { have_wf = true; if (cur_scr == SCR_WIFI || cur_scr == SCR_QR) refresh_current(); }
  } else if (!strcmp(c, "N") && n >= 6) {
    char ssid[33];
    ls_hex_dec(f[5], ssid, sizeof(ssid));
    if (w_scanning) wifi_add_net(atoi(f[1]), atoi(f[2]), atoi(f[3]), atoi(f[4]), ssid);
  } else if (!strcmp(c, "A") && n >= 3) {
    int code = atoi(f[2]);
    const char *what = f[1];
    ack_t0 = 0;
    if (code != LS_ACK_OK) {
      if (!strcmp(what, "WS")) { wifi_scan_done(); wifi_list_clear("Không quét được. Hãy thử lại."); }
      toast(ack_text(code), code == LS_ACK_BUSY ? C_WARN : C_BAD);
    } else if (!strcmp(what, "C"))  toast("Đã lưu thông số sấy", C_OK);
    else if (!strcmp(what, "K"))  { memcpy(pid_cur, pid_edit, sizeof(pid_cur)); pid_dirty = false; if (cur_scr == SCR_PID) pid_update(); toast("Đã lưu PID", C_OK); }
    else if (!strcmp(what, "WC")) toast("Đang kết nối Wi-Fi…", C_OK);
    else if (!strcmp(what, "WX")) toast("Đã quên mạng Wi-Fi", C_OK);
    else if (!strcmp(what, "FR")) { pid_dirty = false; toast("Đã khôi phục mặc định", C_OK); }
  }
}

void ui_tick(uint32_t now_ms) {
  now = now_ms;
  if (link_ok && now - last_rx > UI_LINK_TIMEOUT_MS) {
    link_ok = false;
    refresh_current();
  }
  if (ack_t0 && now - ack_t0 > 2500) {
    ack_t0 = 0;
    if (link_ok) toast("S3 không phản hồi – xem dây GPIO22", C_BAD);
  }
  if (w_scanning && now - w_scan_t0 > 15000) {
    wifi_scan_done();
    wifi_list_clear("Không nhận được kết quả quét.\nHãy thử lại.");
  }
}

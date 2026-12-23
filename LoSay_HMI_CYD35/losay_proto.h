// =============================================================================
//  losay_proto.h  -  Giao thuc UART dung chung giua ESP32-S3 (dieu khien)
//                    va ESP32 CYD 3.5" (man hinh HMI)
//
//  FILE NAY PHAI GIONG HET NHAU o ca hai thu muc sketch:
//      LoSay_Controller_S3/losay_proto.h
//      LoSay_HMI_CYD35/losay_proto.h
//
//  Khung truyen (ASCII, 115200 8N1):
//      $<noi dung>*<HH>\n
//      HH = XOR tat ca byte cua <noi dung>, viet dang HEX 2 ky tu
//      <noi dung> = MA,truong1,truong2,...
//
//  S3 -> CYD
//      S,state,fault,done,sensorOk,t10,h10,sv10,hs,tmin,elapsed,pwm,preset,wifi,seq,lock
//      P,kp,ki,kd                                  thong so PID hien tai
//      W,sta,ssidHex,ip,rssi,apSsidHex,apPassHex,apIp
//      N,idx,count,rssi,enc,ssidHex               1 mang Wi-Fi quet duoc
//      A,<ma lenh>,<ma ket qua>                    phan hoi lenh
//
//  CYD -> S3
//      G                                           xin lai P + W
//      C,sv10,hs,tmin,preset                       dat thong so say
//      K,kp,ki,kd                                  dat PID
//      R,1 | R,0 | R,2                             chay | dung | xoa loi / xac nhan
//      WS                                          quet Wi-Fi
//      WC,ssidHex,passHex                          ket noi Wi-Fi
//      WX                                          quen mang da luu (chi phat AP)
//      FR                                          khoi phuc mac dinh
// =============================================================================
#ifndef LOSAY_PROTO_H
#define LOSAY_PROTO_H
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>

#define LS_PROTO_VERSION   1
#define LS_BAUD            115200
#define LS_MAX_FRAME       384      // du cho SSID 32 + mat khau 63 ky tu (ma hoa hex)
#define LS_MAX_FIELDS      20

// ---------------- Gioi han thong so ----------------
#define LS_SV_MIN      25.0f    // nhiet do dat nho nhat (do C)
#define LS_SV_MAX      75.0f    // nhiet do dat lon nhat (DHT22 do toi da 80 do C)
#define LS_HS_MIN      5        // do am ket thuc nho nhat (%RH); 0 = khong dung do am
#define LS_HS_MAX      90
#define LS_TM_MIN      10       // thoi gian say (phut)
#define LS_TM_MAX      720
#define LS_TM_STEP     10
#define LS_KP_MAX      8.0f
#define LS_KI_MAX      0.2f
#define LS_KD_MAX      60.0f

// 1 = KHOA chinh do am ket thuc: gia tri luon theo loai nong san, nguoi dung khong sua duoc
//     (man hinh, web va ESP32-S3 deu khoa). 0 = cho chinh nhu truoc. Sua o CA HAI thu muc.
#define LS_LOCK_HUMIDITY 1

// PID mac dinh (don vi: % cong suat tren do C)
#define LS_DEF_KP      6.0f
#define LS_DEF_KI      0.03f
#define LS_DEF_KD      20.0f

// ---------------- Trang thai ----------------
enum LsState : uint8_t { LS_IDLE = 0, LS_RUN = 1, LS_DONE = 2, LS_FAULT = 3 };
enum LsFault : uint8_t { LS_F_NONE = 0, LS_F_SENSOR = 1, LS_F_OVERTEMP = 2 };
enum LsDone  : uint8_t { LS_D_NONE = 0, LS_D_TIME = 1, LS_D_HUMID = 2, LS_D_USER = 3 };
enum LsWifi  : uint8_t { LS_W_AP_ONLY = 0, LS_W_CONNECTING = 1, LS_W_CONNECTED = 2, LS_W_FAILED = 3 };
enum LsAck   : uint8_t {
  LS_ACK_OK = 0,
  LS_ACK_BUSY = 1,     // dang say - khong cho doi thong so
  LS_ACK_RANGE = 2,    // gia tri ngoai gioi han
  LS_ACK_FORMAT = 3,   // sai dinh dang
  LS_ACK_SENSOR = 4,   // cam bien chua san sang - khong cho chay
  LS_ACK_FAULT = 5     // dang co loi - phai xoa loi truoc
};

// ---------------- Che do say (theo bao cao du an) ----------------
// sv: nhiet do giua khoang khuyen nghi. hs: do am khong khi trong buong de ket thuc.
// tmin: thoi gian toi da (phut). hs va tmin la gia tri KHOI DAU - hay chinh theo thuc te.
#define LS_PRESET_CUSTOM 255
struct LsPreset {
  const char *name;     // ten hien thi
  const char *range;    // khoang nhiet do khuyen nghi
  uint8_t  sv;
  uint8_t  hs;
  uint16_t tmin;
};
static const LsPreset LS_PRESETS[] = {
  { "Trái cây dẻo",          "55–65°C", 60, 18, 480 },   // chuoi, mit, xoai, hong
  { "Rau lá, thảo mộc, trà", "35–45°C", 40, 10, 240 },   // la lot, che, sa
  { "Củ quả thái lát",       "50–60°C", 55, 10, 360 },   // gung, nghe, khoai
  { "Hạt, đậu, gạo",         "40–50°C", 45, 10, 300 },
  { "Cá, thịt",              "60–70°C", 65, 15, 480 },
  { "Lúa ăn / xay xát",      "45–50°C", 48, 12, 300 },
  { "Lúa giống",             "35–40°C", 38, 10, 360 },
};
#define LS_PRESET_COUNT ((uint8_t)(sizeof(LS_PRESETS) / sizeof(LS_PRESETS[0])))

static inline const char *ls_preset_name(uint8_t idx) {
  return (idx < LS_PRESET_COUNT) ? LS_PRESETS[idx].name : "Tùy chỉnh";
}

// ---------------- Cau truc du lieu ----------------
struct LsStatus {
  uint8_t  state;      // LsState
  uint8_t  fault;      // LsFault
  uint8_t  done;       // LsDone
  bool     sensorOk;
  float    t;          // nhiet do do duoc (do C)
  float    h;          // do am do duoc (%RH)
  float    sv;         // nhiet do dat
  uint8_t  hs;         // do am ket thuc (0 = tat)
  uint16_t tmin;       // thoi gian say dat (phut)
  uint32_t elapsed;    // da say (giay)
  uint8_t  pwm;        // cong suat suoi (%)
  uint8_t  preset;     // chi so che do, 255 = tuy chinh
  uint8_t  wifi;       // LsWifi
  uint8_t  seq;        // tang len khi PID / Wi-Fi thay doi -> HMI gui "G"
  uint8_t  lock;       // 1 = dang say thi khong cho doi thong so say
};

struct LsWifiInfo {
  uint8_t sta;         // LsWifi
  char    ssid[33];
  char    ip[16];
  int     rssi;
  char    apSsid[33];
  char    apPass[64];
  char    apIp[16];
};

// ---------------- Ham tien ich ----------------
static inline float ls_clampf(float v, float lo, float hi) { return v < lo ? lo : (v > hi ? hi : v); }

static inline uint8_t ls_xor(const char *s, size_t n) {
  uint8_t x = 0;
  for (size_t i = 0; i < n; i++) x ^= (uint8_t)s[i];
  return x;
}

// Dong goi: body -> "$body*HH\n". Tra ve do dai, 0 neu khong du cho.
static inline size_t ls_frame(char *out, size_t cap, const char *body) {
  size_t n = strlen(body);
  if (n + 6 > cap) return 0;
  int w = snprintf(out, cap, "$%s*%02X\n", body, ls_xor(body, n));
  return (w > 0 && (size_t)w < cap) ? (size_t)w : 0;
}

// Bo nhan: dua tung byte vao feed(); tra ve true khi co 1 khung hop le trong buf.
struct LsRx {
  char   buf[LS_MAX_FRAME];
  size_t n = 0;
  bool   active = false;
  uint32_t badFrames = 0;

  bool feed(char c) {
    if (c == '$') { active = true; n = 0; return false; }
    if (!active) return false;
    if (c == '\r') return false;
    if (c == '\n') {
      active = false;
      if (n < 4 || buf[n - 3] != '*') { badFrames++; return false; }
      buf[n] = 0;
      uint8_t want = (uint8_t)strtoul(buf + n - 2, nullptr, 16);
      if (ls_xor(buf, n - 3) != want) { badFrames++; return false; }
      buf[n - 3] = 0;                   // cat phan "*HH"
      return true;
    }
    if (n + 1 >= sizeof(buf)) { active = false; badFrames++; return false; }
    buf[n++] = c;
    return false;
  }
};

// Tach truong theo dau phay (sua truc tiep tren chuoi). Tra ve so truong.
static inline int ls_split(char *body, char *f[], int maxf) {
  int n = 0;
  char *p = body;
  while (n < maxf) {
    f[n++] = p;
    char *c = strchr(p, ',');
    if (!c) break;
    *c = 0;
    p = c + 1;
  }
  return n;
}

// Ma hoa chuoi bat ky (SSID, mat khau) thanh HEX de khong dung dau phay / dau sao
static inline void ls_hex_enc(const char *in, char *out, size_t cap) {
  static const char *H = "0123456789ABCDEF";
  size_t o = 0;
  for (; *in && o + 2 < cap; in++) {
    out[o++] = H[((uint8_t)*in) >> 4];
    out[o++] = H[((uint8_t)*in) & 15];
  }
  out[o] = 0;
}
static inline int ls_hexv(char c) {
  if (c >= '0' && c <= '9') return c - '0';
  if (c >= 'A' && c <= 'F') return c - 'A' + 10;
  if (c >= 'a' && c <= 'f') return c - 'a' + 10;
  return -1;
}
static inline bool ls_hex_dec(const char *in, char *out, size_t cap) {
  size_t o = 0;
  while (in[0] && in[1]) {
    int a = ls_hexv(in[0]), b = ls_hexv(in[1]);
    if (a < 0 || b < 0 || o + 1 >= cap) { out[0] = 0; return false; }
    out[o++] = (char)((a << 4) | b);
    in += 2;
  }
  out[o] = 0;
  return in[0] == 0;
}

// ---------------- Khung S (trang thai) ----------------
static inline int ls_fmt_status(char *body, size_t cap, const LsStatus &s) {
  return snprintf(body, cap, "S,%u,%u,%u,%u,%d,%d,%d,%u,%u,%lu,%u,%u,%u,%u,%u",
                  s.state, s.fault, s.done, s.sensorOk ? 1 : 0,
                  (int)lroundf(s.t * 10), (int)lroundf(s.h * 10), (int)lroundf(s.sv * 10),
                  s.hs, s.tmin, (unsigned long)s.elapsed, s.pwm, s.preset, s.wifi, s.seq, s.lock);
}
static inline bool ls_parse_status(char *f[], int n, LsStatus &s) {
  if (n < 16) return false;
  s.state    = (uint8_t)atoi(f[1]);
  s.fault    = (uint8_t)atoi(f[2]);
  s.done     = (uint8_t)atoi(f[3]);
  s.sensorOk = atoi(f[4]) != 0;
  s.t        = atoi(f[5]) / 10.0f;
  s.h        = atoi(f[6]) / 10.0f;
  s.sv       = atoi(f[7]) / 10.0f;
  s.hs       = (uint8_t)atoi(f[8]);
  s.tmin     = (uint16_t)atoi(f[9]);
  s.elapsed  = (uint32_t)strtoul(f[10], nullptr, 10);
  s.pwm      = (uint8_t)atoi(f[11]);
  s.preset   = (uint8_t)atoi(f[12]);
  s.wifi     = (uint8_t)atoi(f[13]);
  s.seq      = (uint8_t)atoi(f[14]);
  s.lock     = (uint8_t)atoi(f[15]);
  return true;
}

// ---------------- Khung W (thong tin Wi-Fi) ----------------
static inline int ls_fmt_wifi(char *body, size_t cap, const LsWifiInfo &w) {
  char a[70], b[70], c[130];
  ls_hex_enc(w.ssid, a, sizeof(a));
  ls_hex_enc(w.apSsid, b, sizeof(b));
  ls_hex_enc(w.apPass, c, sizeof(c));
  return snprintf(body, cap, "W,%u,%s,%s,%d,%s,%s,%s", w.sta, a, w.ip, w.rssi, b, c, w.apIp);
}
static inline bool ls_parse_wifi(char *f[], int n, LsWifiInfo &w) {
  if (n < 8) return false;
  w.sta = (uint8_t)atoi(f[1]);
  ls_hex_dec(f[2], w.ssid, sizeof(w.ssid));
  snprintf(w.ip, sizeof(w.ip), "%s", f[3]);
  w.rssi = atoi(f[4]);
  ls_hex_dec(f[5], w.apSsid, sizeof(w.apSsid));
  ls_hex_dec(f[6], w.apPass, sizeof(w.apPass));
  snprintf(w.apIp, sizeof(w.apIp), "%s", f[7]);
  return true;
}

// Lam tron thoi gian ve boi so cua LS_TM_STEP va gioi han
static inline uint16_t ls_fix_time(long m) {
  if (m < LS_TM_MIN) m = LS_TM_MIN;
  if (m > LS_TM_MAX) m = LS_TM_MAX;
  m = ((m + LS_TM_STEP / 2) / LS_TM_STEP) * LS_TM_STEP;
  return (uint16_t)m;
}

#endif // LOSAY_PROTO_H

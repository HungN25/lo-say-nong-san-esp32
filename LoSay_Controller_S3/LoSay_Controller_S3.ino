// =============================================================================
//  LoSay_Controller_S3.ino  -  BO DIEU KHIEN LO SAY NONG SAN  (ESP32-S3)
//
//  Chuc nang
//    - Doc DHT22 (nhiet do + do am trong buong say) moi 2 giay
//    - PID nhiet do -> PWM 2 bo suoi 12 V / 100 W qua 2 module MOSFET
//    - Tu dung khi het thoi gian hoac khi do am buong say dat muc cai dat
//    - An toan: mat cam bien, qua nhiet, watchdog; sau khi cap nguon suoi LUON TAT
//    - Giao tiep UART voi man hinh ESP32 CYD 3.5" (giao thuc trong losay_proto.h)
//    - Wi-Fi: luon phat AP rieng + (tuy chon) noi vao Wi-Fi nha; Web Server dieu khien
//
//  Board trong Arduino IDE : "ESP32S3 Dev Module"   (core esp32 2.x hoac 3.x)
//  Thu vien can cai        : KHONG can cai them (doc DHT22 bang dht22.h kem theo)
//
//  DAY LA NGUYEN MAU HOC TAP - KHONG PHAI BO DIEU KHIEN AN TOAN DUOC CHUNG NHAN.
//  Bat buoc co cau chi + ro-le nhiet / cau chi nhiet doc lap mac noi tiep voi bo suoi.
// =============================================================================
#include <WiFi.h>
#include <WebServer.h>
#include <ESPmDNS.h>
#include <Preferences.h>
#include <Ticker.h>
#include "losay_proto.h"
#include "dryer_core.h"
#include "dht22.h"
#include "web_page.h"

// ============================ CAU HINH PHAN CUNG ============================
#define PIN_DHT            21      // DHT22 DATA  (theo so do dau day)
#define PIN_HEATER1        18      // Suoi 1 - chan TRIG/PWM cua module MOSFET
#define PIN_HEATER2        17      // Suoi 2 - chan TRIG/PWM cua module MOSFET
#define PIN_FAN            -1      // -1 = quat noi thang 12 V. Neu dung them 1 module MOSFET cho 2 quat: dien so GPIO
#define PIN_HMI_RX         15      // S3 RX  <-- TX cua CYD (GPIO22, cong P3)
#define PIN_HMI_TX         16      // S3 TX  --> RX cua CYD (GPIO35, cong P3)

#define HEATER_ACTIVE_HIGH 1       // module MOSFET kich muc cao
#define PWM_FREQ_HZ        200     // tai thuan tro -> tan so thap cho MOSFET mat
#define PWM_BITS           10

// 1 = dang say thi KHONG cho doi nhiet do / do am / thoi gian / loai nong san (phai DUNG truoc)
// 0 = cho doi ngay trong luc say.   (Thong so PID luon chinh duoc khi dang say de tuning.)
#define LOCK_PARAMS_WHILE_RUNNING 1

#define AP_PASSWORD        "12345678"   // mat khau Wi-Fi do lo say phat ra (>= 8 ky tu) - NEN DOI
#define HOSTNAME           "losay"      // http://losay.local

#define STATUS_PERIOD_MS   500
#define WIFI_TIMEOUT_MS    15000
#define WIFI_RETRY_MS      120000
#define NVS_DELAY_MS       2000
// =============================================================================

Dht22       dht(PIN_DHT);
DryerCore   core;
WebServer   server(80);
Preferences prefs;
LsRx        rx;

static char     apSsid[20];
static String   staSsid, staPass;
static uint8_t  wifiState = LS_W_AP_ONLY;
static uint32_t wifiT0 = 0;
static bool     mdnsOn = false;
static bool     scanning = false;

static uint8_t  seq = 1;             // tang khi PID / Wi-Fi doi -> HMI xin lai
static bool     nvsDirty = false;
static uint32_t nvsT0 = 0;
static uint32_t lastSampleMs = 0, lastStatusMs = 0;

// "Cho canh" bo suoi: chay bang timer rieng, khong phu thuoc loop().
// Neu vong dieu khien khong chay qua GUARD_OFF_MS -> tat suoi; qua GUARD_RESET_MS -> khoi dong lai.
#define GUARD_OFF_MS    10000
#define GUARD_RESET_MS  30000
static Ticker            guardTicker;
static volatile uint32_t lastControlMs = 0;

// ------------------------------ PWM bo suoi ---------------------------------
static bool pwmOk = true;
static void heaterSetup() {
  // Dua chan ve muc TAT truoc tien
  pinMode(PIN_HEATER1, OUTPUT); digitalWrite(PIN_HEATER1, HEATER_ACTIVE_HIGH ? LOW : HIGH);
  pinMode(PIN_HEATER2, OUTPUT); digitalWrite(PIN_HEATER2, HEATER_ACTIVE_HIGH ? LOW : HIGH);
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  bool a = ledcAttach(PIN_HEATER1, PWM_FREQ_HZ, PWM_BITS);
  bool b = ledcAttach(PIN_HEATER2, PWM_FREQ_HZ, PWM_BITS);
  pwmOk = a && b;
#else
  ledcSetup(0, PWM_FREQ_HZ, PWM_BITS); ledcAttachPin(PIN_HEATER1, 0);
  ledcSetup(1, PWM_FREQ_HZ, PWM_BITS); ledcAttachPin(PIN_HEATER2, 1);
#endif
  if (PIN_FAN >= 0) { pinMode(PIN_FAN, OUTPUT); digitalWrite(PIN_FAN, LOW); }
}

static void heaterWrite(float percent) {
  const uint32_t full = (1u << PWM_BITS) - 1;
  percent = ls_clampf(percent, 0.0f, 100.0f);
  uint32_t duty = (uint32_t)lroundf(percent * full / 100.0f);
  if (!HEATER_ACTIVE_HIGH) duty = full - duty;
#if ESP_ARDUINO_VERSION_MAJOR >= 3
  ledcWrite(PIN_HEATER1, duty);
  ledcWrite(PIN_HEATER2, duty);
#else
  ledcWrite(0, duty);
  ledcWrite(1, duty);
#endif
}

static void guardTick() {
  uint32_t idle = millis() - lastControlMs;
  if (idle > GUARD_OFF_MS)   heaterWrite(0);
  if (idle > GUARD_RESET_MS) ESP.restart();          // sau khoi dong lai suoi luon tat
}

static void applyOutputs() {
  lastControlMs = millis();
  heaterWrite(core.output());                      // output() = 0 khi khong o trang thai DANG SAY
  if (PIN_FAN >= 0) digitalWrite(PIN_FAN, core.fanOn() ? HIGH : LOW);
}

// ------------------------------ Luu cau hinh --------------------------------
static void markDirty() { nvsDirty = true; nvsT0 = millis(); }

static void loadConfig() {
  prefs.begin("losay", false);
  DryerConfig d;                                   // gia tri mac dinh
  float   sv = prefs.getFloat("sv", d.sv);
  uint8_t hs = prefs.getUChar("hs", d.hs);
  uint16_t tm = prefs.getUShort("tm", d.tmin);
  uint8_t pre = prefs.getUChar("pre", d.preset);
  if (LS_LOCK_HUMIDITY && pre < LS_PRESET_COUNT) hs = LS_PRESETS[pre].hs;
  if (core.setParams(sv, hs, tm, pre) != LS_ACK_OK) core.cfg = d;
  if (core.setPid(prefs.getFloat("kp", d.kp), prefs.getFloat("ki", d.ki), prefs.getFloat("kd", d.kd)) != LS_ACK_OK) {
    core.cfg.kp = d.kp; core.cfg.ki = d.ki; core.cfg.kd = d.kd;
  }
  staSsid = prefs.getString("ssid", "");
  staPass = prefs.getString("pass", "");
}

static void saveConfig() {
  const DryerConfig &c = core.cfg;
  prefs.putFloat("sv", c.sv);  prefs.putUChar("hs", c.hs);  prefs.putUShort("tm", c.tmin);
  prefs.putUChar("pre", c.preset);
  prefs.putFloat("kp", c.kp);  prefs.putFloat("ki", c.ki);  prefs.putFloat("kd", c.kd);
  prefs.putString("ssid", staSsid);  prefs.putString("pass", staPass);
  nvsDirty = false;
}

// ------------------------------ Lenh dung chung (HMI + Web) -----------------
static LsAck cmdRun(int v) {
  LsAck a = LS_ACK_OK;
  if (v == 1)      a = core.start();
  else if (v == 0) core.stop(LS_D_USER);
  else if (v == 2) a = core.acknowledge();
  else             a = LS_ACK_FORMAT;
  applyOutputs();                                  // tac dong ngay, khong cho chu ky sau
  return a;
}

static LsAck cmdSet(float sv, int hs, long tm, int preset) {
  if (LOCK_PARAMS_WHILE_RUNNING && core.running()) return LS_ACK_BUSY;
  if (preset < 0 || preset > 255) return LS_ACK_RANGE;
  // Khoa do am: bo qua gia tri gui len, lay theo loai nong san; "Tuy chinh" thi giu gia tri hien tai
  if (LS_LOCK_HUMIDITY) hs = (preset < LS_PRESET_COUNT) ? LS_PRESETS[preset].hs : core.cfg.hs;
  LsAck a = core.setParams(sv, hs, tm, (uint8_t)preset);
  if (a == LS_ACK_OK) markDirty();
  return a;
}

static LsAck cmdPid(float kp, float ki, float kd) {
  LsAck a = core.setPid(kp, ki, kd);
  if (a == LS_ACK_OK) { markDirty(); seq++; }
  return a;
}

// ------------------------------ Wi-Fi ---------------------------------------
static void wifiConnectSta() {
  if (staSsid.length() == 0) { wifiState = LS_W_AP_ONLY; return; }
  WiFi.setAutoReconnect(true);
  WiFi.begin(staSsid.c_str(), staPass.c_str());
  wifiState = LS_W_CONNECTING; wifiT0 = millis();
}

static void wifiSetup() {
  uint8_t mac[6];
  WiFi.persistent(false);
  WiFi.mode(WIFI_AP_STA);
  WiFi.macAddress(mac);
  snprintf(apSsid, sizeof(apSsid), "LoSay-%02X%02X", mac[4], mac[5]);
  WiFi.setHostname(HOSTNAME);
  WiFi.softAP(apSsid, AP_PASSWORD);
  wifiConnectSta();
}

static void wifiLoop() {
  uint32_t now = millis();
  if (staSsid.length() == 0) {
    if (wifiState != LS_W_AP_ONLY) { wifiState = LS_W_AP_ONLY; seq++; }
    return;
  }
  if (scanning) { wifiT0 = now; return; }            // dang quet: tam hoan dem thoi gian
  bool up = (WiFi.status() == WL_CONNECTED);
  switch (wifiState) {
    case LS_W_CONNECTED:
      if (!up) { wifiState = LS_W_CONNECTING; wifiT0 = now; seq++; }
      break;
    case LS_W_CONNECTING:
      if (up) {
        wifiState = LS_W_CONNECTED; seq++;
        if (!mdnsOn) { mdnsOn = MDNS.begin(HOSTNAME); if (mdnsOn) MDNS.addService("http", "tcp", 80); }
        Serial.printf("[WiFi] da ket noi %s  IP %s\n", staSsid.c_str(), WiFi.localIP().toString().c_str());
      } else if (now - wifiT0 > WIFI_TIMEOUT_MS) {
        // Ngung thu ket noi de AP cua lo say on dinh (STA do kenh lien tuc lam AP chap chon)
        WiFi.setAutoReconnect(false);
        WiFi.disconnect(false);
        wifiState = LS_W_FAILED; wifiT0 = now; seq++;
        Serial.println("[WiFi] khong ket noi duoc - se thu lai sau");
      }
      break;
    case LS_W_FAILED:
      if (now - wifiT0 > WIFI_RETRY_MS) { wifiConnectSta(); seq++; }
      break;
    default:
      wifiConnectSta(); seq++;
      break;
  }
}

static void fillWifi(LsWifiInfo &w) {
  memset(&w, 0, sizeof(w));
  w.sta = wifiState;
  snprintf(w.ssid, sizeof(w.ssid), "%s", staSsid.c_str());
  snprintf(w.ip, sizeof(w.ip), "%s", wifiState == LS_W_CONNECTED ? WiFi.localIP().toString().c_str() : "0.0.0.0");
  w.rssi = (wifiState == LS_W_CONNECTED) ? WiFi.RSSI() : 0;
  snprintf(w.apSsid, sizeof(w.apSsid), "%s", apSsid);
  snprintf(w.apPass, sizeof(w.apPass), "%s", AP_PASSWORD);
  snprintf(w.apIp, sizeof(w.apIp), "%s", WiFi.softAPIP().toString().c_str());
}

// ------------------------------ UART toi man hinh ---------------------------
static void hmiSend(const char *body) {
  char frame[LS_MAX_FRAME + 8];
  size_t n = ls_frame(frame, sizeof(frame), body);
  if (n) Serial1.write((const uint8_t *)frame, n);
}

static void hmiAck(const char *cmd, LsAck code) {
  char b[24];
  snprintf(b, sizeof(b), "A,%s,%u", cmd, (unsigned)code);
  hmiSend(b);
}

static void hmiSendStatus() {
  LsStatus s;
  core.fillStatus(s);
  s.wifi = wifiState; s.seq = seq; s.lock = LOCK_PARAMS_WHILE_RUNNING;
  char b[LS_MAX_FRAME];
  ls_fmt_status(b, sizeof(b), s);
  hmiSend(b);
  lastStatusMs = millis();
}

static void hmiSendPidWifi() {
  char b[LS_MAX_FRAME];
  snprintf(b, sizeof(b), "P,%.3f,%.4f,%.2f", core.cfg.kp, core.cfg.ki, core.cfg.kd);
  hmiSend(b);
  LsWifiInfo w; fillWifi(w);
  ls_fmt_wifi(b, sizeof(b), w);
  hmiSend(b);
}

static void factoryReset() {
  prefs.clear();
  core.cfg = DryerConfig();
  staSsid = ""; staPass = "";
  WiFi.setAutoReconnect(false);
  WiFi.disconnect(false);
  wifiState = LS_W_AP_ONLY;
  seq++;
  saveConfig();
}

static void hmiHandle(char *body) {
  char *f[LS_MAX_FIELDS];
  int n = ls_split(body, f, LS_MAX_FIELDS);
  const char *c = f[0];

  if (!strcmp(c, "G")) {
    hmiSendPidWifi();
  } else if (!strcmp(c, "R")) {
    hmiAck("R", n >= 2 ? cmdRun(atoi(f[1])) : LS_ACK_FORMAT);
    hmiSendStatus();
  } else if (!strcmp(c, "C")) {
    hmiAck("C", n >= 5 ? cmdSet(atoi(f[1]) / 10.0f, atoi(f[2]), atol(f[3]), atoi(f[4])) : LS_ACK_FORMAT);
    hmiSendStatus();
  } else if (!strcmp(c, "K")) {
    hmiAck("K", n >= 4 ? cmdPid(strtof(f[1], nullptr), strtof(f[2], nullptr), strtof(f[3], nullptr)) : LS_ACK_FORMAT);
    hmiSendPidWifi();
  } else if (!strcmp(c, "WS")) {
    if (!scanning) {
      if (wifiState != LS_W_CONNECTED) { WiFi.setAutoReconnect(false); WiFi.disconnect(false); }
      WiFi.scanDelete();
      scanning = (WiFi.scanNetworks(true /*khong chan*/, false) != WIFI_SCAN_FAILED);
    }
    hmiAck("WS", scanning ? LS_ACK_OK : LS_ACK_FAULT);
  } else if (!strcmp(c, "WC")) {
    char ssid[33], pass[65];
    if (n >= 3 && ls_hex_dec(f[1], ssid, sizeof(ssid)) && ls_hex_dec(f[2], pass, sizeof(pass)) && ssid[0]) {
      staSsid = ssid; staPass = pass;
      saveConfig();
      WiFi.disconnect(false);
      wifiConnectSta(); seq++;
      hmiAck("WC", LS_ACK_OK);
    } else {
      hmiAck("WC", LS_ACK_FORMAT);
    }
    hmiSendPidWifi();
  } else if (!strcmp(c, "WX")) {
    staSsid = ""; staPass = "";
    saveConfig();
    WiFi.setAutoReconnect(false);
    WiFi.disconnect(false);
    wifiState = LS_W_AP_ONLY; seq++;
    hmiAck("WX", LS_ACK_OK);
    hmiSendPidWifi();
  } else if (!strcmp(c, "FR")) {
    if (core.running()) hmiAck("FR", LS_ACK_BUSY);
    else { factoryReset(); hmiAck("FR", LS_ACK_OK); }
    hmiSendPidWifi();
    hmiSendStatus();
  }
}

static void hmiLoop() {
  while (Serial1.available()) {
    if (rx.feed((char)Serial1.read())) {
      static bool first = true;
      if (first) { first = false; Serial.println("[HMI] da nhan lenh tu man hinh - UART thong ca hai chieu"); }
      hmiHandle(rx.buf);
    }
  }
}

// Gui ket qua quet Wi-Fi (toi da 12 mang, bo trung ten, bo mang an)
static void scanLoop() {
  if (!scanning) return;
  int n = WiFi.scanComplete();
  if (n == WIFI_SCAN_RUNNING) return;
  scanning = false;
  char b[LS_MAX_FRAME], hex[70];
  int idx[12], cnt = 0;
  for (int i = 0; i < n && cnt < 12; i++) {
    String s = WiFi.SSID(i);
    if (s.length() == 0) continue;
    bool dup = false;
    for (int k = 0; k < cnt; k++) if (WiFi.SSID(idx[k]) == s) { dup = true; break; }
    if (!dup) idx[cnt++] = i;
  }
  if (cnt == 0) { hmiSend("N,0,0,0,0,"); }
  for (int k = 0; k < cnt; k++) {
    ls_hex_enc(WiFi.SSID(idx[k]).c_str(), hex, sizeof(hex));
    snprintf(b, sizeof(b), "N,%d,%d,%d,%d,%s", k, cnt, (int)WiFi.RSSI(idx[k]),
             WiFi.encryptionType(idx[k]) == WIFI_AUTH_OPEN ? 0 : 1, hex);
    hmiSend(b);
  }
  WiFi.scanDelete();
  if (staSsid.length() && wifiState != LS_W_CONNECTED) { wifiConnectSta(); seq++; }   // noi lai mang da luu
}

// ------------------------------ Web Server ----------------------------------
static void webAck(LsAck a) {
  char b[24];
  snprintf(b, sizeof(b), "{\"ack\":%u}", (unsigned)a);
  server.send(200, "application/json", b);
}

static void webSetup() {
  server.on("/", HTTP_GET, []() { server.send_P(200, "text/html; charset=utf-8", WEB_PAGE); });

  server.on("/api/status", HTTP_GET, []() {
    LsStatus s; core.fillStatus(s);
    char b[420];
    snprintf(b, sizeof(b),
             "{\"state\":%u,\"fault\":%u,\"done\":%u,\"ok\":%u,\"t\":%.1f,\"h\":%.1f,\"sv\":%.1f,\"hs\":%u,"
             "\"tm\":%u,\"el\":%lu,\"pwm\":%u,\"preset\":%u,\"lock\":%u,\"hl\":%u,\"kp\":%.3f,\"ki\":%.4f,\"kd\":%.2f,"
             "\"wifi\":%u,\"ip\":\"%s\"}",
             s.state, s.fault, s.done, s.sensorOk ? 1 : 0, s.sensorOk ? s.t : 0.0f, s.sensorOk ? s.h : 0.0f,
             s.sv, s.hs, s.tmin, (unsigned long)s.elapsed, s.pwm, s.preset, (unsigned)LOCK_PARAMS_WHILE_RUNNING, (unsigned)LS_LOCK_HUMIDITY,
             core.cfg.kp, core.cfg.ki, core.cfg.kd, wifiState,
             wifiState == LS_W_CONNECTED ? WiFi.localIP().toString().c_str() : WiFi.softAPIP().toString().c_str());
    server.sendHeader("Cache-Control", "no-store");
    server.send(200, "application/json", b);
  });

  server.on("/api/presets", HTTP_GET, []() {
    String j = "[";
    for (uint8_t i = 0; i < LS_PRESET_COUNT; i++) {
      char b[160];
      snprintf(b, sizeof(b), "%s{\"name\":\"%s\",\"range\":\"%s\",\"sv\":%u,\"hs\":%u,\"tm\":%u}", i ? "," : "",
               LS_PRESETS[i].name, LS_PRESETS[i].range, LS_PRESETS[i].sv, LS_PRESETS[i].hs, LS_PRESETS[i].tmin);
      j += b;
    }
    j += "]";
    server.send(200, "application/json; charset=utf-8", j);
  });

  server.on("/api/run", HTTP_POST, []() {
    webAck(server.hasArg("v") ? cmdRun(server.arg("v").toInt()) : LS_ACK_FORMAT);
  });

  server.on("/api/set", HTTP_POST, []() {
    if (!server.hasArg("sv") || !server.hasArg("hs") || !server.hasArg("tm")) { webAck(LS_ACK_FORMAT); return; }
    int preset = server.hasArg("preset") ? server.arg("preset").toInt() : LS_PRESET_CUSTOM;
    webAck(cmdSet(server.arg("sv").toFloat(), server.arg("hs").toInt(), server.arg("tm").toInt(), preset));
  });

  server.on("/api/pid", HTTP_POST, []() {
    if (!server.hasArg("kp") || !server.hasArg("ki") || !server.hasArg("kd")) { webAck(LS_ACK_FORMAT); return; }
    webAck(cmdPid(server.arg("kp").toFloat(), server.arg("ki").toFloat(), server.arg("kd").toFloat()));
  });

  server.onNotFound([]() { server.sendHeader("Location", "/"); server.send(302, "text/plain", ""); });
  server.begin();
}

// ------------------------------ Lay mau + dieu khien ------------------------
static void sampleLoop() {
  uint32_t now = millis();
  if (now - lastSampleMs < (uint32_t)(DRY_SAMPLE_S * 1000)) return;
  float dt = (lastSampleMs == 0) ? DRY_SAMPLE_S : (now - lastSampleMs) / 1000.0f;
  lastSampleMs = now;

  float h = NAN, t = NAN;
  uint8_t err = dht.read(t, h);
  bool ok = (err == DHT22_OK);
  static uint8_t lastErr = 255;
  if (err != lastErr) { lastErr = err; Serial.printf("[DHT22] %s\n", dht22_err_text(err)); }

  uint8_t before = core.state();
  core.onSample(ok, t, h, dt);
  applyOutputs();

  if (core.state() != before) {
    Serial.printf("[Lo say] trang thai %u -> %u (loi %u, ly do %u)\n", before, core.state(), core.fault(), core.doneWhy());
    hmiSendStatus();
  }
}

// Ly do khoi dong gan nhat - de biet lo dung giua chung vi sut nguon hay vi chuong trinh
static const char *resetReasonText() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:  return "bat nguon / nap chuong trinh";
    case ESP_RST_BROWNOUT: return "SUT AP NGUON (kiem tra nguon 5 V cua ESP32-S3 khi bat suoi)";
    case ESP_RST_PANIC:    return "chuong trinh gap loi";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:      return "watchdog";
    case ESP_RST_SW:       return "tu khoi dong lai (cho canh bo suoi)";
    default:               return "khac (nut RESET...)";
  }
}

// =============================================================================
void setup() {
  heaterSetup();                       // viec dau tien: bao dam suoi TAT
  heaterWrite(0);

  Serial.begin(115200);
  Serial.printf("\n[Lo say] khoi dong vi: %s\n", resetReasonText());
  if (!pwmOk) Serial.println("[Lo say] LOI: khong khoi tao duoc PWM cho bo suoi - lo se KHONG nong");
  Serial1.setRxBufferSize(1024);
  Serial1.begin(LS_BAUD, SERIAL_8N1, PIN_HMI_RX, PIN_HMI_TX);

  loadConfig();
  dht.begin();
  wifiSetup();
  webSetup();

  lastControlMs = millis();
  guardTicker.attach_ms(1000, guardTick);   // canh bo suoi doc lap voi loop()
  Serial.printf("\n[Lo say] san sang. AP: %s  mat khau: %s  http://%s\n", apSsid, AP_PASSWORD,
                WiFi.softAPIP().toString().c_str());
}

void loop() {
  hmiLoop();
  sampleLoop();
  wifiLoop();
  scanLoop();
  server.handleClient();

  if (millis() - lastStatusMs >= STATUS_PERIOD_MS) hmiSendStatus();
  if (nvsDirty && millis() - nvsT0 >= NVS_DELAY_MS) saveConfig();

  delay(2);
}

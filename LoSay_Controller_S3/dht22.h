// =============================================================================
//  dht22.h - Doc cam bien DHT22 / AM2302, co gioi han thoi gian chat che
//
//  Vi sao khong dung thu vien "DHT sensor library" cua Adafruit:
//    thu vien do khoa ngat trong luc doc va khong thoat ngay khi mat tin hieu. Neu day cam bien
//    long hoac bi nhieu giua chung, no khoa ngat qua 300 ms -> watchdog ngat khoi dong lai ESP32,
//    lo dung giua me say (loi da biet: github.com/adafruit/DHT-sensor-library/issues/211).
//  O day: moi xung cho toi da 200 us, sai mot xung la thoat ngay -> khoa ngat toi da khoang 6 ms.
//
//  Cach phan biet bit 0 / 1 giong thu vien Adafruit: so sanh do dai muc CAO voi muc THAP ngay
//  truoc no (THAP ~50 us; CAO ~27 us = bit 0, ~70 us = bit 1). Them kiem tra do dai tung xung de
//  loai xung nhieu ngan: neu khong, mot so xung nhieu cho ra gia tri SAI ma van qua tong kiem tra.
// =============================================================================
#pragma once
#include <stdint.h>

enum Dht22Err : uint8_t { DHT22_OK = 0, DHT22_NO_REPLY, DHT22_LOST, DHT22_NOISE, DHT22_CHECKSUM, DHT22_ZERO };

static inline const char *dht22_err_text(uint8_t e) {
  switch (e) {
    case DHT22_OK:       return "tot";
    case DHT22_NO_REPLY: return "cam bien khong tra loi (kiem tra day DATA / 3V3 / GND)";
    case DHT22_LOST:     return "mat tin hieu giua chung (day long hoac nhieu)";
    case DHT22_NOISE:    return "xung nhieu tren day DATA";
    case DHT22_CHECKSUM: return "sai tong kiem tra (nhieu tren day DATA)";
    default:             return "cam bien tra ve toan so 0";
  }
}

// Giai ma 40 bit tu do dai 80 xung (THAP, CAO, THAP, CAO, ...), don vi chu ky CPU; mhz = xung CPU.
static inline uint8_t dht22_decode(const uint32_t *pulse, uint32_t mhz, float &t, float &h) {
  uint8_t b[5] = { 0, 0, 0, 0, 0 };
  for (int i = 0; i < 40; i++) {
    // Datasheet: THAP 48-55 us, CAO 22-30 us (bit 0) hoac 68-75 us (bit 1). Gioi han dat rong hon nhieu
    // cho cam bien ban sao va day dai; THAP >= 30 us la du de 1 xung nhieu khong the che thanh bit gia.
    if (pulse[2 * i] < 30u * mhz || pulse[2 * i] > 120u * mhz) return DHT22_NOISE;
    if (pulse[2 * i + 1] < 8u * mhz || pulse[2 * i + 1] > 120u * mhz) return DHT22_NOISE;
    b[i / 8] = (uint8_t)(b[i / 8] << 1);
    if (pulse[2 * i + 1] > pulse[2 * i]) b[i / 8] |= 1;
  }
  if ((uint8_t)(b[0] + b[1] + b[2] + b[3]) != b[4]) return DHT22_CHECKSUM;
  if ((b[0] | b[1] | b[2] | b[3]) == 0) return DHT22_ZERO;      // 0 do C + 0 %RH: khong the co that
  h = ((b[0] << 8) | b[1]) * 0.1f;
  t = (((b[2] & 0x7F) << 8) | b[3]) * 0.1f;
  if (b[2] & 0x80) t = -t;
  return DHT22_OK;
}

class Dht22 {
public:
  explicit Dht22(uint8_t pin) : _pin(pin) {}
  void begin() { pinMode(_pin, INPUT_PULLUP); }

  // Goi khong nhanh hon 2 giay / lan. Tra ve DHT22_OK va ghi t (do C), h (%RH) khi doc duoc.
  uint8_t read(float &t, float &h) {
    uint32_t p[80];
    const uint32_t mhz = getCpuFrequencyMhz();
    _limit = 200u * mhz;                         // 200 us tinh bang chu ky CPU

    // Tin hieu bat dau: keo THAP >= 1 ms roi nha ra
    pinMode(_pin, INPUT_PULLUP);
    delay(1);
    pinMode(_pin, OUTPUT);
    digitalWrite(_pin, LOW);
    delayMicroseconds(1100);
    pinMode(_pin, INPUT_PULLUP);
    delayMicroseconds(55);

    uint8_t e = DHT22_OK;
    portENTER_CRITICAL(&_mux);                   // doan nay can dinh thoi chinh xac
    // Cam bien nhanh: luc nay da keo THAP. Cam bien cham: cho them toi da 200 us.
    const uint32_t t0 = ESP.getCycleCount();
    while (digitalRead(_pin) == HIGH && e == DHT22_OK) {
      if (ESP.getCycleCount() - t0 > _limit) e = DHT22_NO_REPLY;
    }
    if (e == DHT22_OK) {                         // tra loi: THAP ~80 us roi CAO ~80 us
      uint32_t lo = pulse(LOW), hi = lo ? pulse(HIGH) : 0;
      if (hi == 0) e = DHT22_NO_REPLY;
      else if (hi < 40u * mhz) e = DHT22_NOISE;
    }
    for (int i = 0; e == DHT22_OK && i < 80; i += 2) {
      p[i] = pulse(LOW);
      p[i + 1] = p[i] ? pulse(HIGH) : 0;
      if (p[i + 1] == 0) e = DHT22_LOST;
    }
    portEXIT_CRITICAL(&_mux);
    return e == DHT22_OK ? dht22_decode(p, mhz, t, h) : e;
  }

private:
  // Do dai (chu ky CPU) chan giu muc 'level'. 0 = chan khong o muc do, hoac qua 200 us.
  uint32_t pulse(int level) {
    const uint32_t t0 = ESP.getCycleCount();
    bool seen = false;
    while (digitalRead(_pin) == level) {
      seen = true;
      if (ESP.getCycleCount() - t0 > _limit) return 0;
    }
    return seen ? (ESP.getCycleCount() - t0) | 1u : 0;
  }

  uint8_t      _pin;
  uint32_t     _limit = 48000;
  portMUX_TYPE _mux = portMUX_INITIALIZER_UNLOCKED;
};

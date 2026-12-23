// =============================================================================
//  dryer_core.h - Loi dieu khien lo say (khong phu thuoc phan cung)
//
//  - PID nhiet do -> cong suat suoi 0..100 %
//  - May trang thai: CHO -> DANG SAY -> HOAN THANH / LOI
//  - An toan: mat cam bien, qua nhiet, het gio, dat do am
//
//  File nay khong goi ham Arduino nao, nen co the bien dich va kiem thu tren PC.
// =============================================================================
#pragma once
#include "losay_proto.h"

// ---------------- Tham so an toan / thuat toan ----------------
#define DRY_SAMPLE_S          2.0f    // chu ky doc DHT22 (giay) - DHT22 khong doc nhanh hon 2 s
#define DRY_SENSOR_FAIL_MAX   5       // so lan doc loi lien tiep -> bao LOI CAM BIEN (~10 s)
#define DRY_T_ABS_MAX         80.0f   // qua nhiet tuyet doi (do C)
#define DRY_T_OVER_MARGIN     12.0f   // qua nhiet so voi nhiet do dat (sau khi da on dinh)
#define DRY_T_JUMP_MAX        10.0f   // mau nhay qua lon so voi mau truoc -> coi la doc loi
#define DRY_SOAK_BAND         2.0f    // coi nhu "dat nhiet" khi T >= SV - 2
#define DRY_HUM_MIN_RUN_S     600     // chi xet do am sau it nhat 10 phut say
#define DRY_HUM_HOLD_S        120     // do am phai <= muc dat lien tuc 2 phut moi ket thuc
#define DRY_FAN_AFTERRUN_S    120     // quat chay them 2 phut sau khi tat suoi
#define DRY_I_ZONE            3.0f    // tich phan khi |sai so| <= 3 do C ...
#define DRY_I_SLOW_RATE       0.005f  // ... hoac khi nhiet do gan nhu dung yen (< 0.3 do C/phut).
                                      // Nho vay khau I khong "tich" trong luc dang gia nhiet nhanh -> it vot lo.

// ---------------- Mac dinh ----------------
#define DRY_DEF_SV      60.0f
#define DRY_DEF_HS      18
#define DRY_DEF_TMIN    480
#define DRY_DEF_KP      LS_DEF_KP // % cong suat / do C
#define DRY_DEF_KI      LS_DEF_KI // % / (do C * giay)
#define DRY_DEF_KD      LS_DEF_KD // % / (do C / giay)
#define DRY_DEF_PRESET  0

struct DryerConfig {
  float    sv    = DRY_DEF_SV;
  uint8_t  hs    = DRY_DEF_HS;
  uint16_t tmin  = DRY_DEF_TMIN;
  float    kp    = DRY_DEF_KP;
  float    ki    = DRY_DEF_KI;
  float    kd    = DRY_DEF_KD;
  uint8_t  preset = DRY_DEF_PRESET;
};

class DryerCore {
public:
  DryerConfig cfg;

  // ----- doc trang thai -----
  uint8_t  state()    const { return _state; }
  uint8_t  fault()    const { return _fault; }
  uint8_t  doneWhy()  const { return _done; }
  bool     sensorOk() const { return _sensorOk; }
  float    temp()     const { return _t; }
  float    humid()    const { return _h; }
  float    output()   const { return (_state == LS_RUN) ? _out : 0.0f; }   // 0..100 %
  uint32_t elapsedS() const { return (uint32_t)_elapsed; }
  bool     running()  const { return _state == LS_RUN; }

  // Quat doi luu: chay khi dang say va chay them mot luc sau khi dung de giai nhiet day suoi
  bool fanOn() const { return _state == LS_RUN || _afterRun > 0.0f; }

  // ----- lenh -----
  // Sau khi cap nguon luon o trang thai CHO: suoi tat cho den khi nguoi dung bam BAT DAU.
  LsAck start() {
    if (_state == LS_FAULT) return LS_ACK_FAULT;
    if (_state == LS_RUN)   return LS_ACK_OK;
    if (!_sensorOk)         return LS_ACK_SENSOR;
    _state = LS_RUN; _done = LS_D_NONE;
    _elapsed = 0; _afterRun = 0;
    _integ = 0; _dFilt = 0; _out = 0; _havePrev = false;
    _soaked = false; _humHold = 0;
    return LS_ACK_OK;
  }

  void stop(uint8_t why = LS_D_USER) {
    if (_state != LS_RUN) return;
    _state = LS_DONE; _done = why;
    _out = 0; _afterRun = DRY_FAN_AFTERRUN_S;
  }

  // Xoa loi (chi khi cam bien da doc lai duoc) hoac xac nhan HOAN THANH -> CHO
  LsAck acknowledge() {
    if (_state == LS_FAULT) {
      if (!_sensorOk) return LS_ACK_SENSOR;
      if (_t >= DRY_T_ABS_MAX - 5.0f) return LS_ACK_FAULT;      // con qua nong
      _fault = LS_F_NONE; _state = LS_IDLE; _done = LS_D_NONE;
      return LS_ACK_OK;
    }
    if (_state == LS_DONE) { _state = LS_IDLE; _done = LS_D_NONE; }
    return LS_ACK_OK;
  }

  // Doi thong so say. Tra ve ma loi neu ngoai gioi han.
  LsAck setParams(float sv, int hs, long tmin, uint8_t preset) {
    if (!(sv >= LS_SV_MIN && sv <= LS_SV_MAX)) return LS_ACK_RANGE;
    if (!(hs == 0 || (hs >= LS_HS_MIN && hs <= LS_HS_MAX))) return LS_ACK_RANGE;
    if (tmin < LS_TM_MIN || tmin > LS_TM_MAX) return LS_ACK_RANGE;
    if (preset != LS_PRESET_CUSTOM && preset >= LS_PRESET_COUNT) return LS_ACK_RANGE;
    if (sv != cfg.sv) _soaked = false;          // doi SV -> xet lai "dat nhiet"
    cfg.sv = sv; cfg.hs = (uint8_t)hs; cfg.tmin = ls_fix_time(tmin); cfg.preset = preset;
    return LS_ACK_OK;
  }

  LsAck setPid(float kp, float ki, float kd) {
    if (!(kp >= 0 && kp <= LS_KP_MAX)) return LS_ACK_RANGE;
    if (!(ki >= 0 && ki <= LS_KI_MAX)) return LS_ACK_RANGE;
    if (!(kd >= 0 && kd <= LS_KD_MAX)) return LS_ACK_RANGE;
    cfg.kp = kp; cfg.ki = ki; cfg.kd = kd;
    return LS_ACK_OK;
  }

  // ----- goi moi chu ky lay mau (DRY_SAMPLE_S giay) -----
  //  ok : doc DHT22 thanh cong
  //  dt : thoi gian thuc te tu lan goi truoc (giay)
  void onSample(bool ok, float t, float h, float dt) {
    if (dt <= 0.0f || dt > 30.0f) dt = DRY_SAMPLE_S;

    // -- kiem tra hop le --
    if (ok && (isnan(t) || isnan(h) || t < -20.0f || t > 100.0f || h < 0.0f || h > 100.0f)) ok = false;
    if (ok && _havePrev && fabsf(t - _t) > DRY_T_JUMP_MAX && _failCount == 0) ok = false;   // nhieu

    if (ok) {
      float prev = _t;
      _t = t; _h = h; _failCount = 0; _sensorOk = true;
      if (_havePrev) {
        float d = (t - prev) / dt;                      // do C / giay
        _dFilt += 0.4f * (d - _dFilt);                  // loc thong thap cho khau D
      }
      _havePrev = true;
    } else {
      if (_failCount < 255) _failCount++;
      if (_failCount >= DRY_SENSOR_FAIL_MAX) {
        _sensorOk = false; _havePrev = false;
        if (_state == LS_RUN) trip(LS_F_SENSOR);
      }
    }

    if (_afterRun > 0.0f) { _afterRun -= dt; if (_afterRun < 0.0f) _afterRun = 0.0f; }

    // -- qua nhiet: xet o moi trang thai --
    if (_sensorOk && ok && _t >= DRY_T_ABS_MAX && _state != LS_FAULT) trip(LS_F_OVERTEMP);

    if (_state != LS_RUN) { _out = 0; return; }

    _elapsed += dt;

    if (ok) {
      if (_t >= cfg.sv - DRY_SOAK_BAND) _soaked = true;
      if (_soaked && _t >= cfg.sv + DRY_T_OVER_MARGIN) { trip(LS_F_OVERTEMP); return; }

      // -- PID --
      float err = cfg.sv - _t;
      float p = cfg.kp * err;
      float d = -cfg.kd * _dFilt;                        // dao ham theo gia tri do (khong giat khi doi SV)
      float u = p + _integ + d;
      // chong bao hoa tich phan: chi tich phan khi chua bao hoa, hoac khi sai so keo ra khoi bao hoa
      bool satHi = u >= 100.0f, satLo = u <= 0.0f;
      bool inZone = fabsf(err) <= DRY_I_ZONE || fabsf(_dFilt) < DRY_I_SLOW_RATE;
      if (inZone && ((!satHi && !satLo) || (satHi && err < 0) || (satLo && err > 0))) {
        _integ += cfg.ki * err * dt;
        _integ = ls_clampf(_integ, 0.0f, 100.0f);
      }
      u = p + _integ + d;
      _out = ls_clampf(u, 0.0f, 100.0f);

      // -- ket thuc theo do am --
      if (cfg.hs > 0 && _soaked && _elapsed >= DRY_HUM_MIN_RUN_S && _h <= (float)cfg.hs) {
        _humHold += dt;
        if (_humHold >= DRY_HUM_HOLD_S) { stop(LS_D_HUMID); return; }
      } else {
        _humHold = 0;
      }
    }
    // (neu doc loi 1-4 lan: giu nguyen cong suat cu, cho lan doc sau)

    // -- ket thuc theo thoi gian --
    if (_elapsed >= (float)cfg.tmin * 60.0f) stop(LS_D_TIME);
  }

  void fillStatus(LsStatus &s) const {
    s.state = _state; s.fault = _fault; s.done = _done; s.sensorOk = _sensorOk;
    s.t = _t; s.h = _h; s.sv = cfg.sv; s.hs = cfg.hs; s.tmin = cfg.tmin;
    s.elapsed = elapsedS(); s.pwm = (uint8_t)lroundf(output()); s.preset = cfg.preset;
  }

private:
  void trip(uint8_t f) {
    bool wasRun = (_state == LS_RUN);
    _state = LS_FAULT; _fault = f; _out = 0;
    if (wasRun) _afterRun = DRY_FAN_AFTERRUN_S;
  }

  uint8_t _state = LS_IDLE, _fault = LS_F_NONE, _done = LS_D_NONE;
  bool    _sensorOk = false, _havePrev = false, _soaked = false;
  uint8_t _failCount = 0;
  float   _t = 0, _h = 0;
  float   _integ = 0, _dFilt = 0, _out = 0;
  float   _elapsed = 0, _humHold = 0, _afterRun = 0;
};

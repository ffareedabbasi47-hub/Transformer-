#pragma once
#include "settings.h"
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stddef.h>

template <size_t N>
class MovingAverage {
 public:
  void push(float v) {
    if (count_ == N) sum_ -= buf_[idx_]; else count_++;
    buf_[idx_] = v;
    sum_ += v;
    idx_ = (idx_ + 1) % N;
  }
  float value() const { return count_ ? sum_ / (float)count_ : 0.0f; }
  bool hasData() const { return count_ > 0; }
  size_t count() const { return count_; }
  float spread() const {
    if (count_ == 0) return 0.0f;
    float lo = buf_[0], hi = buf_[0];
    for (size_t i = 1; i < count_; i++) { if (buf_[i] < lo) lo = buf_[i]; if (buf_[i] > hi) hi = buf_[i]; }
    return hi - lo;
  }
  void reset() { idx_ = 0; count_ = 0; sum_ = 0; }

  float median() const {
    if (count_ == 0) return 0.0f;
    float t[N];
    for (size_t i = 0; i < count_; i++) t[i] = buf_[i];
    for (size_t i = 1; i < count_; i++) { float v = t[i]; size_t j = i; while (j > 0 && t[j - 1] > v) { t[j] = t[j - 1]; j--; } t[j] = v; }
    return (count_ & 1) ? t[count_ / 2] : 0.5f * (t[count_ / 2 - 1] + t[count_ / 2]);
  }
 private:
  float buf_[N] = {0};
  size_t idx_ = 0, count_ = 0;
  float sum_ = 0;
};

class ValidityFilter {
 public:
  ValidityFilter(uint8_t failLimit, uint8_t recoverLimit)
      : fail_(failLimit), recover_(recoverLimit) {}
  void prime(bool ok) { valid_ = ok; good_ = 0; bad_ = 0; }
  bool update(bool sampleOk) {
    if (sampleOk) {
      bad_ = 0;
      if (good_ < 255) good_++;
      if (!valid_ && good_ >= recover_) valid_ = true;
    } else {
      good_ = 0;
      if (bad_ < 255) bad_++;
      if (valid_ && bad_ >= fail_) valid_ = false;
    }
    return valid_;
  }
  bool valid() const { return valid_; }
 private:
  uint8_t fail_, recover_, good_ = 0, bad_ = 0;
  bool valid_ = false;
};

class HoldTimer {
 public:
  bool update(bool cond, uint32_t now, uint32_t holdMs) {
    if (!cond) { active_ = false; return false; }
    if (!active_) { active_ = true; since_ = now; }
    return (uint32_t)(now - since_) >= holdMs;
  }
  void reset() { active_ = false; }
 private:
  bool active_ = false;
  uint32_t since_ = 0;
};

#include <stdint.h>
#include <math.h>

enum class Status : uint8_t { SAFE = 0, WARNING = 1, EMERGENCY = 2 };

inline const char* statusName(Status s) {
  switch (s) {
    case Status::SAFE: return "SAFE";
    case Status::WARNING: return "WARNING";
    default: return "EMERGENCY";
  }
}

struct RiskInput {
  bool tempValid;    float tempC;
  bool currentValid; float currentA;
  bool voltageValid; float voltageV;
  bool smoke;
  bool flame;
  bool oilValid;     int oilPct;
  int smokePct;      int flamePct;
  bool oilLow;
};

struct RiskBreakdown { int temp, current, voltage, smoke, flame, oil, base; };

inline int effSmokePct(const RiskInput& in) { return in.smokePct > 0 ? (in.smokePct > 100 ? 100 : in.smokePct) : (in.smoke ? 100 : 0); }
inline int effFlamePct(const RiskInput& in) { return in.flamePct > 0 ? (in.flamePct > 100 ? 100 : in.flamePct) : (in.flame ? 100 : 0); }

struct RiskResult {
  int risk;
  Status status;
  bool critical;
  bool sensorFault;
  RiskBreakdown parts;
  bool latched;
  int trips;
  uint32_t resetWaitMs;
  const char* reason;
};

inline float rampPoints(float x, float lo, float hi, float maxPts) {
  if (isnan(x) || x <= lo) return 0.0f;
  if (x >= hi) return maxPts;
  return maxPts * (x - lo) / (hi - lo);
}

inline RiskBreakdown scoreSensors(const RiskInput& in) {
  RiskBreakdown p = {0, 0, 0, 0, 0, 0, 0};
  if (in.tempValid)    p.temp    = (int)lroundf(rampPoints(in.tempC, TEMP_WARN_C, TEMP_CRIT_C, PTS_TEMP));
  if (in.currentValid) p.current = (int)lroundf(rampPoints(fabsf(in.currentA), CURRENT_WARN_A, CURRENT_CRIT_A, PTS_CURRENT));
  if (in.voltageValid) {
    p.voltage = (int)lroundf(rampPoints(in.voltageV, VOLT_SAFE_MAX_V, VOLT_SAFE_MAX_V + 100.0f / VOLT_PTS_PER_V, 100.0f));
  }
  p.smoke = (int)lroundf(PTS_SMOKE * effSmokePct(in) / 100.0f);
  p.flame = (int)lroundf(PTS_FLAME * effFlamePct(in) / 100.0f);
  if (in.oilValid) {

    p.oil = (int)lroundf(PTS_OIL - rampPoints((float)in.oilPct, (float)OIL_LOW_PERCENT, (float)OIL_OK_PERCENT, (float)PTS_OIL));
  }
  int sum = p.temp + p.current + p.voltage + p.smoke + p.flame + p.oil;
  p.base = sum < 0 ? 0 : (sum > 100 ? 100 : sum);
  return p;
}

struct RiskPct { int temp, current, voltage, smoke, flame; };
inline int rampPct(float x, float lo, float hi) { return (int)lroundf(rampPoints(x, lo, hi, 100.0f)); }
inline RiskPct scorePercent(const RiskInput& in) {
  RiskPct p;
  p.temp    = in.tempValid    ? rampPct(in.tempC, TEMP_WARN_C, TEMP_CRIT_C) : -1;
  p.current = in.currentValid ? rampPct(fabsf(in.currentA), CURRENT_WARN_A, CURRENT_CRIT_A) : -1;
  p.voltage = in.voltageValid ? rampPct(in.voltageV, VOLT_SAFE_MAX_V, VOLT_SAFE_MAX_V + 100.0f / VOLT_PTS_PER_V) : -1;
  p.smoke   = effSmokePct(in);
  p.flame   = effFlamePct(in);
  return p;
}

enum SensorState : uint8_t { SS_VALID = 0, SS_WARMING_UP = 1, SS_NOT_CONNECTED = 2, SS_INVALID_READING = 3, SS_CALIBRATION_REQUIRED = 4, SS_SENSOR_FAULT = 5 };
inline const char* sensorStateName(uint8_t s) {
  switch (s) {
    case SS_VALID: return "VALID";
    case SS_WARMING_UP: return "WARMING_UP";
    case SS_NOT_CONNECTED: return "NOT_CONNECTED";
    case SS_INVALID_READING: return "INVALID_READING";
    case SS_CALIBRATION_REQUIRED: return "CALIBRATION_REQUIRED";
    default: return "SENSOR_FAULT";
  }
}

struct SensorReadings {
  bool tempValid;    float tempC;
  bool currentValid; float currentA;
  bool voltageValid; float voltageV;
  bool smoke;        bool mq2Ready;
  bool flame;
  bool oilValid;     int oilPct;
  float mq2Mv;       float mq2BaseMv;
  int smokePct;      int flamePct;
  bool tempSeen, currentSeen, voltageSeen;
  uint8_t tempState, currentState, voltageState, smokeState, flameState, oilState;

  uint32_t sampledAt, tempAt;
  bool tempKnown;
  int rawVoltage, rawCurrent, rawOil, rawSmoke, rawFlame;
};
struct Decision {
  RiskResult risk{};
  bool allow=false, resetReady=false, changed=false, resetAccepted=false;
  unsigned missing=0;
  const char* phase="INITIALIZING";
};
inline unsigned faults(const SensorReadings& s,uint32_t now){
  return ((now-s.sampledAt>750)?63u:0u) |
    (HAS_TEMP_SENSOR && (!s.tempValid||!s.tempKnown||now-s.tempAt>2000||!isfinite(s.tempC))?1u:0u) |
    (HAS_CURRENT_SENSOR && (!s.currentValid||!isfinite(s.currentA))?2u:0u) |
    (HAS_VOLTAGE_SENSOR && (!s.voltageValid||!isfinite(s.voltageV))?4u:0u) |
    (!s.mq2Ready||s.smokeState!=SS_VALID?8u:0u) |
    (s.flameState!=SS_VALID?16u:0u) |
    (HAS_LEVEL_SENSOR && !s.oilValid?32u:0u);
}
inline RiskInput inputs(const SensorReadings& s,bool low){
  return {s.tempValid,s.tempC,s.currentValid,s.currentA,s.voltageValid,s.voltageV,
    s.smoke,s.flame,s.oilValid,s.oilPct,s.smokePct,s.flamePct,low};
}
// A single writer owns the state machine. Invalid inputs cannot clear a trip.
class Supervisor {
  HoldTimer hot,amps,smoke,heated,both,oil,stable,clear;
  bool locked=false,armed=false,warning=false,bootDone=false;
  uint32_t since=0;
  int trips=0;
  const char* cause="Restored trip";
 public:
  bool oilLow=false;
  void restore(uint32_t now){locked=true;since=now;trips=1;}
  Decision step(const SensorReadings& s,uint32_t now,bool hold=false,bool reset=false){
    Decision d; auto& r=d.risk;
    d.missing=faults(s,now);
    r.sensorFault=d.missing!=0;
    oilLow=oil.update(s.oilValid&&s.oilPct<OIL_LOW_PERCENT,now,OIL_LOW_HOLD_MS);
    auto in=inputs(s,oilLow);
    r.parts=scoreSensors(in);
    const bool highT=hot.update(in.tempValid&&in.tempC>=TEMP_CRIT_C,now,CRIT_TEMP_HOLD_MS);
    const bool highI=amps.update(in.currentValid&&fabsf(in.currentA)>=CURRENT_CRIT_A,now,CRIT_CURRENT_HOLD_MS);
    const bool smoky=smoke.update(in.smoke,now,CRIT_SMOKE_HOLD_MS);
    const bool smokeHeat=heated.update(in.smoke&&(!in.tempValid||in.tempC>=TEMP_WARN_C),now,CRIT_SMOKE_HEAT_HOLD_MS);
    bool sm=in.smoke||in.smokePct>=SIGNAL_MIN_PCT,fl=in.flame||in.flamePct>=SIGNAL_MIN_PCT;
    bool fire=both.update(sm&&fl,now,CRIT_SMOKE_FIRE_HOLD_MS);
    bool tw=in.tempValid&&in.tempC>=TEMP_WARN_C, iw=in.currentValid&&fabsf(in.currentA)>=CURRENT_WARN_A;
    bool vw=in.voltageValid&&in.voltageV>VOLT_SAFE_MAX_V;
    const char* danger=in.flame?"Flame":highI?"Overcurrent":highT?"Overtemperature":
      fire?"Smoke and flame":(smoky||smokeHeat)?"Smoke":r.parts.base>=EMERGENCY_ENTER?"Combined risk":nullptr;
    const char* warn=tw?"High temperature":iw?"High current":vw?"High voltage":sm?"Smoke signal":
      fl?"Flame signal":oilLow?"Low oil":nullptr;
    warning=warn||r.parts.base>=(warning?WARNING_EXIT:WARNING_ENTER);
    if(!bootDone&&now>=BOOT_SELF_CHECK_MS)bootDone=true;
    if(!locked&&(danger||(armed&&(r.sensorFault||hold)))){
      locked=true; cause=danger?danger:"Protection lost";since=now;++trips;d.changed=true;
    }
    bool healthy=!hold&&!r.sensorFault&&bootDone;
    const bool pendingOil=s.oilValid&&s.oilPct<OIL_LOW_PERCENT;
    bool recovered=clear.update(locked&&healthy&&!danger&&!warning&&!pendingOil,now,RECOVERY_MS);
    d.resetReady=locked&&recovered&&now-since>=TRIP_MIN_OPEN_MS;
    if(reset&&d.resetReady){locked=false;d.changed=true;d.resetAccepted=true;d.resetReady=false;clear.reset();}
    if(!healthy||locked){armed=false;stable.reset();}
    else if(!armed)armed=stable.update(!warning&&!pendingOil,now,trips?RELAY_REARM_AFTER_EMERGENCY_MS:RELAY_ARM_STABLE_MS);
    d.allow=armed;
    r.latched=locked;r.trips=trips;r.critical=locked||danger;
    r.resetWaitMs=locked&&!d.resetReady?(now-since<TRIP_MIN_OPEN_MS?TRIP_MIN_OPEN_MS-(now-since):1000):0;
    bool warm=s.smokeState==SS_WARMING_UP||s.flameState==SS_WARMING_UP;
    bool hard=(d.missing&39u)||((d.missing&8)&&s.smokeState!=SS_WARMING_UP)||((d.missing&16)&&s.flameState!=SS_WARMING_UP);
    d.phase=locked?(d.resetReady?"RESET_READY":"TRIP_LOCK"):hold?"HOLD":hard?"SENSOR_FAULT":pendingOil&&!oilLow?"OIL_CHECK":
      warm?"CALIBRATING":warning?"WARNING":!armed?"SELF_TEST":"MONITORING";
    r.status=locked?Status::EMERGENCY:(warning||!armed)?Status::WARNING:Status::SAFE;
    r.reason=danger?danger:locked?cause:hold?"Interlock":hard?"Sensor fault":warn?warn:pendingOil?"Checking oil level":warm?"Warming up":warning?"Elevated risk":!armed?"Self test":"OK";
    r.risk=r.parts.base;
    int floor=locked?FLOOR_CRITICAL_RISK:(warning||r.sensorFault)?WARNING_ENTER:0;
    if(r.risk<floor)r.risk=floor;
    return d;
  }
};
struct Incident {
  uint32_t id,at; int risk; bool tempValid; float tempC; const char* cause;
};
class Outbox {
  Incident q[8]{};unsigned head=0,count=0;
  uint32_t sent[SMS_MAX_PER_HOUR]{},attemptAt=0,token=0;
  unsigned n=0,attempts=0;
  bool busy=false;
  void pop(){head=(head+1)%8;--count;attempts=0;busy=false;}
 public:
  unsigned lost=0;
  bool push(Incident v){if(count==8){++lost;return false;}q[(head+count++)%8]=v;return true;}
  bool take(uint32_t now,Incident& v,uint32_t& tag){
    if(!count)return false;
    if(busy&&now-attemptAt>=SMS_INFLIGHT_TIMEOUT_MS)finish(token,false,now);
    if(!count||busy)return false;
    while(n&&now-sent[0]>=3600000UL){--n;memmove(sent,sent+1,n*sizeof(*sent));}
    if(n>=SMS_MAX_PER_HOUR)return false;
    if(attempts){uint32_t wait=SMS_RETRY_BASE_MS<<(attempts-1);if(wait>SMS_MIN_INTERVAL_MS)wait=SMS_MIN_INTERVAL_MS;if(now-attemptAt<wait)return false;}
    v=q[head];tag=++token;busy=true;++attempts;attemptAt=now;return true;
  }
  void finish(uint32_t tag,bool ok,uint32_t now){
    if(!busy||tag!=token)return;
    busy=false;
    if(ok){sent[n++]=now;pop();}
    else if(attempts>=SMS_MAX_ATTEMPTS){++lost;pop();}
  }
  const char* state()const{return busy?"IN_FLIGHT":count?(attempts?"BACKOFF":"PENDING"):"IDLE";}
};

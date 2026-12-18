#pragma once
#include "supervisor.h"
#include <stdint.h>
#include <math.h>

enum FlameWhy : uint8_t { FW_OK = 0, FW_LEARNING = 1, FW_NOISY = 2, FW_POLARITY = 3 };
enum FlameEvent : uint8_t { FE_NONE = 0, FE_BASELINE_READY = 1, FE_AO_UNUSABLE_NOISY = 2, FE_POLARITY_BAD = 4, FE_REBASED = 8,
                            FE_CRITICAL_ON = 16, FE_NEAR_ADC_CEILING = 32 };

struct FlameOut {
  int pct;
  bool critical;
  bool aoUsable;
  uint8_t events;
  float mean, base, dev, noise, enter;
  int reversals; float p2p;
  bool corroborated, flicker, rise;
  uint8_t why;
};

struct FlameTuning {
  float minDeltaMv = FLAME_MIN_DELTA_MV;
  float flickerSigmas = FLAME_FLICKER_SIGMAS;
  int minReversals = FLAME_MIN_REVERSALS;
  uint32_t confirmMs = FLAME_CONFIRM_MS;
  uint32_t rebaseMs = FLAME_REBASE_MS;
  bool requireDo = true;
  bool invert = !FLAME_AO_DROPS_WITH_FLAME;
  static constexpr float DELTA_MIN = 10, DELTA_MAX = 300, FLICKER_MIN = 2, FLICKER_MAX = 10;
  static constexpr int REV_MIN = 2, REV_MAX = 12;
  static constexpr uint32_t CONFIRM_MIN = 250, CONFIRM_MAX = 2000, REBASE_MIN = 3000, REBASE_MAX = 60000;
  bool valid() const {
    return isfinite(minDeltaMv) && minDeltaMv >= DELTA_MIN && minDeltaMv <= DELTA_MAX &&
           isfinite(flickerSigmas) && flickerSigmas >= FLICKER_MIN && flickerSigmas <= FLICKER_MAX &&
           minReversals >= REV_MIN && minReversals <= REV_MAX &&
           confirmMs >= CONFIRM_MIN && confirmMs <= CONFIRM_MAX && rebaseMs >= REBASE_MIN && rebaseMs <= REBASE_MAX;
  }
  void clampAll() {
    if (!isfinite(minDeltaMv)) minDeltaMv = FLAME_MIN_DELTA_MV;
    if (!isfinite(flickerSigmas)) flickerSigmas = FLAME_FLICKER_SIGMAS;
    if (minDeltaMv < DELTA_MIN) minDeltaMv = DELTA_MIN;
    if (minDeltaMv > DELTA_MAX) minDeltaMv = DELTA_MAX;
    if (flickerSigmas < FLICKER_MIN) flickerSigmas = FLICKER_MIN;
    if (flickerSigmas > FLICKER_MAX) flickerSigmas = FLICKER_MAX;
    if (minReversals < REV_MIN) minReversals = REV_MIN;
    if (minReversals > REV_MAX) minReversals = REV_MAX;
    if (confirmMs < CONFIRM_MIN) confirmMs = CONFIRM_MIN;
    if (confirmMs > CONFIRM_MAX) confirmMs = CONFIRM_MAX;
    if (rebaseMs < REBASE_MIN) rebaseMs = REBASE_MIN;
    if (rebaseMs > REBASE_MAX) rebaseMs = REBASE_MAX;
  }
};

class FlameDetector {
 public:
  FlameTuning tune;
  void relearn() {
    lastEval_=0;idx_=count_=didx_=dcount_=0; baseReady_ = false; dead_ = false; polarityBad_ = false; active_ = false; sticky_ = false;
    initStart_ = 0; initQuietSince_ = 0; initSum_ = 0; initSd_ = 0; initN_ = 0;
    confirmMs_ = 0; belowMs_ = 0; uncorrMs_ = 0; flickerHits_ = 0; histN_ = 0;
    doMs_ = 0; riseActive_ = false; polEvents_ = 0; polEpisode_ = false; polBadActive_ = false;
  }
  bool learned() const { return baseReady_; }
  bool confirmed() const { return sticky_; }

  static constexpr int N = 64;

  void feed(float mv) {
    buf_[idx_] = mv;
    idx_ = (idx_ + 1) % N;
    if (count_ < N) count_++;
  }

  void feedDo(bool raw) {
    dbuf_[didx_] = raw ? 1 : 0;
    didx_ = (didx_ + 1) % N;
    if (dcount_ < N) dcount_++;
  }

  FlameOut evaluate(uint32_t now, bool doOn) {
    FlameOut o = {};
    o.noise = noise_; o.base = base_;

    uint32_t dt=lastEval_?now-lastEval_:0;lastEval_=now;
    if(dt>500){dt=0;confirmMs_=belowMs_=doMs_=0;}
    if (count_ < N / 2) { o.aoUsable = false; o.why = FW_LEARNING; return o; }

    float mean = 0, mn = buf_[0], mx = buf_[0];
    for (int i = 0; i < count_; i++) { float v = buf_[i]; mean += v; if (v < mn) mn = v; if (v > mx) mx = v; }
    mean /= count_;
    float var = 0;
    for (int i = 0; i < count_; i++) { float d = buf_[i] - mean; var += d * d; }
    const float sd = sqrtf(var / count_);
    o.mean = mean; o.p2p = mx - mn;

    if (!baseReady_) {
      if (initStart_ == 0) initStart_ = now ? now : 1;
      if (doOn) { initQuietSince_ = 0; initSum_ = initSd_ = 0; initN_ = 0; }
      else if (sd > FLAME_INIT_MAX_SIGMA_MV) { initQuietSince_ = 0; }
      else { if (initQuietSince_ == 0) initQuietSince_ = now ? now : 1; initSum_ += mean; initSd_ += sd; initN_++; }
      if (initQuietSince_ != 0 && (uint32_t)(now - initQuietSince_) >= FLAME_INIT_MS && initN_ > 0) {
        base_ = initSum_ / initN_;
        noise_ = fmaxf(FLAME_NOISE_FLOOR_MV, initSd_ / initN_);
        baseReady_ = true; o.events |= FE_BASELINE_READY;
        if (base_ > 3050.0f) o.events |= FE_NEAR_ADC_CEILING;
      } else {
        if (initQuietSince_ == 0) { initSum_ = initSd_ = 0; initN_ = 0; }
        if ((uint32_t)(now - initStart_) >= FLAME_INIT_GIVEUP_MS && sd > FLAME_INIT_MAX_SIGMA_MV) {
          if (!dead_) o.events |= FE_AO_UNUSABLE_NOISY;
          if (!dead_) deadSince_ = now;
          dead_ = true;
        }
      }
      o.aoUsable = false; o.why = dead_ ? FW_NOISY : FW_LEARNING; o.mean = mean; o.base = base_; o.noise = noise_;
      return o;
    }
    if (dead_ && (uint32_t)(now - deadSince_) >= 20000) { relearn(); o.aoUsable = false; o.why = FW_LEARNING; return o; }
    if (polBadActive_ && (int32_t)(now - polBadUntil_) >= 0) { polBadActive_ = false; polEvents_ = 0; }
    if (dead_ || polBadActive_) { o.aoUsable = false; o.why = dead_ ? FW_NOISY : FW_POLARITY; o.mean = mean; o.base = base_; return o; }

    const float sgn = tune.invert ? -1.0f : 1.0f;
    const float dev = sgn * (base_ - mean);
    const float enterBase = fmaxf(tune.minDeltaMv, FLAME_ENTER_SIGMAS * noise_);
    const float enter = doOn ? fmaxf(4.0f * noise_, FLAME_DO_ENTER_RATIO * tune.minDeltaMv) : enterBase;
    const float exitT = enter * FLAME_EXIT_RATIO;
    const float holdT = sticky_ ? 0.3f * enterBase : exitT;
    if (!active_ && dev >= enter) active_ = true;
    else if (active_ && dev < holdT && !(sticky_ && doOn)) active_ = false;
    if (!sticky_ && ((!active_ && fabsf(dev) < enterBase))) noise_ += 0.1f * (fmaxf(FLAME_NOISE_FLOOR_MV, sd) - noise_);

    if (doOn) { doMs_ += dt; } else { doMs_ = 0; }
    if (!doOn) polEpisode_ = false;
    if (doOn && doMs_ >= 1500 && !polEpisode_ && dev <= -fmaxf(4.0f * noise_, 0.5f * tune.minDeltaMv)) {
      polEpisode_ = true;
      if (++polEvents_ >= 2) {
        polBadActive_ = true; polBadUntil_ = now + 120000; o.events |= FE_POLARITY_BAD;
        active_ = false; sticky_ = false; confirmMs_ = 0; histN_ = 0;
        o.aoUsable = false; o.why = FW_POLARITY; return o;
      }
    }

    constexpr int H = FLAME_RISE_WINDOW_MS / SENSOR_CYCLE_MS;
    float oldest = dev;
    for (int i = 0; i < H; i++) if (devHist_[i] < oldest) oldest = devHist_[i];
    const bool rapid = histN_ >= H && dev >= enter && (dev - oldest) >= FLAME_RISE_FRAC * enter;
    for (int i = H - 1; i > 0; i--) devHist_[i] = devHist_[i - 1];
    devHist_[0] = dev; if (histN_ < H) histN_++;
    if (rapid) { riseActive_ = true; riseUntil_ = now + FLAME_CORROB_HOLD_MS; }
    if (riseActive_ && (int32_t)(now - riseUntil_) >= 0) riseActive_ = false;
    const bool riseRecent = riseActive_;

    const float h = fmaxf(tune.flickerSigmas * noise_, FLAME_FLICKER_FRAC_PER_SIGMA * tune.flickerSigmas * (dev > 0 ? dev : 0));
    int rev = 0; int state = 0;
    for (int k = 0; k < count_; k++) {
      const float v = buf_[(idx_ + (N - count_) + k) % N] - mean;
      if (v > h * 0.5f) { if (state == -1) rev++; state = 1; }
      else if (v < -h * 0.5f) { if (state == 1) rev++; state = -1; }
    }
    int doTrans = 0;
    for (int k = 1; k < dcount_; k++) {
      const int a = dbuf_[(didx_ + (N - dcount_) + k - 1) % N], b = dbuf_[(didx_ + (N - dcount_) + k) % N];
      if (a != b) doTrans++;
    }
    const bool doChatter = doTrans >= FLAME_DO_MIN_TRANSITIONS && doTrans <= FLAME_DO_MAX_TRANSITIONS;
    const bool flickerNow = active_ && rev >= tune.minReversals && rev <= FLAME_MAX_REVERSALS;
    if (flickerNow) { if (flickerHits_ < 100) flickerHits_++; } else flickerHits_ = 0;
    const bool flickerSustained = flickerHits_ >= FLAME_FLICKER_CYCLES;
    o.reversals = rev;

    const bool corroborated = sticky_ || (flickerSustained && (!tune.requireDo || doOn || doChatter));
    const bool weakEvidence = flickerSustained;

    const float fullDelta = fmaxf(1.0f, fabsf(base_) * FLAME_FULL_FRACTION);
    int pctRaw = (int)lroundf(dev / fullDelta * 100.0f);
    if (pctRaw < 0) pctRaw = 0;
    if (pctRaw > 100) pctRaw = 100;

    const bool strong = active_;
    if (strong && corroborated) confirmMs_ += dt; else if (!sticky_) confirmMs_ = 0;
    bool critical = sticky_ || confirmMs_ >= tune.confirmMs;
    if (critical && !sticky_) { sticky_ = true; o.events |= FE_CRITICAL_ON; }
    if (sticky_) {
      if (active_) belowMs_ = 0; else { belowMs_ += dt; if (belowMs_ >= FLAME_RELEASE_MS) { sticky_ = false; confirmMs_ = 0; critical = false; belowMs_ = 0; } }
    }

    if (!active_ && !riseRecent && !sticky_ && !flickerSustained && sd < 3.0f * noise_ + 1.0f) base_ += FLAME_BASELINE_ALPHA * (mean - base_);

    if(active_&&!corroborated&&!flickerSustained){
      if(uncorrMs_<tune.rebaseMs)uncorrMs_+=dt;
    }else uncorrMs_=0;

    int pct;
    if (!active_) pct = 0;
    else if (!corroborated && weakEvidence) pct = pctRaw < SIGNAL_MIN_PCT ? SIGNAL_MIN_PCT : (pctRaw < FLAME_CRIT_PCT ? pctRaw : FLAME_CRIT_PCT - 1);
    else if (!corroborated) pct = pctRaw < SIGNAL_MIN_PCT ? pctRaw : SIGNAL_MIN_PCT - 1;
    else if (!critical) pct = pctRaw < SIGNAL_MIN_PCT ? SIGNAL_MIN_PCT : (pctRaw < FLAME_CRIT_PCT ? pctRaw : FLAME_CRIT_PCT - 1);
    else pct = pctRaw < FLAME_CRIT_PCT ? FLAME_CRIT_PCT : pctRaw;


    if(active_&&!corroborated&&uncorrMs_>=tune.rebaseMs&&pct<SIGNAL_MIN_PCT)pct=SIGNAL_MIN_PCT;
    o.pct = pct; o.critical = critical; o.aoUsable = true;
    o.base = base_; o.dev = dev; o.noise = noise_; o.enter = enter;
    o.corroborated = corroborated; o.flicker = flickerSustained; o.rise = riseRecent; o.why = FW_OK;
    return o;
  }

  bool baselineReady() const { return baseReady_; }
  bool doChatterNow() const {
    int tr = 0;
    for (int k = 1; k < dcount_; k++) {
      const int a = dbuf_[(didx_ + (N - dcount_) + k - 1) % N], b = dbuf_[(didx_ + (N - dcount_) + k) % N];
      if (a != b) tr++;
    }
    return tr >= FLAME_DO_MIN_TRANSITIONS && tr <= FLAME_DO_MAX_TRANSITIONS;
  }

 private:
  uint32_t lastEval_=0;
  float buf_[N] = {};
  int idx_ = 0, count_ = 0;
  int flickerHits_ = 0;
  uint8_t dbuf_[N] = {}; int didx_ = 0, dcount_ = 0;
  bool baseReady_ = false, dead_ = false, polarityBad_ = false, active_ = false, sticky_ = false;
  bool riseActive_ = false, polEpisode_ = false, polBadActive_ = false; int polEvents_ = 0; uint32_t polBadUntil_ = 0;
  float base_ = 0, noise_ = FLAME_NOISE_FLOOR_MV;
  uint32_t deadSince_ = 0, initStart_ = 0, initQuietSince_ = 0; float initSum_ = 0, initSd_ = 0; int initN_ = 0;
  float devHist_[FLAME_RISE_WINDOW_MS / SENSOR_CYCLE_MS] = {}; int histN_ = 0;
  uint32_t riseUntil_ = 0, doMs_ = 0, confirmMs_ = 0, belowMs_ = 0, uncorrMs_ = 0;
};


#ifndef HOST_TEST
#include <Arduino.h>
#include <OneWire.h>
#include <DallasTemperature.h>
#endif
class SensorHub {
 public:
  SensorHub()
      : ds_(&oneWire_), tempFilter_(INVALID_AFTER_BAD_CYCLES / 2, VALID_AFTER_GOOD_CYCLES),
        currentFilter_(INVALID_AFTER_BAD_CYCLES, VALID_AFTER_GOOD_CYCLES),
        voltageFilter_(INVALID_AFTER_BAD_CYCLES, VALID_AFTER_GOOD_CYCLES), levelFilter_(INVALID_AFTER_BAD_CYCLES, VALID_AFTER_GOOD_CYCLES) {}

  void begin() {
    analogReadResolution(12);
    analogSetAttenuation(ADC_11db);

    pinMode(PIN_FLAME_DO, FLAME_ACTIVE_LOW ? INPUT_PULLUP : INPUT_PULLDOWN);

    ds_.begin();
    ds_.setResolution(10);
    ds_.setWaitForConversion(true);
    ds_.requestTemperatures();
    float t = ds_.getTempCByIndex(0);
    bool ok = tempPlausible(t);
    tempFilter_.prime(ok);

    freshT_=ok; r_=SensorReadings{};
    if(ok){r_.tempKnown=true;r_.tempAt=millis();}
    if (ok) { tempAvg_.push(t);  }
    ds_.setWaitForConversion(false);

    double zs = 0, zq = 0;
    for (int i = 0; i < 200; i++) { const double v = readAvgMv(PIN_ACS712, 4); zs += v; zq += v * v; delay(2); }
    zeroAdcMv_ = (float)(zs / 200.0);
    const double zvar = zq / 200.0 - (zs / 200.0) * (zs / 200.0);
    zeroSdMv_ = zvar > 0 ? (float)sqrt(zvar) : 0.0f;
    zeroOk_ = (zeroAdcMv_ >= ACS_ZERO_MIN_MV && zeroAdcMv_ <= ACS_ZERO_MAX_MV) && (!ACS_ZERO_CHECK_NOISE || zeroSdMv_ <= ACS_ZERO_MAX_SD_MV);
    if (!zeroOk_) Serial.printf("ACS712: zero calibration REJECTED (mean %.0f mV, sd %.1f mV) -> current unavailable. Check no-load condition before retry.\n", zeroAdcMv_, zeroSdMv_);
    currentFilter_.prime(zeroOk_);

    float vMv = readAvgMv(PIN_VOLTAGE, ADC_SAMPLES_PER_CYCLE);
    voltageFilter_.prime(vMv <= VOLT_ADC_MAX_MV);
    levelFilter_.prime(true);

    mq2Start_ = millis();
    bootMs_ = mq2Start_;
  }

  // Explicit retry only after rejected boot calibration. One point per loop.
  void retryZero(){
    if(zeroOk_||collecting_)return;
    collecting_=true;nZero_=0;sumZero_=sqZero_=0;
  }
  void advanceZero(){
    if(!collecting_)return;
    double v=readAvgMv(PIN_ACS712,4);
    sumZero_+=v;sqZero_+=v*v;
    if(++nZero_<200)return;
    collecting_=false;
    double mean=sumZero_/200.0;
    zeroAdcMv_=mean;
    zeroSdMv_=sqrt(fmax(0.0,sqZero_/200.0-mean*mean));
    zeroOk_=mean>=ACS_ZERO_MIN_MV&&mean<=ACS_ZERO_MAX_MV&&zeroSdMv_<=ACS_ZERO_MAX_SD_MV;
    currentAvg_.reset();currentFilter_.prime(zeroOk_);
  }
  void fastFlameSample() {
    if (!HAS_FLAME_ANALOG) return;
    const uint32_t us = micros();
    float sum = 0;
    for (int i = 0; i < FLAME_OVERSAMPLE; i++) sum += (float)analogReadMilliVolts(PIN_FLAME_AO);
    flameDet_.feed(sum / FLAME_OVERSAMPLE);
    flameDet_.feedDo(flameDoActive());
    if (lastFeedUs_ != 0) {
      const float dt = (float)(uint32_t)(us - lastFeedUs_);
      if (dt > 0 && dt < 200000.0f) feedPeriodUs_ += 0.05f * (dt - feedPeriodUs_);
    }
    lastFeedUs_ = us ? us : 1;
  }
  int flameRateHz() const { return feedPeriodUs_ > 1.0f ? (int)(1000000.0f / feedPeriodUs_ + 0.5f) : 0; }
  bool flameDo() const { return flameDiagDo_; }
  bool flameLearned() const { return flameDet_.learned(); }
  int acsZeroMv() const { return (int)zeroAdcMv_; }
  int acsSdMv() const { return (int)zeroSdMv_; }
  int acsNowMv() const { return (int)acsMv_; }
  bool acsZeroOk() const { return zeroOk_; }

  bool flameConfirmed() const { return flameDet_.confirmed(); }

  FlameTuning& flameTuning() { return flameDet_.tune; }
  void flameRelearn() { flameDet_.relearn(); }
  FlameOut flameDiag() const { return flameDiag_; }
  bool flameDiagDo() const { return flameDiagDo_; }

  void pollTemperature(uint32_t now) {
    if (!tempPending_) {
      if ((uint32_t)(now - tempLastRequest_) >= TEMP_REQUEST_EVERY_MS) {
        ds_.requestTemperatures();
        tempPending_ = true;
        tempRequestedAt_ = now;
      }
    } else if ((uint32_t)(now - tempRequestedAt_) >= TEMP_CONVERSION_MS) {
      float t = ds_.getTempCByIndex(0);
      tempPending_ = false;
      tempLastRequest_ = now;
      bool ok = tempPlausible(t);


      freshT_=ok;
      if(ok){r_.tempKnown=true;r_.tempAt=now;tempAvg_.reset();}
      if (ok) { tempAvg_.push(t);  }
      tempFilter_.update(ok);
      if (!tempFilter_.valid()) tempAvg_.reset();
    }
  }

  const SensorReadings& sample(uint32_t now) {


    r_.sampledAt=now;
    r_.tempValid=HAS_TEMP_SENSOR&&freshT_&&tempFilter_.valid()&&tempAvg_.hasData()&&now-r_.tempAt<=2000;
    r_.tempC = tempAvg_.value();
    if (r_.tempValid) seenT_ = true;
    r_.tempSeen = seenT_;
    r_.tempState = r_.tempValid ? SS_VALID : (seenT_ ? SS_SENSOR_FAULT : SS_NOT_CONNECTED);

    float adcMv = readAvgMv(PIN_ACS712, ADC_SAMPLES_PER_CYCLE);
    acsMv_ = adcMv;

    r_.rawCurrent=(int)adcMv;
    bool curOk=zeroOk_&&adcMv>=ACS_ADC_MIN_MV&&adcMv<ACS_ADC_MAX_MV;
    if(!curOk)currentAvg_.reset();
    if (curOk) {
      float amps = ACS_CAL_FACTOR * fabsf((adcMv - zeroAdcMv_) / (ACS_MV_PER_A * ACS_DIVIDER_FACTOR));
      currentAvg_.push(amps);
    }
    currentFilter_.update(curOk);
    if (!currentFilter_.valid()) currentAvg_.reset();
    float a = currentAvg_.median();
    r_.currentA = (a < ACS_DEADBAND_A) ? 0.0f : a;

    r_.currentValid=HAS_CURRENT_SENSOR&&curOk&&currentFilter_.valid()&&currentAvg_.hasData();
    if (r_.currentValid) seenC_ = true;
    r_.currentSeen = seenC_;
    r_.currentState = r_.currentValid ? SS_VALID
                    : (!zeroOk_ ? (ACS_ZERO_CHECK_NOISE && zeroSdMv_ > ACS_ZERO_MAX_SD_MV ? SS_NOT_CONNECTED : SS_CALIBRATION_REQUIRED)
                                : (seenC_ ? SS_SENSOR_FAULT : SS_NOT_CONNECTED));

    float vMv = readAvgMv(PIN_VOLTAGE, ADC_SAMPLES_PER_CYCLE);

    r_.rawVoltage=(int)vMv;
    bool vOk=vMv>=ADC_DEADBAND_MV&&vMv<VOLT_ADC_MAX_MV;
    if (!vOk) voltAvg_.reset();
    if (vOk) voltAvg_.push(vMv / 1000.0f * VOLT_MODULE_RATIO * VOLT_CAL_FACTOR);
    const bool vStable = voltAvg_.count() < 6 || voltAvg_.spread() <= VOLT_MAX_SPREAD_V || voltAvg_.value() > VOLT_SAFE_MAX_V;
    voltageFilter_.update(vOk && vStable);
    r_.voltageV = voltAvg_.value();

    r_.voltageValid=HAS_VOLTAGE_SENSOR&&vOk&&vStable&&voltageFilter_.valid()&&voltAvg_.hasData();
    if (r_.voltageValid) seenV_ = true;
    r_.voltageSeen = seenV_;
    r_.voltageState = r_.voltageValid ? SS_VALID : (seenV_ ? SS_SENSOR_FAULT : SS_NOT_CONNECTED);

    const float mqRaw = readAvgMv(PIN_MQ2_AO, ADC_SAMPLES_PER_CYCLE);

    r_.rawSmoke=(int)mqRaw;
    bool mqOk=mqRaw>=MQ2_MIN_VALID_MV&&mqRaw<MQ2_ADC_CEILING_MV;
    if(!mqOk){mq2Ready_=false;mq2Start_=now;mq2Stab_.reset();mq2Avg_.reset();smokeLatched_=false;}
    if (mqOk) { mq2Seen_ = true; mq2Bad_ = 0; if (mq2Good_ < 255) mq2Good_++; }
    else { mq2Good_ = 0; if (mq2Bad_ < 255) mq2Bad_++; }
    if (!mq2Fault_ && mq2Bad_ >= MQ2_FAIL_CYCLES) {
      mq2Fault_ = true; mq2Ready_ = false; smokeLatched_ = false; mq2EnterN_ = 0; mq2ExitN_ = 0; mq2Avg_.reset(); mq2Stab_.reset();
    }
    if (mq2Fault_ && mq2Good_ >= MQ2_RECOVER_CYCLES) {
      mq2Fault_ = false; mq2Start_ = now;
      mq2Avg_.reset(); mq2Stab_.reset();
    }
    float mqAvg = mqRaw;
    if (mq2Fault_) {
      r_.smoke = false;
    } else {
      mq2Avg_.push(mqRaw); mq2Stab_.push(mqRaw);
      mqAvg = mq2Avg_.median();
      if (!mq2Ready_) {
        mq2Baseline_ = mqAvg;
        if ((uint32_t)(now - mq2Start_) >= MQ2_WARMUP_MS) {

          const bool stable = mq2Stab_.count() >= (size_t)MQ2_STABLE_CYCLES && mq2Stab_.spread() <= MQ2_WARMUP_MAX_SPREAD_MV;
          if (stable && mqAvg <= MQ2_MAX_BASELINE_MV) { mq2Ready_ = true; mq2EnterN_ = 0; mq2ExitN_ = 0; }
        }
        r_.smoke = false;
      } else {
        const float delta = mqAvg - mq2Baseline_;
        if (!smokeLatched_) {
          if (delta >= MQ2_DELTA_ENTER_MV) { if (++mq2EnterN_ >= MQ2_CONFIRM_CYCLES) { smokeLatched_ = true; mq2ExitN_ = 0; } }
          else mq2EnterN_ = 0;
        } else {
          if (delta <= MQ2_DELTA_EXIT_MV) { if (++mq2ExitN_ >= MQ2_EXIT_CYCLES) { smokeLatched_ = false; mq2EnterN_ = 0; mq2ExitN_ = 0; } }
          else mq2ExitN_ = 0;
        }
        if (!smokeLatched_ && delta < MQ2_DELTA_ENTER_MV * 0.5f) mq2Baseline_ += (mqAvg - mq2Baseline_) * MQ2_BASELINE_ALPHA;
        r_.smoke = smokeLatched_;
      }
    }
    r_.mq2Mv = mqAvg; r_.mq2BaseMv = mq2Baseline_;
    {
      int sp = 0;
      if (mq2Ready_ && !mq2Fault_) {
        const float d = mqAvg - mq2Baseline_;
        sp = (int)lroundf((d - MQ2_NOISE_MV) / (float)(MQ2_FULL_DELTA_MV - MQ2_NOISE_MV) * 100.0f);
        if (sp < 0) sp = 0;
        if (sp > 100) sp = 100;
        if (smokeLatched_ && sp < 1) sp = 1;
      }
      r_.smokePct = sp;
    }
    r_.mq2Ready = mq2Ready_ && !mq2Fault_;
    r_.smokeState = mq2Fault_ ? (mq2Seen_ ? SS_SENSOR_FAULT : SS_NOT_CONNECTED)
                  : (mq2Ready_ ? SS_VALID : (((uint32_t)(now - mq2Start_) >= MQ2_WARMUP_GIVEUP_MS) ? SS_CALIBRATION_REQUIRED : SS_WARMING_UP));

    if(!mqOk){r_.mq2Ready=false;r_.smokeState=SS_INVALID_READING;}
    uint32_t elapsed=lastSample_?now-lastSample_:0;lastSample_=now;
    if(elapsed>500){flameDoAccMs_=0;elapsed=0;}
    const bool raw=flameDoActive();
    if(raw){if(flameCount_<100)++flameCount_;}else flameCount_=0;
    const bool flameDo = flameCount_ >= FLAME_DEBOUNCE_CYCLES;
    FlameOut fo = {};
    if (HAS_FLAME_ANALOG) {
      fo = flameDet_.evaluate(now, flameDo);

      if (fo.aoUsable && (fo.base < FLAME_AO_MIN_BASE_MV || fo.base>=VOLT_ADC_MAX_MV)) { fo.aoUsable = false; fo.critical = false; fo.pct = 0; fo.why = FW_NOISY; }
      flameLog(fo, flameDo);
      flameDiag_ = fo; flameDiagDo_ = flameDo;
    }
    const bool aoUsable = HAS_FLAME_ANALOG && fo.aoUsable;
    if (flameDo) { flameDoAccMs_ += elapsed; if (flameDoAccMs_ > FLAME_DO_ACC_CAP_MS) flameDoAccMs_ = FLAME_DO_ACC_CAP_MS; }
    else flameDoAccMs_ = flameDoAccMs_ > 2 * elapsed ? flameDoAccMs_ - 2 * elapsed : 0;
    const uint32_t needMs = aoUsable ? FLAME_DO_UNSUPPORTED_MS : FLAME_DO_ONLY_CONFIRM_MS;
    if (!flameDoConfirmed_ && (!aoUsable || FLAME_DO_OVERRIDES_AO) && flameDoAccMs_ >= needMs) {
      flameDoConfirmed_ = true;
      Serial.println(aoUsable ? "FLAME: DO persisted with AO not confirming -> CONFIRMED (DO override)" : "FLAME: DO-only fallback persisted -> CONFIRMED");
    }
    if (flameDoConfirmed_ && flameDoAccMs_ == 0) flameDoConfirmed_ = false;
    int fp = aoUsable ? fo.pct : 0;
    const int doPct = flameDoConfirmed_ ? 100 : (flameDo ? FLAME_DO_UNCONFIRMED_PCT : 0);
    if (doPct > fp) fp = doPct;
    r_.flamePct = fp;
    r_.flame = (aoUsable && fo.critical) || flameDoConfirmed_;

    r_.rawFlame=(int)fo.mean;
    r_.flameState=fo.why==FW_POLARITY?SS_CALIBRATION_REQUIRED:
      fo.why==FW_NOISY?SS_INVALID_READING:!aoUsable?SS_WARMING_UP:
      (fo.mean<FLAME_AO_MIN_BASE_MV||fo.mean>=VOLT_ADC_MAX_MV)?SS_INVALID_READING:SS_VALID;
    float lv = readAvgMv(PIN_LEVEL, ADC_SAMPLES_PER_CYCLE);

    r_.rawOil=(int)lv;
    const bool rangeOk=lv>=ADC_DEADBAND_MV&&lv<VOLT_ADC_MAX_MV;
    if(!rangeOk)levelAvg_.reset();
    else levelAvg_.push(lv);
    bool stable=rangeOk&&(levelAvg_.count()<6||levelAvg_.spread()<=LEVEL_MAX_SPREAD_MV);
    levelFilter_.update(stable);
    float span = (float)(LEVEL_FULL_MV - LEVEL_DRY_MV);
    float pct = (levelAvg_.value() - LEVEL_DRY_MV) / span * 100.0f;
    if (pct < 0) pct = 0;
    if (pct > 100) pct = 100;
    r_.oilPct = (int)lroundf(pct);

    if (levelFilter_.valid() && lv >= LEVEL_PRESENT_MIN_MV) levelSeen_ = true;

    r_.oilValid=HAS_LEVEL_SENSOR&&stable&&levelFilter_.valid()&&levelSeen_;
    r_.oilState = r_.oilValid ? SS_VALID : (!HAS_LEVEL_SENSOR || !levelSeen_ ? SS_NOT_CONNECTED : SS_SENSOR_FAULT);

    return r_;
  }

 private:


  uint32_t lastSample_=0;
  bool freshT_=false,collecting_=false;
  unsigned nZero_=0;double sumZero_=0,sqZero_=0;
  bool flameDoActive(){return digitalRead(PIN_FLAME_DO)==(FLAME_ACTIVE_LOW?LOW:HIGH);}
  void flameLog(const FlameOut& fo, bool doOn) {
    if (!FLAME_AO_CALIBRATED && !flameWarned_) {
      flameWarned_ = true;
      Serial.println("FLAME: AO NOT CALIBRATED - thresholds in settings.h are placeholders (docs/FLAME_AO_CALIBRATION.md)");
    }
    if (fo.events & FE_BASELINE_READY) Serial.printf("FLAME: ambient baseline learned: %.0f mV (noise %.1f mV)\n", fo.base, fo.noise);
    if (fo.events & FE_NEAR_ADC_CEILING) Serial.println("FLAME: baseline near the ADC ceiling (~3.1 V): power the module from 3.3 V and lower its gain if AO sits at the top");
    if (fo.events & FE_AO_UNUSABLE_NOISY) Serial.println("FLAME: AO is noisy/floating at boot -> AO NOT USED, falling back to DO-only (check the AO wire)");
    if (fo.events & FE_POLARITY_BAD) Serial.println("FLAME: DO fired but AO moved the other way -> AO NOT USED, DO-only. Try FLAME_AO_DROPS_WITH_FLAME = false");
    if (fo.events & FE_CRITICAL_ON) Serial.println("FLAME: CONFIRMED (strong + corroborated)");
    if (++flameStatN_ % 40 == 0)
      Serial.printf("FLAME mode=%s ao=%.0f base=%.0f dev=%.0f DO=%d rev=%d pct=%d\n",
                    fo.aoUsable ? "AO+DO" : (fo.why == FW_NOISY ? "DO-only (AO noisy/not wired)" : fo.why == FW_POLARITY ? "DO-only (AO polarity)" : "learning baseline"),
                    fo.mean, fo.base, fo.dev, doOn, fo.reversals, fo.pct);
    if (FLAME_CALIBRATION_LOG && ++flameLogN_ % 4 == 0)
      Serial.printf("FLAMEcal ao=%.0f base=%.0f dev=%.0f enter=%.0f noise=%.1f p2p=%.0f rev=%d DO=%d rise=%d flick=%d corr=%d pct=%d crit=%d usable=%d\n",
                    fo.mean, fo.base, fo.dev, fo.enter, fo.noise, fo.p2p, fo.reversals, doOn, fo.rise, fo.flicker, fo.corroborated, fo.pct, fo.critical, fo.aoUsable);
  }
  static float readAvgMv(int pin, int samples) {
    uint32_t sum = 0;
    for (int i = 0; i < samples; i++) sum += analogReadMilliVolts(pin);
    return (float)sum / (float)samples;
  }
  static bool tempPlausible(float t) {
    if (t == DEVICE_DISCONNECTED_C) return false;
    if (isnan(t) || t < DS_MIN_C || t > DS_MAX_C) return false;
    if (t == 85.0f) return false;
    return true;
  }

  OneWire oneWire_{PIN_DS18B20};
  DallasTemperature ds_;
  ValidityFilter tempFilter_, currentFilter_, voltageFilter_, levelFilter_;
  MovingAverage<4> tempAvg_;
  MovingAverage<AVG_WINDOW_CYCLES> currentAvg_, voltAvg_, mq2Avg_, levelAvg_;
  FlameDetector flameDet_;

  uint32_t lastFeedUs_ = 0; float feedPeriodUs_ = 10000.0f;
  FlameOut flameDiag_ = {}; bool flameDiagDo_ = false;
  bool flameWarned_ = false; uint32_t flameLogN_ = 0, flameStatN_ = 0;
  bool tempPending_ = false;
  uint32_t tempRequestedAt_ = 0, tempLastRequest_ = 0;
  float zeroAdcMv_ = 0;
  bool zeroOk_ = false;
  uint32_t mq2Start_ = 0;
  bool mq2Ready_ = false, smokeLatched_ = false;
  float mq2Baseline_ = 0;
  int flameCount_ = 0;
  bool seenT_ = false, seenC_ = false, seenV_ = false;
  uint32_t bootMs_ = 0;
  float zeroSdMv_ = 0;
  float acsMv_ = 0;
  bool levelSeen_ = false;
  MovingAverage<MQ2_STABLE_CYCLES> mq2Stab_;
  bool mq2Fault_ = false, mq2Seen_ = false; uint8_t mq2Bad_ = 0, mq2Good_ = 0, mq2EnterN_ = 0, mq2ExitN_ = 0;
  uint32_t flameDoAccMs_ = 0; bool flameDoConfirmed_ = false;
  SensorReadings r_{};
};

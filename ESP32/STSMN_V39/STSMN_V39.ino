// Isolated low-voltage indicator demo only. Automatic relay output after recovery.

#include <Arduino.h>
#define WIFI_AP_SSID "STSMN-TR001"
#define WIFI_AP_PASSWORD ""
#define STSMN_API_TOKEN ""
#define ALERT_PHONE_NUMBER ""

enum class Status : uint8_t;
struct RiskInput;
struct RiskBreakdown;
struct RiskResult;
struct RiskPct;
struct SensorReadings;
struct Decision;

#include <Arduino.h>
#include <atomic>
#include <freertos/queue.h>

#include <WiFi.h>
#include <WebServer.h>
#include <esp_task_wdt.h>
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>
#include <freertos/semphr.h>
#include <esp_timer.h>
#include <esp_system.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <Preferences.h>

#include <stdint.h>
#define STSMN_DEVICE_ID "TR-001"
#define STSMN_FW_VERSION "1.8.0"
#define STSMN_BUILD "V39"

constexpr int WIFI_AP_CHANNEL = 6;
constexpr int WIFI_AP_MAX_CLIENTS = 3;

constexpr uint8_t WIFI_AP_IP[4] = {192, 168, 4, 1};
constexpr int HTTP_PORT = 80;

constexpr bool HAS_TEMP_SENSOR    = true;
constexpr bool HAS_CURRENT_SENSOR = true;

constexpr bool HAS_VOLTAGE_SENSOR = true;
constexpr bool HAS_LEVEL_SENSOR   = true;

constexpr bool HAS_FLAME_ANALOG   = true;

constexpr int PIN_DS18B20   = 4;
constexpr int PIN_ACS712    = 39;
constexpr int PIN_VOLTAGE   = 35;
constexpr int PIN_MQ2_AO    = 32;
constexpr int PIN_LEVEL     = 33;
constexpr int PIN_FLAME_DO  = 25;
constexpr int PIN_FLAME_AO  = 36;
constexpr int PIN_RELAY     = 21;
constexpr int PIN_LED_GREEN = 18;
constexpr int PIN_LED_YELLOW= 19;
constexpr int PIN_LED_RED   = 23;
constexpr int PIN_BUZZER    = 27;

#define ENABLE_BLE 0
#define BLE_DEVICE_NAME "STSMN-TR001"

#define BLE_SERVICE_UUID "6e400001-b5a3-f393-e0a9-e50e24dcca9e"
#define BLE_RX_UUID      "6e400002-b5a3-f393-e0a9-e50e24dcca9e"
#define BLE_TX_UUID      "6e400003-b5a3-f393-e0a9-e50e24dcca9e"

constexpr int PIN_GPS_RX = 16;
constexpr int PIN_GPS_TX = 17;
constexpr uint32_t GPS_BAUD = 9600;
constexpr uint32_t GPS_FIX_TIMEOUT_MS = 10000;

constexpr int PIN_SIM_RX = 13;
constexpr int PIN_SIM_TX = 14;
constexpr uint32_t SIM_BAUD = 9600;

constexpr uint32_t SMS_MIN_INTERVAL_MS = 120000;
constexpr uint32_t GSM_STATUS_EVERY_MS = 30000;
constexpr uint32_t COMM_TASK_STACK     = 8192;

constexpr bool RELAY_ACTIVE_LOW = true;

constexpr bool RELAY_OPEN_DRAIN_OFF = true;
constexpr int  RELAY_FLIP_PIN = 0;
constexpr uint32_t RELAY_FLIP_HOLD_MS = 3000;
constexpr bool FLAME_ACTIVE_LOW = true;
constexpr bool BUZZER_ACTIVE_HIGH = true;

constexpr uint32_t SENSOR_CYCLE_MS     = 250;
constexpr uint32_t TEMP_REQUEST_EVERY_MS = 1000;
constexpr uint32_t TEMP_CONVERSION_MS  = 800; // Allow 12-bit conversion after reconnection.
constexpr uint32_t BOOT_SELF_CHECK_MS  = 3000;
constexpr uint32_t MQ2_WARMUP_MS       = 60000;
constexpr uint32_t RECOVERY_MS         = 10000;

constexpr int ADC_SAMPLES_PER_CYCLE = 16;
constexpr float VOLT_MAX_SPREAD_V   = 1.0f;
constexpr float LEVEL_MAX_SPREAD_MV = 300.0f;
constexpr float ADC_DEADBAND_MV     = 80.0f;
constexpr int AVG_WINDOW_CYCLES     = 8;
constexpr uint8_t INVALID_AFTER_BAD_CYCLES = 8;
constexpr uint8_t VALID_AFTER_GOOD_CYCLES  = 4;
constexpr int FLAME_DEBOUNCE_CYCLES = 2;

constexpr float DS_MIN_C = -55.0f;
constexpr float DS_MAX_C = 125.0f;

constexpr int   ACS_MODULE_AMPS     = 30;
constexpr float ACS_MV_PER_A        = ACS_MODULE_AMPS == 30 ? 66.0f : (ACS_MODULE_AMPS == 20 ? 100.0f : 185.0f);
constexpr float ACS_CAL_FACTOR      = 5.0f/4.65f; // Ratiometric correction for measured module supply. Recheck if USB supply changes.
constexpr float ACS_DIVIDER_FACTOR  = 20020.0f/30020.0f;
constexpr int   ACS_ZERO_MIN_MV     = 1200;
constexpr int   ACS_ZERO_MAX_MV     = 2100;
constexpr int   ACS_ADC_MIN_MV      = 200;
constexpr int   ACS_ADC_MAX_MV      = 3000;
constexpr float ACS_DEADBAND_A      = 0.05f;

constexpr float VOLT_FULL_MIN_V    = 8.0f;
constexpr float VOLT_SAFE_MAX_V    = 9.0f;
constexpr float VOLT_HIGH_MARGIN_V = 0.2f;
constexpr float VOLT_HYST_V        = 0.1f;
constexpr float VOLT_PTS_PER_V     = 50.0f;
constexpr float VOLT_MODULE_RATIO = 5.0f;
constexpr float VOLT_CAL_FACTOR   = 0.85f;
constexpr int   VOLT_ADC_MAX_MV   = 3100;


constexpr int MQ2_DELTA_ENTER_MV = 120;
constexpr int MQ2_DELTA_EXIT_MV  = 60;

constexpr float MQ2_BASELINE_ALPHA = 0.002f;
constexpr int MQ2_NOISE_MV      = 30;
constexpr int MQ2_FULL_DELTA_MV = 450;

constexpr bool  FLAME_AO_CALIBRATED   = false;
constexpr bool  FLAME_AO_DROPS_WITH_FLAME = true;


constexpr int FLAME_OVERSAMPLE = 4;
constexpr float FLAME_FULL_FRACTION   = 0.5f;
constexpr float FLAME_MIN_DELTA_MV    = 80.0f;
constexpr float FLAME_DO_ENTER_RATIO  = 0.35f;
constexpr float FLAME_NOISE_FLOOR_MV  = 5.0f;
constexpr float FLAME_ENTER_SIGMAS    = 6.0f;
constexpr float FLAME_EXIT_RATIO      = 0.5f;
constexpr float FLAME_FLICKER_SIGMAS  = 7.0f;
constexpr float FLAME_FLICKER_FRAC_PER_SIGMA = 0.03f;
constexpr uint32_t FLAME_RELEASE_MS = 6000;
constexpr int   FLAME_DO_MIN_TRANSITIONS = 2;
constexpr int   FLAME_DO_MAX_TRANSITIONS = 20;
constexpr int   FLAME_MIN_REVERSALS   = 6;
constexpr int   FLAME_MAX_REVERSALS   = 28;
constexpr int   FLAME_FLICKER_CYCLES  = 3;
constexpr float FLAME_RISE_FRAC       = 0.5f;
constexpr uint32_t FLAME_RISE_WINDOW_MS = 1000;
constexpr uint32_t FLAME_CORROB_HOLD_MS = 3000;
constexpr uint32_t FLAME_CONFIRM_MS   = 1000;
constexpr uint32_t FLAME_INIT_MS      = 3000;
constexpr uint32_t FLAME_INIT_GIVEUP_MS = 15000;
constexpr float FLAME_INIT_MAX_SIGMA_MV = 40.0f;
constexpr float FLAME_BASELINE_ALPHA  = 0.004f;
constexpr uint32_t FLAME_REBASE_MS    = 20000;
constexpr bool FLAME_DO_CALIBRATED = false;
constexpr bool LEVEL_CALIBRATED = false;
constexpr bool MQ2_CALIBRATED = false;
constexpr uint32_t TRIP_MIN_OPEN_MS = 10000;
constexpr uint32_t OIL_LOW_HOLD_MS = 10000;
constexpr int AUTH_FAIL_LIMIT = 5;
constexpr uint32_t AUTH_LOCKOUT_MS = 30000;
constexpr uint32_t GPS_SENTENCE_TTL_MS = 3000;
constexpr int SIM_FAILS_BEFORE_REINIT = 3;
constexpr int EVENT_LOG_SIZE = 16;
constexpr uint32_t BOOT_HOLD_MS = 15000;

constexpr bool  FLAME_CALIBRATION_LOG = false;
constexpr int FLAME_CRIT_PCT    = 70;
constexpr int SIGNAL_MIN_PCT    = 15;
constexpr int SMOKE_ALERT_PCT   = 61;
constexpr int SMOKE_CLEAR_PCT   = 55;
constexpr int FLAME_WARN_PCT    = 40;

constexpr int LEVEL_DRY_MV  = 0;
constexpr int LEVEL_FULL_MV = 1800;
constexpr int OIL_LOW_PERCENT = 30;
constexpr int OIL_OK_PERCENT  = 50;

constexpr int PTS_SMOKE = 50;
constexpr int PTS_FLAME = 35, PTS_TEMP = 15;
constexpr int PTS_CURRENT = 25, PTS_OIL = 18;
static_assert(PTS_FLAME + PTS_TEMP == PTS_SMOKE, "fire half (flame + temperature) must equal the smoke half");

constexpr float TEMP_WARN_C = 40.0f;
constexpr float TEMP_CRIT_C = 70.0f;
constexpr float CURRENT_WARN_A = 4.0f;
constexpr float CURRENT_CRIT_A = 6.0f;

constexpr int WARNING_ENTER   = 55;
constexpr int WARNING_EXIT    = 45;
constexpr int EMERGENCY_ENTER = 80;
constexpr int FLOOR_CRITICAL_RISK     = 90;

constexpr uint32_t RELAY_ARM_STABLE_MS     = 2000;
constexpr uint32_t RELAY_REARM_AFTER_EMERGENCY_MS = 3000;

constexpr uint32_t WDT_TIMEOUT_S            = 8;
constexpr uint32_t PROTECTION_TASK_STACK    = 10240;
constexpr uint32_t PROTECTION_LOOP_MS       = 10;

constexpr uint32_t CRIT_TEMP_HOLD_MS    = 3000;
constexpr uint32_t CRIT_CURRENT_HOLD_MS = 1500;
constexpr uint32_t CRIT_SMOKE_HEAT_HOLD_MS = 2000;
constexpr uint32_t CRIT_SMOKE_HOLD_MS      = 3000;

constexpr uint32_t FLAME_DO_ONLY_CONFIRM_MS  = 4000;
constexpr uint32_t FLAME_DO_UNSUPPORTED_MS   = 8000;
constexpr bool     FLAME_DO_OVERRIDES_AO     = true;
constexpr int      FLAME_DO_UNCONFIRMED_PCT  = 20;
constexpr uint32_t FLAME_DO_ACC_CAP_MS       = FLAME_DO_UNSUPPORTED_MS + 1500;
constexpr float    FLAME_AO_MIN_BASE_MV      = 100.0f;
constexpr uint32_t CRIT_SMOKE_FIRE_HOLD_MS   = 2000;
static_assert(FLAME_DO_UNCONFIRMED_PCT >= SIGNAL_MIN_PCT && FLAME_DO_UNCONFIRMED_PCT < FLAME_CRIT_PCT, "unconfirmed flame % must sit between warning and critical");

constexpr int      MQ2_MIN_VALID_MV          = 20;
constexpr int      MQ2_ADC_CEILING_MV        = 3100;
constexpr int      MQ2_MAX_BASELINE_MV       = MQ2_ADC_CEILING_MV - MQ2_DELTA_ENTER_MV - 100;
constexpr float    MQ2_WARMUP_MAX_SPREAD_MV  = 100.0f;
constexpr int      MQ2_STABLE_CYCLES         = 40;
constexpr uint32_t MQ2_WARMUP_GIVEUP_MS      = 240000;
constexpr uint8_t  MQ2_FAIL_CYCLES           = 8;
constexpr uint8_t  MQ2_RECOVER_CYCLES        = 4;
constexpr uint8_t  MQ2_CONFIRM_CYCLES        = 2;
constexpr uint8_t  MQ2_EXIT_CYCLES           = 4;
static_assert(MQ2_DELTA_EXIT_MV < MQ2_DELTA_ENTER_MV, "MQ-2 hysteresis: EXIT must be below ENTER");
static_assert(MQ2_NOISE_MV < MQ2_DELTA_EXIT_MV, "MQ-2 noise floor must be below the exit threshold");
static_assert(MQ2_FULL_DELTA_MV > MQ2_DELTA_ENTER_MV, "MQ-2 full-scale delta must exceed the enter threshold");
static_assert(MQ2_MAX_BASELINE_MV > 0, "MQ-2 baseline headroom must be positive");

constexpr float    ACS_MV_PER_AMP_ADC = ACS_MV_PER_A * ACS_DIVIDER_FACTOR / ACS_CAL_FACTOR;
// Demo signal-quality gate: 3 sigma of zero noise must stay below the warning level.
constexpr float ACS_ZERO_MAX_SD_MV = ACS_MV_PER_AMP_ADC;
constexpr int ACS_BATCH=64;
constexpr unsigned ACS_ZERO_BATCHES=16, ACS_SETTLE_BATCHES=100;
constexpr int      LEVEL_PRESENT_MIN_MV      = 150;

constexpr uint32_t SMS_RETRY_BASE_MS         = 20000;
constexpr int      SMS_MAX_ATTEMPTS          = 7;
constexpr uint32_t SMS_INFLIGHT_TIMEOUT_MS   = 150000;
constexpr int      SMS_MAX_PER_HOUR          = 10;
constexpr int      SMS_REG_WAIT_TRIES        = 6;
static_assert(SMS_MAX_ATTEMPTS >= 1 && SMS_MAX_PER_HOUR >= 1 && SMS_MAX_PER_HOUR <= 16, "SMS limits out of range");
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

enum class Status : uint8_t { SAFE = 0, WARNING = 1, EMERGENCY = 2, INVALID = 3 };

inline const char* statusName(Status s) {
  switch (s) {
    case Status::INVALID: return "INVALID";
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
  p.smoke = effSmokePct(in) >= SMOKE_ALERT_PCT ? (int)lroundf(PTS_SMOKE * effSmokePct(in) / 100.0f) : 0;
  p.flame = effFlamePct(in) >= FLAME_WARN_PCT ? (int)lroundf(PTS_FLAME * effFlamePct(in) / 100.0f) : 0;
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
  bool hasEstimate; float estimateA; float currentNoiseA; int currentCounts; const char* currentDetail;
  unsigned warmSeconds; float lastTempRaw;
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
  bool activeDanger=false, warningActive=false;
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
// Alarm follows live hazards. Output permission is evaluated separately.
class Supervisor {
  HoldTimer hot,amps,smoke,heated,both,oil,stable,clear;
  HoldTimer missingTimer;
  bool recovering=false,wasDanger=false,armed=false,warning=false,bootDone=false;
  uint32_t since=0;
  int trips=0;
 public:
  bool oilLow=false;
  Decision step(const SensorReadings& s,uint32_t now,bool hold=false){
    Decision d; auto& r=d.risk;
    d.missing=faults(s,now);
    r.sensorFault=d.missing!=0;
    oilLow=oil.update(s.oilValid&&s.oilPct<OIL_LOW_PERCENT,now,OIL_LOW_HOLD_MS);
    auto in=inputs(s,oilLow);
    if(d.missing&1)in.tempValid=false;
    if(d.missing&2)in.currentValid=false;
    if(d.missing&4)in.voltageValid=false;
    if(d.missing&8){in.smoke=false;in.smokePct=0;}
    if(d.missing&16){in.flamePct=0;if(now-s.sampledAt>750)in.flame=false;} // Independent confirmed digital flame still trips.
    if(d.missing&32)in.oilValid=false;
    r.parts=scoreSensors(in);
    const bool highT=hot.update(in.tempValid&&in.tempC>=TEMP_CRIT_C,now,CRIT_TEMP_HOLD_MS);
    const bool highI=amps.update(in.currentValid&&fabsf(in.currentA)>=CURRENT_CRIT_A,now,CRIT_CURRENT_HOLD_MS);
    const int smokePct=effSmokePct(in), flamePct=effFlamePct(in);
    const bool smoky=smoke.update(smokePct>=SMOKE_ALERT_PCT,now,CRIT_SMOKE_HOLD_MS);
    const bool smokeHeat=heated.update(smokePct>=SMOKE_ALERT_PCT&&in.tempValid&&in.tempC>=TEMP_WARN_C,now,CRIT_SMOKE_HEAT_HOLD_MS);
    const bool fire=both.update(smokePct>=SMOKE_ALERT_PCT&&flamePct>=70,now,CRIT_SMOKE_FIRE_HOLD_MS);
    const char* critical=(in.flame||flamePct>=70)?"Flame":highI?"Overcurrent":highT?"Overtemperature":
      fire?"Smoke and flame":(smoky||smokeHeat)?"Smoke":nullptr;
    const bool iw=in.currentValid&&fabsf(in.currentA)>=CURRENT_WARN_A;
    const bool smokeSignal=smokePct>=SMOKE_ALERT_PCT, flameSignal=flamePct>=FLAME_WARN_PCT;
    const bool heat=in.tempValid&&in.tempC>=(TEMP_WARN_C+TEMP_CRIT_C)*0.5f;
    const bool surge=in.voltageValid&&in.voltageV>VOLT_SAFE_MAX_V+VOLT_HIGH_MARGIN_V;
    const char* signal=iw?"High current":smokeSignal?"Smoke signal":flameSignal?"Flame signal":
       heat?"High temperature":surge?"High voltage":nullptr;
    r.risk=r.parts.base;
    if(signal&&r.risk<WARNING_ENTER)r.risk=WARNING_ENTER;
    if(critical&&r.risk<FLOOR_CRITICAL_RISK)r.risk=FLOOR_CRITICAL_RISK;
    const bool danger=critical||r.risk>=EMERGENCY_ENTER;
    warning=r.risk>=(warning?WARNING_EXIT:WARNING_ENTER);
    if(!bootDone&&now>=BOOT_SELF_CHECK_MS)bootDone=true;
    const bool healthy=!hold&&!r.sensorFault&&bootDone;
    const bool invalidLong=missingTimer.update(r.sensorFault,now,10000);
    if(danger){recovering=true;clear.reset();}
    if(recovering&&clear.update(!danger&&healthy&&r.risk<60,now,RECOVERY_MS)){
      recovering=false;clear.reset();
    }
    const bool active=danger||recovering;
    d.changed=active!=wasDanger;wasDanger=active;
    if(d.changed&&active){++trips;since=now;}
    if(active||hold||!bootDone||invalidLong||d.missing==63){armed=false;stable.reset();}
    if(!armed&&stable.update(healthy&&!active&&(!trips||!warning),now,
             trips?RELAY_REARM_AFTER_EMERGENCY_MS:RELAY_ARM_STABLE_MS)){
      armed=true;stable.reset();
    }
    d.allow=armed;d.activeDanger=active;d.warningActive=warning&&!active;
    r.latched=false;r.trips=trips;r.critical=active;r.resetWaitMs=0;
    const bool warm=s.smokeState==SS_WARMING_UP||s.flameState==SS_WARMING_UP||s.currentState==SS_WARMING_UP;
    r.status=active?Status::EMERGENCY:warning?Status::WARNING:(r.sensorFault||hold)?Status::INVALID:Status::SAFE;
    d.phase=danger?"TRIPPED":recovering?"RECOVERING":hold?"HOLD":warning?"WARNING":
      r.sensorFault?(warm?"CALIBRATING":"SENSOR_FAULT"):!armed?(trips?"RECOVERING":"SELF_TEST"):"MONITORING";
    r.reason=critical?critical:danger?"Combined risk":recovering?"Checking recovery":hold?"Interlock":
      warning?(signal?signal:"Elevated risk"):r.sensorFault?"Invalid":!armed?"Checking stability":"OK";
    return d;
  }
};
enum VoltState : uint8_t { VS_UNKNOWN = 0, VS_LOW = 1, VS_OK = 2, VS_HIGH = 3 };
inline const char* voltStateName(uint8_t v) {
  return v == VS_LOW ? "LOW" : v == VS_OK ? "OK" : v == VS_HIGH ? "HIGH" : "UNKNOWN";
}
inline uint8_t voltStateOf(bool valid, float v, uint8_t prev) {
  if (!valid) return VS_UNKNOWN;
  const float lo = prev == VS_LOW ? VOLT_FULL_MIN_V + VOLT_HYST_V : VOLT_FULL_MIN_V;
  const float hi = prev == VS_HIGH ? VOLT_SAFE_MAX_V + VOLT_HIGH_MARGIN_V - VOLT_HYST_V : VOLT_SAFE_MAX_V + VOLT_HIGH_MARGIN_V;
  return v < lo ? VS_LOW : v > hi ? VS_HIGH : VS_OK;
}
inline float voltDiffOf(uint8_t st, float v) {
  const float d = st == VS_LOW ? VOLT_FULL_MIN_V - v : st == VS_HIGH ? v - VOLT_SAFE_MAX_V : 0.0f;
  return d > 0 ? d : 0.0f;
}
inline int voltLevelPct(float v) {
  const int p = (int)lroundf(v / VOLT_FULL_MIN_V * 100.0f);
  return p < 0 ? 0 : (p > 100 ? 100 : p);
}
struct Incident {
  uint32_t id,at; int risk; bool tempValid; float tempC; const char* cause;
};
class Outbox {
  Incident q[8]{};unsigned head=0,count=0;
  uint32_t sent[SMS_MAX_PER_HOUR]{},attemptAt=0,token=0;
  unsigned n=0,attempts=0;uint32_t lastId=0,lastSent=0;bool sentAny=false;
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
    while(count&&now-q[head].at>=600000UL){++lost;pop();}
    if(!count||n>=SMS_MAX_PER_HOUR)return false;
    if(sentAny&&now-lastSent<(lastId==q[head].id?SMS_MIN_INTERVAL_MS:30000UL))return false;
    if(attempts){uint32_t wait=SMS_RETRY_BASE_MS<<(attempts-1);if(wait>SMS_MIN_INTERVAL_MS)wait=SMS_MIN_INTERVAL_MS;if(now-attemptAt<wait)return false;}
    v=q[head];tag=++token;busy=true;++attempts;attemptAt=now;return true;
  }
  void finish(uint32_t tag,bool ok,uint32_t now){
    if(!busy||tag!=token)return;
    busy=false;
    if(ok){lastSent=now;lastId=q[head].id;sentAny=true;sent[n++]=now;pop();}
    else if(attempts>=SMS_MAX_ATTEMPTS){++lost;pop();}
  }
  const char* state()const{return busy?"IN_FLIGHT":count?(attempts?"BACKOFF":"PENDING"):"IDLE";}
};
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
  bool steadyTrip = false;
  static constexpr float DELTA_MIN = 10, DELTA_MAX = 600, FLICKER_MIN = 2, FLICKER_MAX = 10;
  static constexpr int REV_MIN = 2, REV_MAX = 12;
  static constexpr uint32_t CONFIRM_MIN = 250, CONFIRM_MAX = 4000, REBASE_MIN = 3000, REBASE_MAX = 60000;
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

    if(!baseReady_ && (mean<FLAME_AO_MIN_BASE_MV || mean>=VOLT_ADC_MAX_MV)){
      // Saturated or disconnected input must never seed an ambient reference.
      initQuietSince_=0;initSum_=initSd_=0;initN_=0;
      o.aoUsable=false;o.why=FW_NOISY;return o;
    }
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
    analogSetPinAttenuation(PIN_ACS712, ADC_11db);

    pinMode(PIN_FLAME_DO, FLAME_ACTIVE_LOW ? INPUT_PULLUP : INPUT_PULLDOWN);

    ds_.begin();
    ds_.setResolution(10);
    ds_.setWaitForConversion(true);
    ds_.requestTemperatures();
    float t = ds_.getTempCByIndex(0);
    bool ok = tempPlausible(t);
    tempFilter_.prime(ok);

    freshT_=ok; r_=SensorReadings{}; r_.lastTempRaw=t;
    if(ok){r_.tempKnown=true;r_.tempAt=millis();}
    if (ok) { tempAvg_.push(t);  }
    ds_.setWaitForConversion(false);

    // Start with the relay inhibited. Never auto-zero a running motor.
    currentFilter_.prime(false);
    retryZero();

    float vMv = readAvgMv(PIN_VOLTAGE, ADC_SAMPLES_PER_CYCLE);
    voltageFilter_.prime(vMv <= VOLT_ADC_MAX_MV);
    levelFilter_.prime(true);

    mq2Start_ = millis();
    bootMs_ = mq2Start_;
  }

  // One bounded no-load calibration at startup, then explicit BOOT retry only.
  // Use the exact same ADC channel settling and block size as normal readings.
  void retryZero(){
    if(zeroOk_||collecting_)return;
    attempts_=0;badBlock_=false;railSeen_=false;block_.reset();
    collecting_=true;settle_=ACS_SETTLE_BATCHES;nZero_=0;meanZero_=m2Zero_=0;
    zeroIssue_="settling";currentAvg_.reset();currentFilter_.prime(false);
  }
  // Collect throughout the cycle, not just at the frame boundary.
  void advanceZero(){
    float v=readAvgMv(PIN_ACS712,ACS_BATCH);
    if(v<ACS_ADC_MIN_MV||v>=ACS_ADC_MAX_MV){railSeen_=true;if(collecting_&&!settle_)badBlock_=true;}
    block_.push(v);
    if(!collecting_){
      stamps_[nextStamp_]=millis();nextStamp_=(nextStamp_+1)%16;
      if(freshCount_<16)++freshCount_;
    }
    if(!collecting_)return;
    if(settle_){--settle_;block_.reset();railSeen_=false;return;}
    if(block_.count()<16)return;
    float filtered=block_.value();
    if(block_.spread()>160 || railSeen_)badBlock_=true;
    block_.reset();
    calibrationPoint(filtered);
  }
  void calibrationPoint(double v){
    if(!collecting_)return;

    zeroIssue_="zero sampling";

    const double delta=v-meanZero_;
    meanZero_+=delta/(++nZero_);
    m2Zero_+=delta*(v-meanZero_);
    if(nZero_<ACS_ZERO_BATCHES)return;
    collecting_=false;
    zeroAdcMv_=meanZero_;zeroSdMv_=sqrt(fmax(0.0,m2Zero_/nZero_));
    zeroIssue_=zeroAdcMv_<ACS_ZERO_MIN_MV?"zero low":
      zeroAdcMv_>ACS_ZERO_MAX_MV?"zero high":
      zeroSdMv_>ACS_ZERO_MAX_SD_MV?"zero noisy":nullptr;
    if(!zeroIssue_&&badBlock_)zeroIssue_="signal unstable";
    // Give a noisy startup up to two more windows to settle before accepting the final estimate.
    if(!zeroIssue_ && zeroSdMv_>8.0f && attempts_<2)zeroIssue_="zero retry";
    if(zeroIssue_&&++attempts_<3){
      nZero_=0;meanZero_=m2Zero_=0;badBlock_=false;railSeen_=false;
      collecting_=true;zeroIssue_="zero retry";return;
    }
    zeroOk_=zeroIssue_==nullptr;
    currentFilter_.prime(zeroOk_);
    Serial.printf("ACS712: %s mean=%.1fmV sd=%.2fmV\n",zeroOk_?"zero OK":zeroIssue_,zeroAdcMv_,zeroSdMv_);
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
  void setFlameTuning(const FlameTuning& t) { flameDet_.tune = t; }
  FlameOut flameDiag() const { return flameDiag_; }
  bool flameDiagDo() const { return flameDiagDo_; }

  void pollTemperature(uint32_t now) {
    if (!tempPending_) {
      if ((uint32_t)(now - tempLastRequest_) >= TEMP_REQUEST_EVERY_MS) {
        ds_.requestTemperatures();
        tempPending_ = true;
        tempRequestedAt_ = millis();
        tempLastRequest_ = now;
      }
    } else if ((uint32_t)(now - tempRequestedAt_) >= TEMP_CONVERSION_MS) {
      float t = ds_.getTempCByIndex(0);
      tempPending_ = false;
      r_.lastTempRaw=t;
      bool ok = tempPlausible(t);


      if(ok&&r_.tempKnown&&tempAvg_.hasData()&&fabsf(t-tempAvg_.value())>15.0f){
        if(!jumpPending_||fabsf(t-jumpValue_)>3.0f){jumpPending_=true;jumpValue_=t;freshT_=false;return;}
      }
      jumpPending_=false;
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

    // Require a fresh full block for each running measurement.
    // Keep the rolling 16 blocks across frames. Reject stale or repeated data.
    const bool complete=block_.count()==16 && freshCount_>0 && millis()-stamps_[nextStamp_]<=500;
    freshCount_=0;
    float adcMv=block_.hasData()?block_.value():readAvgMv(PIN_ACS712,ACS_BATCH);
    const bool unstable=block_.spread()>160;
    const bool clipped=railSeen_;railSeen_=false;

    // Independent raw ADC diagnostic. Counts are never substituted for calibrated mV.
    unsigned rawSum=0;
    for(int i=0;i<16;i++)rawSum+=analogRead(PIN_ACS712);
    r_.currentCounts=(rawSum+8)/16;
    acsMv_ = adcMv;

    r_.rawCurrent=(int)adcMv;
    bool curOk=zeroOk_&&complete&&!clipped&&!unstable&&adcMv>=ACS_ADC_MIN_MV&&adcMv<ACS_ADC_MAX_MV;
    if(!curOk)currentAvg_.reset();
    if (curOk) {
      float amps = (adcMv - zeroAdcMv_) / ACS_MV_PER_AMP_ADC;
      currentAvg_.push(amps);
    }
    currentFilter_.update(curOk);
    if (!currentFilter_.valid()) currentAvg_.reset();
    float a = fabsf(currentAvg_.median());
    r_.currentNoiseA=zeroSdMv_/ACS_MV_PER_AMP_ADC;
    r_.currentA = (a < ACS_DEADBAND_A) ? 0.0f : a;

    r_.currentValid=HAS_CURRENT_SENSOR&&curOk&&currentFilter_.valid()&&currentAvg_.hasData();
    // Noisy DC estimates are display-only, never protection inputs.
    r_.estimateA=fabsf((adcMv-zeroAdcMv_)/ACS_MV_PER_AMP_ADC);
    r_.hasEstimate=!r_.currentValid&&!collecting_&&complete&&!clipped&&
      zeroAdcMv_>=ACS_ZERO_MIN_MV&&zeroAdcMv_<=ACS_ZERO_MAX_MV&&
      adcMv>=ACS_ADC_MIN_MV&&adcMv<ACS_ADC_MAX_MV&&r_.estimateA<=ACS_MODULE_AMPS;
    if (r_.currentValid) seenC_ = true;
    r_.currentSeen = seenC_;
    const bool rail=adcMv<ACS_ADC_MIN_MV||adcMv>=ACS_ADC_MAX_MV;
    if(!r_.hasEstimate)r_.estimateA=0;
    r_.currentDetail=collecting_?zeroIssue_:rail?(adcMv<ACS_ADC_MIN_MV?"ADC low":"ADC high"):
      !zeroOk_?zeroIssue_:clipped?"ADC clipped":unstable?"unstable":!complete?"sample gap":r_.currentValid?"valid":"recovering";
    r_.currentState=r_.currentValid?SS_VALID:collecting_?SS_WARMING_UP:
      (rail||(zeroOk_&&(clipped||unstable||!complete)))?SS_INVALID_READING:!zeroOk_?SS_CALIBRATION_REQUIRED:SS_WARMING_UP;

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
      if (sp >= SMOKE_ALERT_PCT) smokeAlarm_ = true;
      else if (sp < SMOKE_CLEAR_PCT) smokeAlarm_ = false;
      r_.smoke = smokeAlarm_;
    }
    r_.mq2Ready = mq2Ready_ && !mq2Fault_;
    uint32_t elapsedMQ=now-mq2Start_;
    r_.warmSeconds=elapsedMQ<MQ2_WARMUP_MS?(MQ2_WARMUP_MS-elapsedMQ+999)/1000:0;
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
    const bool doOverride = FLAME_DO_OVERRIDES_AO && flameDet_.tune.steadyTrip;
    if (!flameDoConfirmed_ && (!aoUsable || doOverride) && flameDoAccMs_ >= needMs) {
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
  MovingAverage<16> block_;
  uint32_t stamps_[16]={};unsigned nextStamp_=0,freshCount_=0;
  bool badBlock_=false,railSeen_=false;unsigned attempts_=0;
  unsigned nZero_=0,settle_=0;double meanZero_=0,m2Zero_=0;
  const char* zeroIssue_="not calibrated";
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
    if(pin==PIN_ACS712) (void)analogReadMilliVolts(pin); // Discard first conversion after channel change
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
  bool tempPending_ = false, jumpPending_=false;float jumpValue_=0;
  uint32_t tempRequestedAt_ = 0, tempLastRequest_ = 0;
  float zeroAdcMv_ = 0;
  bool zeroOk_ = false;
  uint32_t mq2Start_ = 0;
  bool mq2Ready_ = false, smokeLatched_ = false, smokeAlarm_ = false;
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
#include <Arduino.h>

class Actuators {
 public:

  void begin(bool activeLow = RELAY_ACTIVE_LOW) {
    activeLow_ = activeLow;
    if (useRelease()) {
      pinMode(PIN_RELAY, INPUT);
    } else {

      digitalWrite(PIN_RELAY, activeLow_ ? HIGH : LOW);
      pinMode(PIN_RELAY, OUTPUT);
    }
    relayAllowed_ = false;
    pinMode(PIN_LED_GREEN, OUTPUT);
    pinMode(PIN_LED_YELLOW, OUTPUT);
    pinMode(PIN_LED_RED, OUTPUT);
    pinMode(PIN_BUZZER, OUTPUT);
    setBuzzer(false);
    allLeds(false);
  }

  void setRelayAllowed(bool allow) {
    if (useRelease()) {
      if (allow && !relayAllowed_) { pinMode(PIN_RELAY, OUTPUT); digitalWrite(PIN_RELAY, LOW); }
      else if (!allow) { pinMode(PIN_RELAY, INPUT); }
    } else {
      const int onLevel  = activeLow_ ? LOW : HIGH;
      const int offLevel = activeLow_ ? HIGH : LOW;
      digitalWrite(PIN_RELAY, allow ? onLevel : offLevel);
    }
    relayAllowed_ = allow;
  }
  bool relayAllowed() const { return relayAllowed_; }
  bool activeLow() const { return activeLow_; }

  bool relayMismatch() const {
    if (useRelease()) return relayAllowed_ && digitalRead(PIN_RELAY) != LOW;
    const int onLevel  = activeLow_ ? LOW : HIGH;
    const int offLevel = activeLow_ ? HIGH : LOW;
    return digitalRead(PIN_RELAY) != (relayAllowed_ ? onLevel : offLevel);
  }

  void applyStatus(Status s, bool alarm, uint32_t now) {
    bool blink = ((now / 250) % 2) == 0;
    digitalWrite(PIN_LED_GREEN,  s == Status::SAFE ? HIGH : LOW);
    digitalWrite(PIN_LED_YELLOW, s == Status::WARNING ? HIGH : LOW);
    digitalWrite(PIN_LED_RED,    s == Status::EMERGENCY ? (blink ? HIGH : LOW) : LOW);
    setBuzzer(alarm && blink);
  }

 private:
  bool useRelease() const { return activeLow_ && RELAY_OPEN_DRAIN_OFF; }
  bool activeLow_ = RELAY_ACTIVE_LOW;
  void setBuzzer(bool on) { digitalWrite(PIN_BUZZER, (on == BUZZER_ACTIVE_HIGH) ? HIGH : LOW); }
  void allLeds(bool on) {
    digitalWrite(PIN_LED_GREEN, on); digitalWrite(PIN_LED_YELLOW, on); digitalWrite(PIN_LED_RED, on);
  }
  bool relayAllowed_ = false;
};

#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>

struct GpsFix {
  bool valid = false;
  double lat = 0, lng = 0;
  int sats = 0;
};

class NmeaParser {
 public:

  bool feed(char c) {
    if (c == '$') { len_ = 0; in_ = true; return false; }
    if (!in_) return false;
    if (c == '\r' || c == '\n') {
      in_ = false;
      if (len_ == 0) return false;
      buf_[len_] = 0;
      return handle();
    }
    if (len_ >= sizeof(buf_) - 1) { in_ = false; return false; }
    buf_[len_++] = c;
    return false;
  }
  const GpsFix& fix() const { return fix_; }

  static uint8_t checksum(const char* body, size_t n) {
    uint8_t x = 0;
    for (size_t i = 0; i < n; i++) x ^= (uint8_t)body[i];
    return x;
  }

 private:
  char buf_[110];
  size_t len_ = 0;
  bool in_ = false;
  GpsFix fix_;
  bool rmcOk_ = false, ggaOk_ = false;

  static int hexv(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'A' && c <= 'F') return c - 'A' + 10;
    if (c >= 'a' && c <= 'f') return c - 'a' + 10;
    return -1;
  }

  static bool coord(const char* v, char hemi, bool isLat, double& out) {
    if (!v || !*v) return false;

    double raw = 0.0;
    int nd = 0;
    const char* q = v;
    while (*q >= '0' && *q <= '9') { raw = raw * 10.0 + (*q - '0'); ++q; ++nd; }
    if (*q == '.') {
      ++q;
      double scale = 0.1;
      while (*q >= '0' && *q <= '9') { raw += (*q - '0') * scale; scale *= 0.1; ++q; ++nd; }
    }
    if (nd == 0) return false;
    const double deg = floor(raw / 100.0);
    const double min = raw - deg * 100.0;
    if (min >= 60.0) return false;
    double d = deg + min / 60.0;
    if (hemi == 'S' || hemi == 'W') d = -d;
    else if (hemi != 'N' && hemi != 'E') return false;
    if (isLat ? (fabs(d) > 90.0) : (fabs(d) > 180.0)) return false;
    out = d;
    return true;
  }

  bool handle() {
    char* star = strrchr(buf_, '*');
    if (!star || star == buf_ || strlen(star) < 3) return false;
    const int h1 = hexv(star[1]), h2 = hexv(star[2]);
    if (h1 < 0 || h2 < 0) return false;
    if (checksum(buf_, (size_t)(star - buf_)) != (uint8_t)(h1 * 16 + h2)) return false;
    *star = 0;

    char* f[16];
    int n = 0;
    char* p = buf_;
    while (n < 16) {
      f[n++] = p;
      char* comma = strchr(p, ',');
      if (!comma) break;
      *comma = 0;
      p = comma + 1;
    }
    const size_t tl = strlen(f[0]);
    if (tl < 5) return false;
    const char* type = f[0] + tl - 3;

    if (!strcmp(type, "RMC") && n >= 7) {
      double la, lo;
      const bool ok = f[2][0] == 'A' && coord(f[3], f[4][0], true, la) && coord(f[5], f[6][0], false, lo) &&
                      !(la == 0 && lo == 0);
      rmcOk_ = ok;
      if (ok) { fix_.lat = la; fix_.lng = lo; }
    } else if (!strcmp(type, "GGA") && n >= 8) {
      double la, lo;
      const int quality = atoi(f[6]);
      const bool ok = quality > 0 && coord(f[2], f[3][0], true, la) && coord(f[4], f[5][0], false, lo) &&
                      !(la == 0 && lo == 0);
      ggaOk_ = ok;
      if (ok) { fix_.lat = la; fix_.lng = lo; }
      fix_.sats = atoi(f[7]);
    } else {
      return false;
    }
    fix_.valid = rmcOk_ || ggaOk_;
    return true;
  }
};

#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>

namespace sms {

inline bool isValidPhone(const char* p) {
  if (!p) return false;
  size_t i = 0;
  if (p[0] == '+') i = 1;
  int digits = 0;
  for (; p[i]; i++) {
    if (p[i] < '0' || p[i] > '9') return false;
    digits++;
  }
  return digits >= 8 && digits <= 15;
}

inline bool normalizePhone(const char* in, char* out, size_t n) {
  char d[24]; size_t k = 0; bool plus = false;
  if (!in || n < 6) return false;
  for (const char* c = in; *c; c++) {
    if (*c == '+' && k == 0 && !plus) { plus = true; continue; }
    if (*c >= '0' && *c <= '9') { if (k >= 18) return false; d[k++] = *c; continue; }
    if (*c == ' ' || *c == '-' || *c == '(' || *c == ')') continue;
    return false;
  }
  d[k] = 0;
  if (!plus && k == 10 && d[0] >= '6' && d[0] <= '9') { char t[32]; snprintf(t, sizeof(t), "91%s", d); strcpy(d, t); k += 2; }
  else if (!plus && k == 12 && d[0] == '9' && d[1] == '1') {   }
  else if (!plus && k == 11 && d[0] == '0') { char t[32]; snprintf(t, sizeof(t), "91%s", d + 1); strcpy(d, t); k = strlen(d); }
  if (!plus && !(k == 12 && d[0] == '9' && d[1] == '1')) return false;
  if (k < 8 || k > 15) return false;
  if ((size_t)snprintf(out, n, "+%s", d) >= n) return false;
  return isValidPhone(out);
}

inline void maskPhone(const char* p, char* out, size_t n) {
  size_t len = strlen(p);
  if (n == 0) return;
  if (len < 6 || len + 1 > n) { out[0] = 0; return; }
  for (size_t i = 0; i < len; i++) out[i] = (i < 3 || i >= len - 2) ? p[i] : '*';
  out[len] = 0;
}

inline bool buildAlertText(char* out, size_t n, const char* id, const char* status, int risk,
                           bool tempValid, float tempC, bool gpsValid, double lat, double lng) {
  int w = snprintf(out, n, "STSMN %s %s risk %d/100", id, status, risk);
  if (w < 0 || (size_t)w >= n) return false;
  size_t used = (size_t)w;
  if (tempValid) {
    w = snprintf(out + used, n - used, " temp %.1fC", (double)tempC);
    if (w < 0 || (size_t)w >= n - used) return false;
    used += (size_t)w;
  }
  if (gpsValid) w = snprintf(out + used, n - used, " https://maps.google.com/?q=%.6f,%.6f", lat, lng);
  else w = snprintf(out + used, n - used, " GPS: no fix");
  if (w < 0 || (size_t)w >= n - used) return false;
  return (used + (size_t)w) <= 160;
}

inline int parseCsq(const char* resp) {
  const char* p = resp ? strstr(resp, "+CSQ:") : nullptr;
  if (!p) return -1;
  p += 5;
  while (*p == ' ') p++;
  if (*p < '0' || *p > '9') return -1;
  int v = 0;
  while (*p >= '0' && *p <= '9') { v = v * 10 + (*p - '0'); p++; }
  return v;
}

inline bool parseCregRegistered(const char* resp) {
  const char* p = resp ? strstr(resp, "+CREG:") : nullptr;
  if (!p) return false;
  p += 6;
  while (*p == ' ') p++;
  const char* comma = strchr(p, ',');
  const char* q = comma ? comma + 1 : p;
  while (*q == ' ') q++;
  return *q == '1' || *q == '5';
}

}

class SimModule {
 public:

  enum SendResult : uint8_t { SEND_OK = 0, SEND_NOT_READY, SEND_NO_NETWORK, SEND_PROMPT_FAIL, SEND_CMS_ERROR, SEND_TIMEOUT };
  enum Fail : uint8_t { F_NONE = 0, F_NO_MODULE, F_SIM_NOT_READY, F_TEXT_MODE };

  bool begin(HardwareSerial& ser, int rxPin, int txPin, uint32_t baud, bool fullScan = true) {
    s_ = &ser; ok_ = false; fail_ = F_NO_MODULE; consecFails_ = 0;
    const uint32_t scan[4] = {baud, 115200, 57600, 19200};
    uint32_t list[4]; int n = 0;
    if (goodBaud_ && !fullScan) list[n++] = goodBaud_;
    else if (fullScan) { for (int i = 0; i < 4; i++) list[n++] = scan[i]; }
    else list[n++] = baud;
    bool alive = false;
    for (int b = 0; b < n && !alive; b++) {
      ser.end();
      ser.begin(list[b], SERIAL_8N1, rxPin, txPin);
      delay(300);
      for (int i = 0; i < 3 && !alive; i++) alive = cmd("AT", "OK", 1000);
      if (alive) goodBaud_ = list[b];
    }
    if (!alive) return false;
    cmd("ATE0", "OK", 1000);
    bool simOk = false;
    for (int i = 0; i < 2 && !simOk; i++) { simOk = cmd("AT+CPIN?", "READY", 3000); if (!simOk) delay(1000); }
    if (!simOk) { fail_ = F_SIM_NOT_READY; return false; }
    if (!cmd("AT+CMGF=1", "OK", 2000)) { fail_ = F_TEXT_MODE; return false; }
    cmd("AT+CSCS=\"GSM\"", "OK", 2000); cmd("AT+CSMP=17,167,0,0", "OK", 2000);
    ok_ = true; fail_ = F_NONE;
    return true;
  }
  bool ready() const { return ok_; }
  const char* lastReply() const { return rx_; }
  const char* failName() const {
    switch (fail_) { case F_NONE: return "OK"; case F_NO_MODULE: return "NO_MODULE"; case F_SIM_NOT_READY: return "SIM_NOT_READY"; default: return "TEXT_MODE_FAIL"; }
  }

  int signal() {
    if (!ok_ || !cmd("AT+CSQ", "OK", 2000)) return -1;
    return sms::parseCsq(rx_);
  }
  bool registered() {
    if (!ok_ || !cmd("AT+CREG?", "OK", 2000)) return false;
    return sms::parseCregRegistered(rx_);
  }

  SendResult sendSms(const char* number, const char* text) {
    if (!ok_ || !s_) return SEND_NOT_READY;
    bool reg = false;
    for (int i = 0; i < SMS_REG_WAIT_TRIES && !(reg = registered()); i++) delay(1000);
    if (!reg) return noteFail(SEND_NO_NETWORK);
    flushInput();
    s_->print("AT+CMGS=\"");
    s_->print(number);
    s_->print("\"\r");
    if (!waitFor(">", "ERROR", 8000)) { s_->write((uint8_t)0x1B); return noteFail(SEND_PROMPT_FAIL); }
    s_->print(text);
    s_->write((uint8_t)0x1A);
    if (waitFor("+CMGS:", "ERROR", 40000)) {
      consecFails_ = 0;
      waitFor("OK", "ERROR", 2000);
      return SEND_OK;
    }
    return noteFail(strstr(rx_, "ERROR") ? SEND_CMS_ERROR : SEND_TIMEOUT);
  }

 private:
  HardwareSerial* s_ = nullptr;
  bool ok_ = false;
  Fail fail_ = F_NO_MODULE;
  int consecFails_ = 0;
  uint32_t goodBaud_ = 0;
  char rx_[200] = "";

  SendResult noteFail(SendResult r) {
    if (++consecFails_ >= SIM_FAILS_BEFORE_REINIT) ok_ = false;
    return r;
  }
  void flushInput() { while (s_ && s_->available()) s_->read(); }

  bool waitFor(const char* want, const char* bad, uint32_t timeoutMs) {
    size_t len = 0;
    rx_[0] = 0;
    const uint32_t t0 = millis();
    while ((uint32_t)(millis() - t0) < timeoutMs) {
      while (s_->available()) {
        const int c = s_->read();
        if (c < 0) break;
        if (len >= sizeof(rx_) - 1) { memmove(rx_, rx_ + 100, len - 100); len -= 100; }
        rx_[len++] = (char)c;
        rx_[len] = 0;
      }
      if (strstr(rx_, want)) return true;
      if (bad && strstr(rx_, bad)) return false;
      delay(5);
    }
    return false;
  }

  bool cmd(const char* c, const char* want, uint32_t timeoutMs) {
    flushInput();
    s_->print(c);
    s_->print("\r");
    return waitFor(want, "ERROR", timeoutMs);
  }
};

#include <Arduino.h>

constexpr size_t cstrLenAt(const char* s, size_t i) { return s[i] ? cstrLenAt(s, i + 1) : i; }
constexpr size_t cstrLen(const char* s) { return cstrLenAt(s, 0); }
constexpr bool cstrEqAt(const char* a, const char* b, size_t i) {
  return a[i] == b[i] && (a[i] == 0 || cstrEqAt(a, b, i + 1));
}
constexpr bool cstrEq(const char* a, const char* b) { return cstrEqAt(a, b, 0); }
static_assert(cstrLen(STSMN_API_TOKEN)>=16 && !cstrEq(STSMN_API_TOKEN,WIFI_AP_PASSWORD),"Use a separate API token");
static_assert(cstrLen(WIFI_AP_PASSWORD) >= 8 && cstrLen(WIFI_AP_PASSWORD) <= 63,
              "WIFI_AP_PASSWORD must be 8..63 characters (WPA2)");
static_assert(!cstrEq(WIFI_AP_PASSWORD, "CHANGE_ME_min8chars"),
              "Change WIFI_AP_PASSWORD in secrets.h - the example password is public");

static WebServer server(HTTP_PORT);
static SensorHub sensors;
static Actuators actuators;
static TaskHandle_t protectionHandle = nullptr;

static NmeaParser gps;
static SimModule sim;
static Preferences prefs;
static char alertPhone[24] = "";

static std::atomic<bool> smsEnabled{false},bootHold{false};
static std::atomic<bool> retryZero{false};
static std::atomic<bool> tuneRequest{false}, relearnRequest{false};
static Supervisor supervisor;
static Outbox mailbox;
struct Acquisition {
  SensorReadings rd;
  FlameOut diag;
  bool digital, learned, zero;
  int rate,offset,sd,current;
};
struct Request {Incident incident;uint32_t tag;};
struct Reply {uint32_t tag;bool ok;};
static QueueHandle_t readings, requests, replies;
static Acquisition published{};
static bool outputMismatch=false;
static bool storageOk=false, watchdogOk=false;
static uint32_t incidentId=0, publishedAt=0;
static unsigned lostAlerts=0;

struct CommState {
  bool gpsValid = false; double lat = 0, lng = 0; int sats = 0; uint32_t lastFixMs = 0;
  bool gsmReady = false, gsmRegistered = false; int gsmSignal = -1; const char* gsmReason = "NOT_STARTED";
  uint32_t smsSent = 0, smsFailed = 0;
};
static CommState comm;
static const char* snapSmsState = "IDLE";

static SemaphoreHandle_t stateMutex = nullptr;
static char statusJson[1536] = "";
struct EventEntry { uint32_t t; char msg[24]; };
static EventEntry events[EVENT_LOG_SIZE];
static int eventHead = 0, eventCount = 0;
static FlameOut flameSnap{};
static bool flameSnapDo = false;
static int publishedPoints=0;static Status publishedStatus=Status::INVALID;
static bool snapLatched = false;
static int snapResetWaitS = 0;


static FlameTuning lastTune;
static uint32_t bootHoldUntil = 0;
static uint32_t authFails = 0, authLockUntil = 0;
static bool authLocked = false;
static Status prevStatus = Status::SAFE;

static SensorReadings lastReadings{};
static bool relayArmed = false;
static uint32_t seq = 0;
static void addEvent(const char* m) {
  if(xSemaphoreTake(stateMutex,0)!=pdTRUE)return;
  EventEntry& e = events[eventHead];
  e.t = millis() / 1000; strlcpy(e.msg, m, sizeof(e.msg));
  eventHead = (eventHead + 1) % EVENT_LOG_SIZE;
  if (eventCount < EVENT_LOG_SIZE) eventCount++;
  xSemaphoreGive(stateMutex);
}

static uint64_t uptimeMs() { return (uint64_t)(esp_timer_get_time() / 1000); }


// ------------ telemetry.h ------------

static void fmtFloat(char* out, size_t n, bool valid, float v, int decimals) {
  if (!valid || isnan(v) || isinf(v)) snprintf(out, n, "null");
  else snprintf(out, n, "%.*f", decimals, v);
}

static uint8_t voltShown = VS_UNKNOWN;

static void buildStatusJson(char* out, size_t n, const SensorReadings& s, const RiskResult& r, const RiskPct& pc,
                            bool relay, bool alarm, uint32_t seqNo, bool oilLowNow, const Decision& decision) {
  char ps[8],pf[8]; char t[16], v[16], c[16], oil[16], pT[8], pI[8], pV[8];
  auto pctS = [](char* o, size_t sz, int p) { if (p < 0) snprintf(o, sz, "null"); else snprintf(o, sz, "%d", p); };
  pctS(ps,sizeof ps,s.mq2Ready?pc.smoke:-1); pctS(pf,sizeof pf,s.flameState==SS_VALID||s.flame?pc.flame:-1);
  pctS(pT, sizeof(pT), pc.temp); pctS(pI, sizeof(pI), pc.current); pctS(pV, sizeof(pV), pc.voltage);
  fmtFloat(t, sizeof(t), s.tempValid, s.tempC, 1);
  fmtFloat(v, sizeof(v), s.voltageValid, s.voltageV, 2);
  fmtFloat(c, sizeof(c), s.currentValid, s.currentA, 3);
  char estimate[16];fmtFloat(estimate,sizeof estimate,s.hasEstimate&&!s.currentValid&&millis()-s.sampledAt<=750,s.estimateA,3);
  if (s.oilValid) snprintf(oil, sizeof(oil), "%d", s.oilPct); else snprintf(oil, sizeof(oil), "null");
  const int written = snprintf(out, n,
    "{\"deviceId\":\"%s\",\"fw\":\"%s\",\"uptime\":%llu,\"temperature\":%s,\"voltage\":%s,"
    "\"current\":%s,\"smoke\":%s,\"flame\":%s,\"oilLevel\":%s,\"risk\":%d,"
    "\"status\":\"%s\",\"relay\":%s,\"alarm\":%s,\"seq\":%lu,"
    "\"pct\":{\"temp\":%s,\"current\":%s,\"voltage\":%s,\"smoke\":%s,\"flame\":%s},"
    "\"latched\":%s,\"trips\":%d,\"resetWaitS\":%d,\"oilLow\":%s,\"uncal\":%s,\"reason\":\"%s\",\"relayVerified\":\"UNKNOWN\","
    "\"sensors\":{\"temp\":\"%s\",\"current\":\"%s\",\"voltage\":\"%s\",\"smoke\":\"%s\",\"flame\":\"%s\",\"oil\":\"%s\"}}",
    STSMN_DEVICE_ID, STSMN_FW_VERSION, (unsigned long long)uptimeMs(), t, v, c,
    s.smoke ? "true" : s.mq2Ready?"false":"null", s.flame ? "true" : s.flameState==SS_VALID?"false":"null", oil, r.risk,
    statusName(r.status), relay ? "true" : "false", alarm ? "true" : "false",
    (unsigned long)seqNo, pT, pI, pV, ps, pf,
    r.latched ? "true" : "false", r.trips, (int)((r.resetWaitMs + 999) / 1000), oilLowNow ? "true" : "false",
    (!FLAME_AO_CALIBRATED || !FLAME_DO_CALIBRATED || !LEVEL_CALIBRATED || !MQ2_CALIBRATED) ? "true" : "false", r.reason,
    sensorStateName(s.tempState), sensorStateName(s.currentState), sensorStateName(s.voltageState),
    sensorStateName(s.smokeState), sensorStateName(s.flameState), sensorStateName(s.oilState));


  if(written>0&&written<(int)n){
    int w=snprintf(out+written-1,n-written+1,",\"protocol\":37,\"flameWritable\":true,\"phase\":\"%s\",\"faultMask\":%u,\"resetReady\":%s,\"sampleMs\":%lu,\"tempSampleMs\":%lu,\"tempKnown\":%s,\"currentEstimate\":%s,\"currentNoiseA\":%.3f,\"rawMv\":[%d,%d,%d,%d,%d]}",
        decision.phase,decision.missing,decision.resetReady?"true":"false",(unsigned long)s.sampledAt,(unsigned long)s.tempAt,s.tempKnown?"true":"false",
        estimate,s.currentNoiseA,s.rawCurrent,s.rawVoltage,s.rawSmoke,s.rawFlame,s.rawOil);
    if(w<0||w>=(int)(n-written+1))snprintf(out,n,"{\"error\":\"status overflow\"}");
  }
  if (written < 0 || written >= (int)n) snprintf(out, n, "{\"error\":\"status buffer overflow\"}");
}
static void setAlertPhone(const char* normalized) {
  xSemaphoreTake(stateMutex, portMAX_DELAY);
  strlcpy(alertPhone, normalized, sizeof(alertPhone));
  smsEnabled = sms::isValidPhone(alertPhone);
  xSemaphoreGive(stateMutex);
}
static void loadAlertPhone() {
  char stored[24] = "", norm[24] = "";
  if(!prefs.begin("stsmn", false)){storageOk=false;return;}
  if (prefs.isKey("phone")) prefs.getString("phone", stored, sizeof(stored));
  else strlcpy(stored, ALERT_PHONE_NUMBER, sizeof(stored));
  if (sms::normalizePhone(stored, norm, sizeof(norm))) setAlertPhone(norm);
}

static void sendJson(int code, const char* body) {
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("X-Content-Type-Options", "nosniff");
  server.send(code, "application/json", body);
}

static void handleStatus() {
  char snap[sizeof(statusJson)];
  xSemaphoreTake(stateMutex, portMAX_DELAY);
  strlcpy(snap, statusJson, sizeof(snap));

  const uint32_t at=publishedAt;
  const bool tempExpired=lastReadings.tempValid&&millis()-lastReadings.tempAt>2000;
  xSemaphoreGive(stateMutex);
  if (!snap[0]) { sendJson(503, "{\"error\":\"not ready\"}"); return; }

  if(tempExpired||millis()-at>750){sendJson(503,"{\"error\":\"stale frame\"}");return;}
  sendJson(200, snap);
}


// Read the same immutable frame as /api/status without touching ADC hardware.
static void handleSensor(){
  String name=server.arg("name");
  xSemaphoreTake(stateMutex,portMAX_DELAY);
  SensorReadings x=lastReadings;
  uint32_t frame=seq;
  xSemaphoreGive(stateMutex);
  uint32_t now=millis();
  if(!frame||now-x.sampledAt>750){sendJson(503,"{\"error\":\"stale frame\"}");return;}
  const char* names[]={"temp","current","voltage","smoke","flame","oil"};
  const char* units[]={"C","A","V","signal_pct","signal_pct","pct"};
  uint8_t states[]={x.tempState,x.currentState,x.voltageState,x.smokeState,x.flameState,x.oilState};
  float values[]={x.tempC,x.currentA,x.voltageV,(float)x.smokePct,(float)x.flamePct,(float)x.oilPct};
  for(int i=0;i<6;++i){
    if(name!=names[i])continue;
    char val[24],age[16],buf[256];
    bool fresh=i!=0||(x.tempKnown&&now-x.tempAt<=2000);
    fmtFloat(val,sizeof val,fresh&&states[i]==SS_VALID,values[i],i==1?3:2);
    if(i==0&&!x.tempKnown)strlcpy(age,"null",sizeof age);
    else snprintf(age,sizeof age,"%lu",(unsigned long)(now-(i?x.sampledAt:x.tempAt)));
    snprintf(buf,sizeof buf,"{\"name\":\"%s\",\"seq\":%lu,\"state\":\"%s\",\"value\":%s,\"unit\":\"%s\",\"ageMs\":%s}",
      names[i],(unsigned long)frame,!fresh&&x.tempKnown?"STALE":sensorStateName(states[i]),val,units[i],age);
    sendJson(200,buf);return;
  }
  sendJson(400,"{\"error\":\"name must be temp,current,voltage,smoke,flame,oil\"}");
}
static const char* resetReasonName() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "POWERON";
    case ESP_RST_SW: return "SOFTWARE";
    case ESP_RST_PANIC: return "PANIC";
    case ESP_RST_INT_WDT: case ESP_RST_TASK_WDT: case ESP_RST_WDT: return "WATCHDOG";
    case ESP_RST_BROWNOUT: return "BROWNOUT";
    default: return "OTHER";
  }
}

static void buildHealthJson(char* buf, size_t bufSize) {
  SensorReadings rd; bool armed; uint32_t sq; CommState cs; const char* smsSt;
  xSemaphoreTake(stateMutex, portMAX_DELAY);
  rd = lastReadings; armed = relayArmed; sq = seq; cs = comm; smsSt = snapSmsState;

  Acquisition frame=published; bool frameMismatch=outputMismatch;
  unsigned dropped=lostAlerts;
  uint32_t at=publishedAt;
  xSemaphoreGive(stateMutex);
  const bool gpsFix = cs.gpsValid && (uint32_t)(millis() - cs.lastFixMs) < GPS_FIX_TIMEOUT_MS;
  char latS[16], lngS[16];
  if (gpsFix) { snprintf(latS, sizeof(latS), "%.6f", cs.lat); snprintf(lngS, sizeof(lngS), "%.6f", cs.lng); }
  else { snprintf(latS, sizeof(latS), "null"); snprintf(lngS, sizeof(lngS), "null"); }
  char phoneMasked[24] = "";
  xSemaphoreTake(stateMutex, portMAX_DELAY); sms::maskPhone(alertPhone, phoneMasked, sizeof(phoneMasked)); xSemaphoreGive(stateMutex);
  snprintf(buf, bufSize,
    "{\"frameAgeMs\":%lu,\"smsDropped\":%u,"

    "\"deviceId\":\"%s\",\"fw\":\"%s\",\"uptime\":%llu,\"seq\":%lu,\"clients\":%d,"
    "\"mq2Ready\":%s,\"tempValid\":%s,\"currentValid\":%s,\"voltageValid\":%s,\"relayMismatch\":%s,"
    "\"armed\":%s,\"heapFree\":%lu,\"stackFreeBytes\":%lu,"
    "\"gpsFix\":%s,\"gpsSats\":%d,\"lat\":%s,\"lng\":%s,"
    "\"gsmReady\":%s,\"gsmRegistered\":%s,\"gsmSignal\":%d,\"smsEnabled\":%s,\"smsSent\":%lu,\"smsFailed\":%lu,"
    "\"mq2Mv\":%d,\"mq2BaseMv\":%d,\"alertPhone\":\"%s\",\"resetReason\":\"%s\",\"bootHold\":%s,\"flameRateHz\":%d,\"flameLearned\":%s,\"acsZeroMv\":%d,\"acsSdMv\":%d,\"acsNowMv\":%d,\"acsZeroOk\":%s,\"build\":\"%s\",\"smsState\":\"%s\",\"gsmReason\":\"%s\"}",
    (unsigned long)(millis()-at),dropped,STSMN_DEVICE_ID, STSMN_FW_VERSION, (unsigned long long)uptimeMs(), (unsigned long)sq,
    WiFi.softAPgetStationNum(),
    rd.mq2Ready ? "true" : "false", rd.tempValid ? "true" : "false",
    rd.currentValid ? "true" : "false", rd.voltageValid ? "true" : "false",
    frameMismatch ? "true" : "false", armed ? "true" : "false",
    (unsigned long)ESP.getFreeHeap(),
    (unsigned long)(protectionHandle ? uxTaskGetStackHighWaterMark(protectionHandle) * sizeof(StackType_t) : 0),
    gpsFix ? "true" : "false", cs.sats, latS, lngS,
    cs.gsmReady ? "true" : "false", cs.gsmRegistered ? "true" : "false", cs.gsmSignal,
    smsEnabled ? "true" : "false", (unsigned long)cs.smsSent, (unsigned long)cs.smsFailed,
    (int)rd.mq2Mv, (int)rd.mq2BaseMv, phoneMasked, resetReasonName(), bootHold ? "true" : "false", frame.rate, frame.learned ? "true" : "false", frame.offset, frame.sd, frame.current, frame.zero ? "true" : "false", STSMN_BUILD, smsSt, cs.gsmReason);
}

static void handleHealth() {
  char buf[1536];
  buildHealthJson(buf, sizeof(buf));
  sendJson(200, buf);
}

static int applyContact(const char* raw, char* masked, size_t maskedSize) {
  masked[0] = 0;
  if (strlen(raw) > 30) return -1;

  if(raw[0]==0){
    if(!prefs.remove("phone")&&prefs.isKey("phone"))return -2;
    setAlertPhone("");return 0;
  }
  char norm[24] = "";
  if (!sms::normalizePhone(raw, norm, sizeof(norm))) return -1;

  if(prefs.putString("phone",norm)!=strlen(norm))return -2;
  setAlertPhone(norm);
  sms::maskPhone(norm, masked, maskedSize);
  Serial.printf("Alert number saved: %s\n", masked);
  return 1;
}

static bool authOk() {
  const uint32_t now = millis();
  if (authLocked && (int32_t)(now - authLockUntil) < 0) { sendJson(429, "{\"error\":\"locked\"}"); return false; }
  authLocked = false;
  const String tk = server.arg("token");
  const char* want = STSMN_API_TOKEN;
  const size_t wl = strlen(want);
  uint8_t diff = (tk.length() != wl) ? 1 : 0;
  for (size_t i = 0; i < wl; i++) diff |= (uint8_t)((i < tk.length() ? tk.c_str()[i] : 0) ^ want[i]);
  if (diff) {
    if (++authFails >= (uint32_t)AUTH_FAIL_LIMIT) { authFails = 0; authLocked = true; authLockUntil = now + AUTH_LOCKOUT_MS; }
    sendJson(401, "{\"error\":\"unauthorized\"}");
    return false;
  }
  authFails = 0;
  return true;
}

static void handleContactSet() {
  if (!authOk()) return;
  if (!server.hasArg("phone")) { sendJson(400, "{\"error\":\"phone missing\"}"); return; }
  const String raw = server.arg("phone");
  if (raw.length() > 30) { sendJson(400, "{\"error\":\"phone too long\"}"); return; }
  char masked[24];
  const int r = applyContact(raw.c_str(), masked, sizeof(masked));

  if(r==-2){sendJson(503,"{\"error\":\"contact storage failed\"}");return;}
  if (r < 0) { sendJson(400, "{\"error\":\"invalid phone number\"}"); return; }
  if (r == 0) { sendJson(200, "{\"ok\":true,\"smsEnabled\":false}"); return; }
  char buf[96];
  snprintf(buf, sizeof(buf), "{\"ok\":true,\"smsEnabled\":true,\"alertPhone\":\"%s\"}", masked);
  sendJson(200, buf);
}


static void handleFlame(){
  if(server.method()==HTTP_POST){
    if(!authOk())return;
    xSemaphoreTake(stateMutex,portMAX_DELAY);
    FlameTuning t=lastTune;
    xSemaphoreGive(stateMutex);
    bool ok=true;
    auto number=[&](const char* key,float current){
      if(!server.hasArg(key))return current;
      const String raw=server.arg(key);
      char* end=nullptr;
      const float v=strtof(raw.c_str(),&end);
      if(!raw.length()||*end||!isfinite(v)||v<0||v>100000){ok=false;return current;}
      return v;
    };
    t.minDeltaMv=number("minDelta",t.minDeltaMv);
    t.flickerSigmas=number("flicker",t.flickerSigmas);
    t.minReversals=(int)number("reversals",t.minReversals);
    t.confirmMs=(uint32_t)number("confirmMs",t.confirmMs);
    t.rebaseMs=(uint32_t)number("rebaseMs",t.rebaseMs);
    t.requireDo=number("requireDo",t.requireDo)!=0;
    t.invert=number("invert",t.invert)!=0;
    t.steadyTrip=number("steady",t.steadyTrip)!=0;
    const bool relearn=number("relearn",0)!=0;
    if(!ok||!t.valid()){sendJson(400,"{\"error\":\"value out of range\"}");return;}
    if(prefs.putBytes("ftune",&t,sizeof t)!=sizeof t){sendJson(503,"{\"error\":\"storage failed\"}");return;}
    xSemaphoreTake(stateMutex,portMAX_DELAY);lastTune=t;tuneRequest=true;xSemaphoreGive(stateMutex);
    if(relearn)relearnRequest=true;
  }
  else if(server.method()!=HTTP_GET){sendJson(405,"{\"error\":\"method not allowed\"}");return;}
  xSemaphoreTake(stateMutex,portMAX_DELAY);
  auto cur=lastTune;
  uint32_t at=publishedAt;
  xSemaphoreGive(stateMutex);
  if(millis()-at>750){sendJson(503,"{\"error\":\"stale frame\"}");return;}
  FlameOut fo; bool dO;
  xSemaphoreTake(stateMutex, portMAX_DELAY);
  fo = flameSnap; dO = flameSnapDo;
  xSemaphoreGive(stateMutex);
  char buf[600];
  snprintf(buf, sizeof(buf),
           "{\"steady\":%d,\"minDelta\":%.0f,\"flicker\":%.1f,\"reversals\":%d,\"confirmMs\":%u,\"rebaseMs\":%u,\"requireDo\":%d,\"invert\":%d,"
           "\"live\":{\"usable\":%d,\"ao\":%.0f,\"base\":%.0f,\"dev\":%.0f,\"noise\":%.1f,\"rev\":%d,\"do\":%d,\"pct\":%d,\"critical\":%d,\"why\":%d,\"flick\":%d,\"corr\":%d}}",
           cur.steadyTrip ? 1 : 0, cur.minDeltaMv, cur.flickerSigmas, cur.minReversals, (unsigned)cur.confirmMs, (unsigned)cur.rebaseMs, cur.requireDo ? 1 : 0, cur.invert ? 1 : 0,
           fo.aoUsable ? 1 : 0, fo.mean, fo.base, fo.dev, fo.noise, fo.reversals, dO ? 1 : 0, fo.pct, fo.critical ? 1 : 0, (int)fo.why, fo.flicker ? 1 : 0, fo.corroborated ? 1 : 0);
  sendJson(200, buf);
}

static void handleEvents() {
  char buf[1024];
  size_t n = 0;
  n += snprintf(buf + n, sizeof(buf) - n, "{\"events\":[");
  xSemaphoreTake(stateMutex, portMAX_DELAY);
  for (int i = 0; i < eventCount; i++) {
    const int idx = (eventHead - eventCount + i + EVENT_LOG_SIZE * 2) % EVENT_LOG_SIZE;
    if (n + 48 >= sizeof(buf)) break;
    n += snprintf(buf + n, sizeof(buf) - n, "%s{\"t\":%lu,\"e\":\"%s\"}", i ? "," : "", (unsigned long)events[idx].t, events[idx].msg);
  }
  xSemaphoreGive(stateMutex);
  snprintf(buf + n, sizeof(buf) - n, "]}");
  sendJson(200, buf);
}

static void handleNotFound() {
  const String uri = server.uri();
  if (uri == "/api/status" || uri == "/api/health" || uri == "/api/contact" || uri == "/api/flame" || uri == "/api/events") {
    server.sendHeader("Allow", (uri == "/api/contact") ? "POST" : (uri == "/api/flame" ? "GET, POST" : "GET"));
    sendJson(405, "{\"error\":\"method not allowed\"}");
  } else {
    sendJson(404, "{\"error\":\"not found\"}");
  }
}


static void acquire(void*){
  uint32_t last=millis()-SENSOR_CYCLE_MS;
  for(;;){
    uint32_t now=millis();
    if(retryZero.exchange(false))sensors.retryZero();
    if(tuneRequest.load()&&xSemaphoreTake(stateMutex,0)==pdTRUE){
      const FlameTuning t=lastTune;
      tuneRequest=false;
      xSemaphoreGive(stateMutex);
      sensors.setFlameTuning(t);
    }
    if(relearnRequest.exchange(false))sensors.flameRelearn();
    sensors.advanceZero();
    sensors.pollTemperature(now);
    sensors.fastFlameSample();
    if(now-last>=SENSOR_CYCLE_MS){
      last=now;
      Acquisition frame{};
      frame.rd=sensors.sample(now);
      frame.diag=sensors.flameDiag(); frame.digital=sensors.flameDiagDo();
      frame.learned=sensors.flameLearned();frame.rate=sensors.flameRateHz();
      frame.zero=sensors.acsZeroOk();frame.offset=sensors.acsZeroMv();
      frame.sd=sensors.acsSdMv();frame.current=sensors.acsNowMv();
      xQueueOverwrite(readings,&frame);
    }
    vTaskDelay(pdMS_TO_TICKS(PROTECTION_LOOP_MS));
  }
}
static void protect(void*){
  watchdogOk=watchdogOk&&esp_task_wdt_add(nullptr)==ESP_OK;
  Acquisition f{};
  bool seen=false,stalled=false;
  uint32_t lastAt=millis(),previous=0;
  Decision d{};
  for(;;){
    bool got=xQueueReceive(readings,&f,pdMS_TO_TICKS(25))==pdTRUE;
    uint32_t now=millis();
    if(got){seen=true;lastAt=f.rd.sampledAt;}
    bool stale=!seen||now-lastAt>750;
    static uint32_t tickAt=0;
    if(got||stale!=stalled||(stale&&now-tickAt>=250)){
      tickAt=now;
      stalled=stale;
      if(bootHold&&(int32_t)(now-bootHoldUntil)>=0)bootHold=false;
      auto s=f.rd;
      if(stale){s.hasEstimate=false;s.smoke=false;s.flame=false;s.smokePct=s.flamePct=0;s.tempValid=s.currentValid=s.voltageValid=s.oilValid=s.mq2Ready=false;
        s.tempState=s.currentState=s.voltageState=s.smokeState=s.flameState=s.oilState=SS_SENSOR_FAULT;}
      bool gap=got&&previous&&lastAt-previous>750;
      if(got)previous=lastAt;
      if(!stale&&s.tempValid&&now-s.tempAt>2000){s.tempValid=false;s.tempState=SS_SENSOR_FAULT;}
      bool hold=bootHold||!watchdogOk||!storageOk||stale||gap||actuators.relayMismatch();
      d=supervisor.step(s,now,hold);
      actuators.setRelayAllowed(d.allow);
      actuators.applyStatus(d.risk.status,d.activeDanger,now);
      static unsigned lastFaults=0;
      unsigned changed=lastFaults^d.missing;
      const char* channel[]={"TEMP","CURRENT","VOLTAGE","SMOKE","FLAME","OIL"};
      for(int i=0;i<6;++i)if(changed&(1u<<i)){
        char msg[24];snprintf(msg,sizeof msg,"%s %s",channel[i],d.missing&(1u<<i)?"UNAVAILABLE":"READY");addEvent(msg);
      }
      lastFaults=d.missing;
      static uint32_t reminderAt=0;
      if(d.changed){
        if(d.activeDanger)reminderAt=now;
        addEvent(d.activeDanger?"EMERGENCY STOP":"TRIP CLEARED");
        if(d.activeDanger&&smsEnabled){
          Incident ev{++incidentId,now,d.risk.risk,s.tempValid,s.tempC,d.risk.reason};
          if(!mailbox.push(ev))addEvent("ALERT QUEUE FULL");
        }
      }
      if(d.activeDanger&&smsEnabled&&now-reminderAt>=1800000UL){
        reminderAt=now;
        Incident reminder{incidentId,now,d.risk.risk,s.tempValid,s.tempC,d.risk.reason};
        if(!mailbox.push(reminder))addEvent("ALERT QUEUE FULL");
      }
      Reply ack;
      while(xQueueReceive(replies,&ack,0)==pdTRUE)mailbox.finish(ack.tag,ack.ok,now);
      Request request;
      if(smsEnabled&&uxQueueSpacesAvailable(requests)&&mailbox.take(now,request.incident,request.tag))
        if(xQueueSend(requests,&request,0)!=pdTRUE)mailbox.finish(request.tag,false,now);
      const uint8_t vs=voltStateOf(s.voltageValid,s.voltageV,voltShown);
      if(vs!=voltShown&&vs!=VS_UNKNOWN){
        char msg[24];
        if(vs==VS_OK)snprintf(msg,sizeof msg,"VOLTAGE OK %.1fV",s.voltageV);
        else snprintf(msg,sizeof msg,"VOLT %s %.1fV BY %.1f",voltStateName(vs),s.voltageV,voltDiffOf(vs,s.voltageV));
        addEvent(msg);
      }
      voltShown=vs;
      auto r=d.risk;
      if(!storageOk)r.reason="Storage fault";
      else if(!watchdogOk)r.reason="Watchdog fault";
      if(r.status!=prevStatus){addEvent(statusName(r.status));prevStatus=r.status;}
      // Keep the original trip cause for events. Report the current blocker to the UI.
      char detail[40]={};
      if(storageOk && watchdogOk && (r.latched || d.missing) && !d.activeDanger && !d.warningActive){
        // Only replace the stored cause when no live danger takes priority.
        if(stale||gap||actuators.relayMismatch())r.reason=stale?"Sensor data stale":"Check relay or sample gap";
        else if(d.missing&2u){
          snprintf(detail,sizeof detail,"I %s%s%s%s",s.currentDetail?s.currentDetail:"no frame",
            s.voltageValid&&s.voltageV>VOLT_SAFE_MAX_V?" / V high":"",
            s.oilValid&&s.oilPct<OIL_LOW_PERCENT?" / Oil low":"",
            d.missing&8u?" / MQ":"");
          r.reason=detail;
        }
        else if(d.missing&1u)r.reason="Temperature unavailable";
        else if(d.missing&4u)r.reason="Voltage unavailable";
        else if(d.missing&16u)r.reason="Flame sensor not ready";
        else if(d.missing&32u)r.reason="Oil level unavailable";
        else if(d.missing&8u){
          if(s.smokeState==SS_WARMING_UP && s.warmSeconds){
            snprintf(detail,sizeof detail,"MQ2 warm-up %us",s.warmSeconds);r.reason=detail;
          }else r.reason=s.smokeState==SS_WARMING_UP?"MQ2 stabilizing":"MQ2 unavailable";
        }
        else if(d.risk.status==Status::WARNING || d.warningActive)r.reason="Warning active - check sensors";
        else if(s.oilValid&&s.oilPct<OIL_LOW_PERCENT)r.reason="Checking low oil";
        else if(d.activeDanger)r.reason="Checking stability";
      }
      if(r.status==Status::SAFE&&vs==VS_LOW){
        snprintf(detail,sizeof detail,"Voltage low by %.1fV (%d%%)",voltDiffOf(vs,s.voltageV),100-voltLevelPct(s.voltageV));
        r.reason=detail;
      }
      char json[sizeof(statusJson)];
      uint32_t next=seq+1;
      buildStatusJson(json,sizeof json,s,r,scorePercent(inputs(s,supervisor.oilLow)),d.allow,d.activeDanger,next,supervisor.oilLow,d);
      if(xSemaphoreTake(stateMutex,pdMS_TO_TICKS(10))==pdTRUE){
        seq=next;published=f;publishedAt=lastAt;lastReadings=s;relayArmed=d.allow;
        outputMismatch=actuators.relayMismatch();lostAlerts=mailbox.lost;
        flameSnap=f.diag;flameSnapDo=f.digital;snapLatched=d.activeDanger;publishedPoints=r.risk;publishedStatus=r.status;
        snapResetWaitS=(r.resetWaitMs+999)/1000;
        snapSmsState=mailbox.state();strlcpy(statusJson,json,sizeof statusJson);
        xSemaphoreGive(stateMutex);
      }
    }
    actuators.applyStatus(d.risk.status,d.activeDanger,now);
    if(watchdogOk&&esp_task_wdt_reset()!=ESP_OK){watchdogOk=false;actuators.setRelayAllowed(false);}
  }
}
static void commTask(void*) {
  uint32_t lastGsmCheck = 0, lastSimTry = 0;
  bool simTried = false, lastReadyPub = false; int simRetries = 0;
  for (;;) {
    const uint32_t now = millis();

    static uint32_t gpsPoll=0;
    if(gpsPoll&&now-gpsPoll>GPS_SENTENCE_TTL_MS){
      for(int i=0;i<1024&&Serial2.available();++i)Serial2.read();
      gps=NmeaParser{};
      xSemaphoreTake(stateMutex,portMAX_DELAY);comm.gpsValid=false;xSemaphoreGive(stateMutex);
    }
    gpsPoll=now;
    for (int guard = 0; guard < 256 && Serial2.available(); guard++) {
      if (gps.feed((char)Serial2.read())) {
        const GpsFix f = gps.fix();
        xSemaphoreTake(stateMutex, portMAX_DELAY);
        comm.gpsValid = f.valid; comm.sats = f.sats;
        if (f.valid) { comm.lat = f.lat; comm.lng = f.lng; comm.lastFixMs = now; }
        xSemaphoreGive(stateMutex);
      }
    }

    if (smsEnabled && !sim.ready() && (!simTried || (uint32_t)(now - lastSimTry) >= 30000)) {
      lastSimTry = now;

      const bool ok = sim.begin(Serial1, PIN_SIM_RX, PIN_SIM_TX, SIM_BAUD, !simTried || (++simRetries % 10) == 0);
      simTried = true;
      xSemaphoreTake(stateMutex, portMAX_DELAY); comm.gsmReady = ok; comm.gsmReason = sim.failName(); xSemaphoreGive(stateMutex);
      Serial.println(ok ? "SIM module ready" : "SIM module not ready (check power, wiring, SIM card/PIN) - see gsmReason in /api/health");
    }
    if (sim.ready() != lastReadyPub) {
      lastReadyPub = sim.ready();
      xSemaphoreTake(stateMutex, portMAX_DELAY); comm.gsmReady = lastReadyPub; if (!lastReadyPub) comm.gsmReason = "REINIT_PENDING"; xSemaphoreGive(stateMutex);
    }
    if (sim.ready() && (uint32_t)(now - lastGsmCheck) >= GSM_STATUS_EVERY_MS) {
      lastGsmCheck = now;
      const int sig = sim.signal();
      const bool reg = sim.registered();
      xSemaphoreTake(stateMutex, portMAX_DELAY); comm.gsmSignal = sig; comm.gsmRegistered = reg; xSemaphoreGive(stateMutex);
    }


    Request msg;
    if(xQueueReceive(requests,&msg,0)==pdTRUE){
      char phone[24],text[161];
      xSemaphoreTake(stateMutex,portMAX_DELAY);
      strlcpy(phone,alertPhone,sizeof phone);
      bool fix=comm.gpsValid&&millis()-comm.lastFixMs<GPS_FIX_TIMEOUT_MS;
      double la=comm.lat,lo=comm.lng;
      xSemaphoreGive(stateMutex);
      auto e=msg.incident;
      char title[66];
      snprintf(title,sizeof title,"EMERGENCY #%lu %s t=%lus",(unsigned long)e.id,e.cause,(unsigned long)(e.at/1000));
      bool ok=false;
      if(sim.ready()&&sms::isValidPhone(phone)&&sms::buildAlertText(text,sizeof text,STSMN_DEVICE_ID,title,e.risk,e.tempValid,e.tempC,fix,la,lo))
        ok=sim.sendSms(phone,text)==SimModule::SEND_OK;
      xSemaphoreTake(stateMutex,portMAX_DELAY);
      if(ok)++comm.smsSent;else ++comm.smsFailed;
      xSemaphoreGive(stateMutex);
      Reply ack{msg.tag,ok};xQueueOverwrite(replies,&ack);
    }
    vTaskDelay(pdMS_TO_TICKS(20));
  }
}


static bool startWatchdog(){
#if defined(ESP_ARDUINO_VERSION_MAJOR) && ESP_ARDUINO_VERSION_MAJOR >= 3
  const esp_task_wdt_config_t cfg = {
    .timeout_ms = WDT_TIMEOUT_S * 1000, .idle_core_mask = 0, .trigger_panic = true};

  return esp_task_wdt_reconfigure(&cfg)==ESP_OK||esp_task_wdt_init(&cfg)==ESP_OK;
#else
  return esp_task_wdt_init(WDT_TIMEOUT_S,true)==ESP_OK;
#endif
}
static void failClosed(){
  actuators.setRelayAllowed(false);
  Serial.println("Startup failed, output inhibited");
  for(;;)delay(1000);
}
void setup(){
  Serial.begin(115200);
  Serial.println("STSMN V39 GPIO39 DC DEMO ACS30");
  Preferences relay;
  bool ok=relay.begin("relay",false);
  bool al=ok?relay.getBool("pl2",RELAY_ACTIVE_LOW):RELAY_ACTIVE_LOW;
  if(ok)relay.end();
  pinMode(RELAY_FLIP_PIN,INPUT_PULLUP);
  actuators.begin(al);
  stateMutex=xSemaphoreCreateMutex();readings=xQueueCreate(1,sizeof(Acquisition));
  requests=xQueueCreate(1,sizeof(Request));replies=xQueueCreate(1,sizeof(Reply));
  if(!stateMutex||!readings||!requests||!replies||!ok)failClosed();
  storageOk=true;
  loadAlertPhone();
  if(storageOk && prefs.isKey("trip"))prefs.remove("trip"); // Retire only the legacy trip flag.
  bootHold=true;
  bootHoldUntil=millis()+BOOT_HOLD_MS;
  sensors.begin();
  FlameTuning saved;
  if(storageOk&&prefs.isKey("ftune")&&prefs.getBytes("ftune",&saved,sizeof saved)==sizeof saved&&saved.valid())sensors.setFlameTuning(saved);
  lastTune=sensors.flameTuning();
  watchdogOk=startWatchdog();
  if(!watchdogOk)failClosed();
  if(xTaskCreatePinnedToCore(protect,"supervise",PROTECTION_TASK_STACK,nullptr,4,&protectionHandle,1)!=pdPASS)failClosed();
  if(xTaskCreatePinnedToCore(acquire,"acquire",8192,nullptr,3,nullptr,1)!=pdPASS)failClosed();
  WiFi.mode(WIFI_AP);

  IPAddress apIp(WIFI_AP_IP[0], WIFI_AP_IP[1], WIFI_AP_IP[2], WIFI_AP_IP[3]);
  WiFi.softAPConfig(apIp, apIp, IPAddress(255, 255, 255, 0));
  const bool apOk = WiFi.softAP(WIFI_AP_SSID, WIFI_AP_PASSWORD, WIFI_AP_CHANNEL, 0, WIFI_AP_MAX_CLIENTS);
  Serial.print(apOk ? "AP IP: " : "AP FAILED (protection keeps running). IP: ");
  Serial.println(WiFi.softAPIP());

  server.on("/api/sensor", HTTP_GET, handleSensor);
  server.on("/api/status", HTTP_GET, handleStatus);
  server.on("/api/health", HTTP_GET, handleHealth);
  server.on("/api/contact", HTTP_POST, handleContactSet);
  server.on("/api/flame", HTTP_ANY, handleFlame);

  server.on("/api/events", HTTP_GET, handleEvents);
  server.onNotFound(handleNotFound);
  server.begin();

  Serial2.begin(GPS_BAUD, SERIAL_8N1, PIN_GPS_RX, PIN_GPS_TX);
  Serial.println(smsEnabled ? "SMS alerts: ON" : "SMS alerts: OFF (save a number in the app: Settings > Alert number)");

  if(xTaskCreatePinnedToCore(commTask,"stsmn_comm",COMM_TASK_STACK,nullptr,1,nullptr,0)!=pdPASS)addEvent("COMM FAILED");
}
void loop(){
  // BOOT only retries a rejected zero with the motor supply disconnected. Never changes polarity.
  static bool released=false,holding=false;
  static uint32_t pressed=0;
  if(digitalRead(RELAY_FLIP_PIN)==HIGH){released=true;holding=false;}
  else if(released){
    if(!holding){pressed=millis();holding=true;}
    if(millis()-pressed>=RELAY_FLIP_HOLD_MS){
      released=false;holding=false;
      xSemaphoreTake(stateMutex,portMAX_DELAY);
      if(seq&&!published.zero&&!relayArmed)retryZero=true;

      xSemaphoreGive(stateMutex);
    }
  }
  static uint32_t logAt=0;
  if(millis()-logAt>=3000 && xSemaphoreTake(stateMutex,0)==pdTRUE){
    logAt=millis();
    int points=publishedPoints;Status liveState=publishedStatus;
    auto f=published; auto s=lastReadings; bool lock=snapLatched; bool permitted=relayArmed; auto wait=snapResetWaitS;
    xSemaphoreGive(stateMutex);
    Serial.printf("LED status=%s green18=%d yellow19=%d red23=%d\n",statusName(liveState),digitalRead(PIN_LED_GREEN),digitalRead(PIN_LED_YELLOW),digitalRead(PIN_LED_RED));
    Serial.printf("STSMN relay GPIO%d command=%s score=%d currentValid=%d current=%.2f estimateOnly=%d estimate=%.2f voltage=%.2f oil=%d\n",PIN_RELAY,permitted?"ON":"OFF",points,s.currentValid,s.currentA,s.hasEstimate,s.estimateA,s.voltageV,s.oilPct);
    Serial.printf("ACS712: GPIO39 raw=%d/4095 calibrated=%dmV state=%s\n",s.currentCounts,f.current,s.currentDetail?s.currentDetail:"no frame");
    Serial.printf("SENS Traw=%.2f C state=%s I=%s flame=%s AO=%dmV base=%.0fmV DOactive=%d why=%d\n",
      s.lastTempRaw,sensorStateName(s.tempState),sensorStateName(s.currentState),sensorStateName(s.flameState),
      s.rawFlame,f.diag.base,f.digital,(int)f.diag.why);
    Serial.printf("DIAG GPIO39=%dmV zero=%dmV sd=%dmV ok=%d current=%s tempPin=%d temp=%s missing=%u emergency=%d wait=%lu msAge=%lu\n",
      f.current,f.offset,f.sd,f.zero,sensorStateName(s.currentState),PIN_DS18B20,sensorStateName(s.tempState),faults(s,millis()),lock,(unsigned long)wait,(unsigned long)(millis()-s.sampledAt));
  }
  server.handleClient();delay(2);
}

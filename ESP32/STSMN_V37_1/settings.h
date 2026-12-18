#pragma once
#include <stdint.h>
#define STSMN_DEVICE_ID "TR-001"
#define STSMN_FW_VERSION "1.1.1"
#define STSMN_BUILD "V37.1"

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
constexpr int PIN_ACS712    = 34;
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
constexpr uint32_t TEMP_CONVERSION_MS  = 200;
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

constexpr int   ACS_MODULE_AMPS     = 5;
constexpr float ACS_MV_PER_A        = ACS_MODULE_AMPS == 30 ? 66.0f : (ACS_MODULE_AMPS == 20 ? 100.0f : 185.0f);
constexpr float ACS_CAL_FACTOR      = 1.0f;
constexpr float ACS_DIVIDER_FACTOR  = 20.0f/30.0f;
constexpr int   ACS_ZERO_MIN_MV     = 1200;
constexpr int   ACS_ZERO_MAX_MV     = 2100;
constexpr int   ACS_ADC_MIN_MV      = 200;
constexpr int   ACS_ADC_MAX_MV      = 3000;
constexpr float ACS_DEADBAND_A      = 0.05f;

constexpr float VOLT_SAFE_MAX_V    = 8.0f;
constexpr float VOLT_PTS_PER_V     = 20.0f;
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
constexpr float FLAME_MIN_DELTA_MV    = 40.0f;
constexpr float FLAME_DO_ENTER_RATIO  = 0.35f;
constexpr float FLAME_NOISE_FLOOR_MV  = 5.0f;
constexpr float FLAME_ENTER_SIGMAS    = 6.0f;
constexpr float FLAME_EXIT_RATIO      = 0.5f;
constexpr float FLAME_FLICKER_SIGMAS  = 5.0f;
constexpr float FLAME_FLICKER_FRAC_PER_SIGMA = 0.03f;
constexpr uint32_t FLAME_RELEASE_MS = 6000;
constexpr int   FLAME_DO_MIN_TRANSITIONS = 2;
constexpr int   FLAME_DO_MAX_TRANSITIONS = 20;
constexpr int   FLAME_MIN_REVERSALS   = 4;
constexpr int   FLAME_MAX_REVERSALS   = 28;
constexpr int   FLAME_FLICKER_CYCLES  = 3;
constexpr float FLAME_RISE_FRAC       = 0.5f;
constexpr uint32_t FLAME_RISE_WINDOW_MS = 1000;
constexpr uint32_t FLAME_CORROB_HOLD_MS = 3000;
constexpr uint32_t FLAME_CONFIRM_MS   = 500;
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
constexpr int FLAME_CRIT_PCT    = 40;
constexpr int SIGNAL_MIN_PCT    = 15;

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
constexpr float CURRENT_WARN_A = 0.10f;
constexpr float CURRENT_CRIT_A = 0.15f;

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

constexpr uint32_t FLAME_DO_ONLY_CONFIRM_MS  = 2000;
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

constexpr float    ACS_ZERO_MAX_SD_MV        = 8.0f;
constexpr bool     ACS_ZERO_CHECK_NOISE      = true;
constexpr int      LEVEL_PRESENT_MIN_MV      = 150;

constexpr uint32_t SMS_RETRY_BASE_MS         = 20000;
constexpr int      SMS_MAX_ATTEMPTS          = 6;
constexpr uint32_t SMS_INFLIGHT_TIMEOUT_MS   = 150000;
constexpr int      SMS_MAX_PER_HOUR          = 10;
constexpr int      SMS_REG_WAIT_TRIES        = 6;
static_assert(SMS_MAX_ATTEMPTS >= 1 && SMS_MAX_PER_HOUR >= 1 && SMS_MAX_PER_HOUR <= 16, "SMS limits out of range");

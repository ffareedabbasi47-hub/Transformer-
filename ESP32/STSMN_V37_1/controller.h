#pragma once
#include <Arduino.h>
#include <atomic>
#include <freertos/queue.h>
#include "private.h"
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
#include "sensors.h"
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
    digitalWrite(PIN_LED_GREEN,  s == Status::SAFE ? (relayAllowed_ ? HIGH : (blink ? HIGH : LOW)) : LOW);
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

static std::atomic<bool> smsEnabled{false},resetReq{false},bootHold{false};
static std::atomic<bool> retryZero{false};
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
static Preferences tripStore;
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

#include "telemetry.h"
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


// Calibration changes require a reviewed configuration and a new self-test.
static void handleFlame(){
  if(server.method()!=HTTP_GET){sendJson(405,"{\"error\":\"read only in V37\"}");return;}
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
           "{\"minDelta\":%.0f,\"flicker\":%.1f,\"reversals\":%d,\"confirmMs\":%u,\"rebaseMs\":%u,\"requireDo\":%d,\"invert\":%d,"
           "\"live\":{\"usable\":%d,\"ao\":%.0f,\"base\":%.0f,\"dev\":%.0f,\"noise\":%.1f,\"rev\":%d,\"do\":%d,\"pct\":%d,\"critical\":%d,\"why\":%d,\"flick\":%d,\"corr\":%d}}",
           cur.minDeltaMv, cur.flickerSigmas, cur.minReversals, (unsigned)cur.confirmMs, (unsigned)cur.rebaseMs, cur.requireDo ? 1 : 0, cur.invert ? 1 : 0,
           fo.aoUsable ? 1 : 0, fo.mean, fo.base, fo.dev, fo.noise, fo.reversals, dO ? 1 : 0, fo.pct, fo.critical ? 1 : 0, (int)fo.why, fo.flicker ? 1 : 0, fo.corroborated ? 1 : 0);
  sendJson(200, buf);
}

static void handleReset() {
  if (!authOk()) return;
  bool latched; int wait;
  xSemaphoreTake(stateMutex, portMAX_DELAY);
  latched = snapLatched; wait = snapResetWaitS; bool expired=!seq || millis()-publishedAt>750;
  xSemaphoreGive(stateMutex);
  if(expired){sendJson(503,"{\"error\":\"stale frame\"}");return;}
  if (!latched) { sendJson(409, "{\"error\":\"no active trip\"}"); return; }
  if (wait > 0) {
    char b[64]; snprintf(b, sizeof(b), "{\"error\":\"wait\",\"resetWaitS\":%d}", wait);
    sendJson(409, b); return;
  }
  resetReq = true;
  sendJson(200, "{\"ok\":true,\"accepted\":true}");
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
  if (uri == "/api/status" || uri == "/api/health" || uri == "/api/contact" || uri == "/api/flame" || uri == "/api/reset" || uri == "/api/events") {
    server.sendHeader("Allow", (uri == "/api/contact" || uri == "/api/reset") ? "POST" : (uri == "/api/flame" ? "GET, POST" : "GET"));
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
      if(stale){s.smoke=false;s.flame=false;s.smokePct=s.flamePct=0;s.tempValid=s.currentValid=s.voltageValid=s.oilValid=s.mq2Ready=false;
        s.tempState=s.currentState=s.voltageState=s.smokeState=s.flameState=s.oilState=SS_SENSOR_FAULT;}
      bool gap=got&&previous&&lastAt-previous>750;
      if(got)previous=lastAt;
      if(!stale&&s.tempValid&&now-s.tempAt>2000){s.tempValid=false;s.tempState=SS_SENSOR_FAULT;}
      bool hold=bootHold||!watchdogOk||!storageOk||stale||gap||actuators.relayMismatch();
      d=supervisor.step(s,now,hold,resetReq.exchange(false));
      actuators.setRelayAllowed(d.allow);
      actuators.applyStatus(d.risk.status,d.risk.latched,now);
      static unsigned lastFaults=0;
      unsigned changed=lastFaults^d.missing;
      const char* channel[]={"TEMP","CURRENT","VOLTAGE","SMOKE","FLAME","OIL"};
      for(int i=0;i<6;++i)if(changed&(1u<<i)){
        char msg[24];snprintf(msg,sizeof msg,"%s %s",channel[i],d.missing&(1u<<i)?"UNAVAILABLE":"READY");addEvent(msg);
      }
      lastFaults=d.missing;
      if(d.changed){
        bool lock=d.risk.latched;
        if(tripStore.putBool("trip",lock)!=1||tripStore.getBool("trip",!lock)!=lock){
          storageOk=false;addEvent("TRIP STORAGE FAILED");
          supervisor.restore(now);d=supervisor.step(s,now,true);
        }
        addEvent(d.risk.latched?"TRIP LOCK":"RESET OK");
        if(d.risk.latched&&smsEnabled){
          Incident ev{++incidentId,now,d.risk.risk,s.tempValid,s.tempC,d.risk.reason};
          if(!mailbox.push(ev))addEvent("ALERT QUEUE FULL");
        }
      }
      Reply ack;
      while(xQueueReceive(replies,&ack,0)==pdTRUE)mailbox.finish(ack.tag,ack.ok,now);
      Request request;
      if(smsEnabled&&uxQueueSpacesAvailable(requests)&&mailbox.take(now,request.incident,request.tag))
        if(xQueueSend(requests,&request,0)!=pdTRUE)mailbox.finish(request.tag,false,now);
      auto r=d.risk;
      if(!storageOk)r.reason="Storage fault";
      else if(!watchdogOk)r.reason="Watchdog fault";
      if(r.status!=prevStatus){addEvent(statusName(r.status));prevStatus=r.status;}
      char json[sizeof(statusJson)];
      uint32_t next=seq+1;
      buildStatusJson(json,sizeof json,s,r,scorePercent(inputs(s,supervisor.oilLow)),d.allow,r.latched,next,supervisor.oilLow,d);
      if(xSemaphoreTake(stateMutex,pdMS_TO_TICKS(10))==pdTRUE){
        seq=next;published=f;publishedAt=lastAt;lastReadings=s;relayArmed=d.allow;
        outputMismatch=actuators.relayMismatch();lostAlerts=mailbox.lost;
        flameSnap=f.diag;flameSnapDo=f.digital;snapLatched=r.latched;
        snapResetWaitS=(r.resetWaitMs+999)/1000;
        snapSmsState=mailbox.state();strlcpy(statusJson,json,sizeof statusJson);
        xSemaphoreGive(stateMutex);
      }
    }
    actuators.applyStatus(d.risk.status,d.risk.latched,now);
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
  Serial.println("STSMN V37.1 DC DEMO");
  Preferences relay;
  bool ok=relay.begin("relay",false);
  bool al=ok?relay.getBool("pl2",RELAY_ACTIVE_LOW):RELAY_ACTIVE_LOW;
  if(ok)relay.end();
  pinMode(RELAY_FLIP_PIN,INPUT_PULLUP);
  actuators.begin(al);
  stateMutex=xSemaphoreCreateMutex();readings=xQueueCreate(1,sizeof(Acquisition));
  requests=xQueueCreate(1,sizeof(Request));replies=xQueueCreate(1,sizeof(Reply));
  if(!stateMutex||!readings||!requests||!replies||!ok)failClosed();
  storageOk=tripStore.begin("stsmn",false);
  loadAlertPhone();
  if(storageOk&&tripStore.getBool("trip",false))supervisor.restore(millis());
  bootHold=esp_reset_reason()!=ESP_RST_POWERON;
  bootHoldUntil=millis()+BOOT_HOLD_MS;
  sensors.begin();lastTune=sensors.flameTuning();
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
  server.on("/api/reset", HTTP_POST, handleReset);
  server.on("/api/events", HTTP_GET, handleEvents);
  server.onNotFound(handleNotFound);
  server.begin();

  Serial2.begin(GPS_BAUD, SERIAL_8N1, PIN_GPS_RX, PIN_GPS_TX);
  Serial.println(smsEnabled ? "SMS alerts: ON" : "SMS alerts: OFF (save a number in the app: Settings > Alert number)");

  if(xTaskCreatePinnedToCore(commTask,"stsmn_comm",COMM_TASK_STACK,nullptr,1,nullptr,0)!=pdPASS)addEvent("COMM FAILED");
}
void loop(){
  // BOOT acknowledges a recovered trip or retries a rejected zero. Never changes polarity.
  static bool released=false,holding=false;
  static uint32_t pressed=0;
  if(digitalRead(RELAY_FLIP_PIN)==HIGH){released=true;holding=false;}
  else if(released){
    if(!holding){pressed=millis();holding=true;}
    if(millis()-pressed>=RELAY_FLIP_HOLD_MS){
      released=false;holding=false;
      xSemaphoreTake(stateMutex,portMAX_DELAY);
      if(seq&&!published.zero&&!relayArmed)retryZero=true;
      else if(snapLatched&&snapResetWaitS==0)resetReq=true;
      xSemaphoreGive(stateMutex);
    }
  }
  server.handleClient();delay(2);
}

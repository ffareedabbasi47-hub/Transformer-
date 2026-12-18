#pragma once
#include "supervisor.h"
static void fmtFloat(char* out, size_t n, bool valid, float v, int decimals) {
  if (!valid || isnan(v) || isinf(v)) snprintf(out, n, "null");
  else snprintf(out, n, "%.*f", decimals, v);
}

static void buildStatusJson(char* out, size_t n, const SensorReadings& s, const RiskResult& r, const RiskPct& pc,
                            bool relay, bool alarm, uint32_t seqNo, bool oilLowNow, const Decision& decision) {
  char ps[8],pf[8]; char t[16], v[16], c[16], oil[16], pT[8], pI[8], pV[8];
  auto pctS = [](char* o, size_t sz, int p) { if (p < 0) snprintf(o, sz, "null"); else snprintf(o, sz, "%d", p); };
  pctS(ps,sizeof ps,s.mq2Ready?pc.smoke:-1); pctS(pf,sizeof pf,s.flameState==SS_VALID||s.flame?pc.flame:-1);
  pctS(pT, sizeof(pT), pc.temp); pctS(pI, sizeof(pI), pc.current); pctS(pV, sizeof(pV), pc.voltage);
  fmtFloat(t, sizeof(t), s.tempValid, s.tempC, 1);
  fmtFloat(v, sizeof(v), s.voltageValid, s.voltageV, 2);
  fmtFloat(c, sizeof(c), s.currentValid, s.currentA, 3);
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
    int w=snprintf(out+written-1,n-written+1,",\"protocol\":37,\"flameWritable\":false,\"phase\":\"%s\",\"faultMask\":%u,\"resetReady\":%s,\"sampleMs\":%lu,\"tempSampleMs\":%lu,\"tempKnown\":%s,\"rawMv\":[%d,%d,%d,%d,%d]}",
        decision.phase,decision.missing,decision.resetReady?"true":"false",(unsigned long)s.sampledAt,(unsigned long)s.tempAt,s.tempKnown?"true":"false",
        s.rawCurrent,s.rawVoltage,s.rawSmoke,s.rawFlame,s.rawOil);
    if(w<0||w>=(int)(n-written+1))snprintf(out,n,"{\"error\":\"status overflow\"}");
  }
  if (written < 0 || written >= (int)n) snprintf(out, n, "{\"error\":\"status buffer overflow\"}");
}

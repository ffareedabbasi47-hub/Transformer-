package com.stsmn.monitor.domain

import com.stsmn.monitor.config.AppConfig
import java.util.Locale
import kotlin.math.abs

object SmsAlert {

    fun backupDue(enabled: Boolean, foreground: Boolean, live: Boolean, status: SystemStatus,
                  alreadyQueued: Boolean, lastMs: Long, nowMs: Long, cooldownMs: Long) =
        enabled && foreground && live && status == SystemStatus.EMERGENCY && !alreadyQueued &&
            (lastMs == 0L || nowMs - lastMs >= cooldownMs)

    fun shouldAlert(status: SystemStatus, risk: Int?): Boolean =
        status == SystemStatus.EMERGENCY || (risk ?: 0) >= AppConfig.SMS_RISK_LIMIT

    fun isDue(lastSentMs: Long, nowMs: Long, cooldownMs: Long): Boolean =
        lastSentMs <= 0L || nowMs < lastSentMs || nowMs - lastSentMs >= cooldownMs

    fun shortId(deviceId: String): String = deviceId.trim().removePrefix("STSMN-").uppercase(Locale.US)

    fun dangerSensors(s: StsmnStatus): List<String> = buildList {
        val limit = AppConfig.SMS_SENSOR_DANGER_PCT
        s.temperature?.let { if ((s.tempPct ?: 0) >= limit) add("Temperature " + f1(it) + "C") }
        s.current?.let { if ((s.currentPct ?: 0) >= limit) add("Current " + f2(abs(it)) + "A") }
        s.voltage?.let { if ((s.voltagePct ?: 0) >= limit) add("Voltage " + f1(it) + "V") }
        if (s.smoke == true || (s.smokePct ?: 0) >= AppConfig.SMOKE_ALERT_PCT) add("Gas/Smoke")
        if (s.flame == true || (s.flamePct ?: 0) >= limit) add("Flame")
        val oil = s.oilLevel
        if (s.oilLow || (oil != null && oil < AppConfig.OIL_LOW_PERCENT)) add(if (oil != null) "Oil Level $oil%" else "Oil Level")
    }

    fun message(s: StsmnStatus): String = buildString {
        append("STSMN ALERT ").append(shortId(s.deviceId)).append(": ")
        append(if (s.status == SystemStatus.EMERGENCY) "EMERGENCY" else "HIGH RISK")
        append(". Risk ").append(s.risk).append("/100.")
        val d = dangerSensors(s)
        append(" Danger: ").append(if (d.isEmpty()) "check app" else d.joinToString(", ")).append(".")
        append(if (s.relay) " Relay command ON." else " Relay command OFF.")
    }

    fun basicMessage(id: String, status: SystemStatus, risk: Int?, supplyCut: Boolean?): String = buildString {
        append("STSMN ALERT ").append(shortId(id)).append(": ")
        append(if (status == SystemStatus.EMERGENCY) "EMERGENCY" else "HIGH RISK")
        append(". Risk ").append(risk ?: "?").append("/100.")
        if (supplyCut == true) append(" Relay command OFF.")
    }

    private fun f1(v: Double) = String.format(Locale.US, "%.1f", v)
    private fun f2(v: Double) = String.format(Locale.US, "%.2f", v)
}

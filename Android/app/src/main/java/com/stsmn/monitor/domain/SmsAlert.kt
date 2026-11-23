package com.stsmn.monitor.domain

import com.stsmn.monitor.config.AppConfig
import java.util.Locale
import kotlin.math.abs

object SmsAlert {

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
        if (s.smoke || (s.smokePct ?: 0) >= limit) add("Gas/Smoke")
        if (s.flame || (s.flamePct ?: 0) >= limit) add("Flame")
        val oil = s.oilLevel
        if (s.oilLow || (oil != null && oil < AppConfig.OIL_LOW_PERCENT)) add(if (oil != null) "Oil Level $oil%" else "Oil Level")
    }

    data class AlertLocation(val lat: Double, val lng: Double, val label: String)

    fun message(s: StsmnStatus, loc: AlertLocation?, nowMs: Long): String = buildString {
        val limit = AppConfig.SMS_SENSOR_DANGER_PCT
        val danger = dangerSensors(s)
        append("STSMN ALERT ").append(shortId(s.deviceId)).append('\n')
        append(if (s.status == SystemStatus.EMERGENCY) "EMERGENCY" else "HIGH RISK")
        append(" | Risk ").append(s.risk).append("/100\n")
        append("Danger: ").append(if (danger.isEmpty()) "check app" else danger.joinToString(", ") { it.substringBefore(' ') }).append('\n')
        append("Temp: ").append(s.temperature?.let { f1(it) + "C" } ?: "N/A").append(flag(s.tempPct, limit)).append('\n')
        append("Current: ").append(s.current?.let { f2(abs(it)) + "A" } ?: "N/A").append(flag(s.currentPct, limit)).append('\n')
        append("Voltage: ").append(s.voltage?.let { f1(it) + "V" } ?: "N/A").append(flag(s.voltagePct, limit)).append('\n')
        append("Gas/Smoke: ").append(if (s.smoke) "DETECTED" else "Normal").append('\n')
        append("Flame: ").append(if (s.flame) "DETECTED" else "Normal").append('\n')
        append("Oil: ").append(s.oilLevel?.let { "$it%" } ?: "N/A").append(if (s.oilLow) " LOW" else "").append('\n')
        append("Supply: ").append(if (s.relay) "ON" else "CUT OFF").append('\n')
        val why = ascii(s.reason).trim()
        if (why.isNotEmpty() && !why.equals("OK", ignoreCase = true)) append("Cause: ").append(why.take(60)).append('\n')
        if (loc != null) {
            append("Location: ").append(loc.label).append(' ').append(coord(loc.lat)).append(',').append(coord(loc.lng)).append('\n')
            append("https://maps.google.com/?q=").append(coord(loc.lat)).append(',').append(coord(loc.lng)).append('\n')
        } else append("Location: not available\n")
        append("Open STSMN app: ").append(AppConfig.APP_LINK_SCHEME).append(shortId(s.deviceId)).append('\n')
        if (AppConfig.APP_DOWNLOAD_URL.isNotBlank()) append("Get app: ").append(AppConfig.APP_DOWNLOAD_URL).append('\n')
        append("Time: ").append(stamp(nowMs))
    }

    private fun flag(pct: Int?, limit: Int) = if ((pct ?: 0) >= limit) " DANGER" else ""
    private fun ascii(t: String) = t.map { if (it.code in 32..126) it else '?' }.joinToString("")
    private fun coord(v: Double) = String.format(Locale.US, "%.5f", v)
    private fun stamp(ms: Long): String = java.text.SimpleDateFormat("dd-MMM HH:mm", Locale.US).format(java.util.Date(ms))

    fun basicMessage(id: String, status: SystemStatus, risk: Int?, supplyCut: Boolean?): String = buildString {
        append("STSMN ALERT ").append(shortId(id)).append(": ")
        append(if (status == SystemStatus.EMERGENCY) "EMERGENCY" else "HIGH RISK")
        append(". Risk ").append(risk ?: "?").append("/100.")
        if (supplyCut == true) append(" Supply cut off.")
    }

    private fun f1(v: Double) = String.format(Locale.US, "%.1f", v)
    private fun f2(v: Double) = String.format(Locale.US, "%.2f", v)
}

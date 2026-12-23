package com.stsmn.monitor.domain

import com.stsmn.monitor.config.AppConfig

enum class AlertLevel { INFO, WARNING, CRITICAL }

data class ActiveAlert(val level: AlertLevel, val title: String, val detail: String)

object AlertBuilder {
    fun build(live: LiveSnapshot): List<ActiveAlert> {
        val alerts = mutableListOf<ActiveAlert>()
        val s = live.status
        when (live.connection) {
            ConnectionState.STALE -> alerts += ActiveAlert(
                AlertLevel.CRITICAL, "Data is stale", "No fresh packet for ${(live.packetAgeMs ?: 0) / 1000}s. Values are not live.")
            ConnectionState.ERROR -> alerts += ActiveAlert(
                AlertLevel.CRITICAL, "ESP32 unreachable", live.lastError ?: "Repeated network failures. Retrying…")
            ConnectionState.CONNECTING -> alerts += ActiveAlert(
                AlertLevel.INFO, "Connecting…", "Waiting for the first valid packet.")
            ConnectionState.IDLE -> alerts += ActiveAlert(
                AlertLevel.INFO, "Not connected", "Tap Connect to start monitoring.")
            ConnectionState.LIVE -> Unit
        }
        if (live.isLive && s != null) {
            when (s.status) {
                SystemStatus.EMERGENCY -> alerts += ActiveAlert(
                    AlertLevel.CRITICAL, "EMERGENCY", "Risk ${s.risk}/100. Relay command ${if (s.relay) "ON" else "OFF"}. ${s.reason}")
                SystemStatus.WARNING -> alerts += ActiveAlert(
                    AlertLevel.WARNING, s.phaseLabel.ifBlank { "Warning" }, "${s.reason} · Risk ${s.risk}/100.")
                SystemStatus.INVALID, SystemStatus.SAFE -> Unit
            }
            if (s.flame == true) alerts += ActiveAlert(AlertLevel.CRITICAL, "Flame detected", "Flame sensor is active.")
            if (s.smoke == true) alerts += ActiveAlert(if (s.status == SystemStatus.SAFE) AlertLevel.INFO else AlertLevel.WARNING, "Smoke / gas detected", "MQ-2 indicator is active (demo sensor).")
            val oil = s.oilLevel
            if (oil != null && oil < AppConfig.OIL_LOW_PERCENT) {
                alerts += ActiveAlert(if (s.status == SystemStatus.SAFE) AlertLevel.INFO else AlertLevel.WARNING, "Oil level low", "Demo level sensor reads $oil%.")
            }
            s.invalidSensors().forEach {
                alerts += ActiveAlert(AlertLevel.INFO, "$it unavailable", "Sensor value is missing or out of range.")
            }
        }
        live.anomalies.forEach { alerts += ActiveAlert(AlertLevel.CRITICAL, "Relay fault", it) }
        return alerts
    }
}

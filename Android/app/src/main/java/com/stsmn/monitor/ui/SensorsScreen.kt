package com.stsmn.monitor.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.LinearProgressIndicator
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import kotlinx.coroutines.launch
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.alpha
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.stsmn.monitor.config.AppConfig
import com.stsmn.monitor.domain.LiveSnapshot
import com.stsmn.monitor.domain.StsmnStatus
import com.stsmn.monitor.domain.VoltageLevel
import com.stsmn.monitor.domain.VoltageState

private data class SensorRow(
    val name: String,
    val value: String,
    val valid: Boolean,
    val fraction: Float?,
    val rangeText: String,
    val accent: Color,
    val trend: List<Double?> = emptyList(),
    val percentChart: Boolean = false,
)

@Composable
fun SensorsScreen(live: LiveSnapshot, inspect: suspend (String) -> String) {
    val scope = androidx.compose.runtime.rememberCoroutineScope()
    val result = androidx.compose.runtime.remember(live.host, live.isLive) { androidx.compose.runtime.mutableStateOf("") }
    val busy = androidx.compose.runtime.remember { androidx.compose.runtime.mutableStateOf(false) }
    val s = live.status
    val dimmed = !live.isLive
    val volt = s?.voltage?.let { VoltageLevel.of(it) }
    val rows: List<SensorRow> = if (s == null) emptyList() else listOf(
        SensorRow("Temperature (DS18B20)", fmtTemp(s.temperature), s.temperature != null,
            s.temperature?.let { rangeFraction(it, 0.0, 125.0) }, "0 – 125 °C", StsmnColors.Warning, live.recent.map { it.temperature }),
        SensorRow("Voltage (0–25 V module)", fmtVolt(s.voltage), s.voltage != null,
            s.voltage?.let { rangeFraction(it, AppConfig.VOLTAGE_MIN_V, AppConfig.VOLTAGE_MAX_V) }, volt?.detail ?: "8 – 9 V = poora",
            if (volt == null || volt.state == VoltageState.FULL) StsmnColors.Safe else StsmnColors.Warning, live.recent.map { it.voltage }),
        SensorRow("Current (ACS712 30A)", fmtAmp(s.current), s.current != null,
            s.current?.let { rangeFraction(Math.abs(it), 0.0, AppConfig.CURRENT_CRIT_A) }, "Warning 4 A · Emergency 6 A", StsmnColors.Info, live.recent.map { it.current }),
        SensorRow("Smoke / gas (MQ-2)", signalText(s.smokePct, s.smoke, "DETECTED", "Normal", AppConfig.SMOKE_ALERT_PCT), s.smoke != null, s.smokePct?.let { it / 100f }, "Signal strength (0 – 100 %)",
            if (s.smoke == true || (s.smokePct ?: 0) >= AppConfig.SMOKE_ALERT_PCT) StsmnColors.Warning else StsmnColors.Safe,
            pctTrend(live.recent) { it.smokePct }, percentChart = true),
        SensorRow("Flame sensor", signalText(s.flamePct, s.flame, "DETECTED", "None", AppConfig.FLAME_WARN_PCT), s.flame != null, s.flamePct?.let { it / 100f }, "Signal strength (0 – 100 %)",
            if (s.flame == true || (s.flamePct ?: 0) >= AppConfig.FLAME_WARN_PCT) StsmnColors.Emergency else StsmnColors.Safe,
            pctTrend(live.recent) { it.flamePct }, percentChart = true),
        SensorRow("Oil level (water demo)", fmtOil(s.oilLevel), s.oilLevel != null,
            s.oilLevel?.let { it / 100f },
            "Low below ${AppConfig.OIL_LOW_PERCENT} %",
            if ((s.oilLevel ?: 100) < AppConfig.OIL_LOW_PERCENT) StsmnColors.Warning else StsmnColors.Safe,
            live.recent.map { it.oilLevel?.toDouble() }),
    )

    Column(
        Modifier.fillMaxSize().verticalScroll(rememberScrollState()).padding(16.dp).padding(bottom = LocalBottomInset.current),
        verticalArrangement = Arrangement.spacedBy(12.dp),
    ) {
        ScreenTitle("Sensor Data", "Exact readings, validity and the last ${AppConfig.TREND_POINTS} samples")
        if (s == null) {
            AppCard { Text("No data yet. Connect to the ESP32 first.", color = MaterialTheme.colorScheme.onSurfaceVariant) }
        } else {
            if (dimmed) {
                AppCard(container = StsmnColors.Warning.copy(alpha = 0.14f)) {
                    Text("Last known values (${fmtAge(live.packetAgeMs)}) – not live.", color = StsmnColors.Warning, fontWeight = FontWeight.Bold)
                }
            }
            if (s.sensorStates.isNotEmpty()) AppCard {
                Text("Channel health", fontWeight = FontWeight.Bold)
                s.sensorStates.forEach { (name, state) ->
                    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                        Column(Modifier.weight(1f)) {
                            Text(name.replaceFirstChar { it.uppercase() }, fontWeight = FontWeight.SemiBold)
                            Text(state.replace('_', ' '), fontSize = 12.sp)
                        }
                        androidx.compose.material3.TextButton(enabled = live.isLive && !live.viaBluetooth && !busy.value, onClick = {
                            busy.value = true
                            scope.launch {
                                try { result.value = inspect(name) }
                                finally { busy.value = false }
                            }
                        }) { Text("Read") }
                    }
                }
            }
            if (result.value.isNotBlank() && live.isLive) AppCard {
                Text("Last requested snapshot", fontWeight = FontWeight.Bold)
                Text(result.value)
            }
            rows.forEach { SensorCard(it, dimmed) }
            SignalCard(s, dimmed)
            AppCard {
                InfoRow("Device", "${s.deviceId} · fw ${s.fw}")
                InfoRow("ESP32 uptime", fmtUptime(s.uptimeMs))
            }
        }
    }
}

private fun pctTrend(recent: List<StsmnStatus>, pick: (StsmnStatus) -> Int?): List<Double?> {
    val v = recent.map { pick(it)?.toDouble() }
    return if (v.any { it != null }) v else emptyList()
}

private fun signalText(pct: Int?, on: Boolean?, onText: String, offText: String, alertPct: Int): String = when {
    on == null -> "Unavailable"
    on -> onText
    pct == null -> offText
    pct <= 0 && !on -> offText
    pct < alertPct -> "$offText ($pct %)"
    else -> "$pct %  high"
}

private fun rangeFraction(v: Double, min: Double, max: Double): Float =
    ((v - min) / (max - min)).toFloat().coerceIn(0f, 1f)

@Composable
private fun SensorCard(r: SensorRow, dimmed: Boolean) {
    AppCard {
        Column(Modifier.alpha(if (dimmed) 0.5f else 1f), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween, verticalAlignment = Alignment.CenterVertically) {
                Text(r.name, fontSize = 14.sp, color = MaterialTheme.colorScheme.onSurfaceVariant)
                if (r.valid) Pill("VALID", StsmnColors.Safe) else Pill("UNAVAILABLE", StsmnColors.Warning)
            }
            Text(r.value, fontSize = 28.sp, fontWeight = FontWeight.Bold, color = if (r.valid) r.accent else StsmnColors.Stale)
            if (r.trend.isNotEmpty()) Sparkline(
                r.trend, if (r.valid) r.accent else StsmnColors.Stale,
                fixedMin = if (r.percentChart) 0.0 else null, fixedMax = if (r.percentChart) 100.0 else null,
            )
            else if (r.fraction != null && r.valid) {
                LinearProgressIndicator(progress = { r.fraction }, modifier = Modifier.fillMaxWidth(), color = r.accent)
            }
            if (r.percentChart && r.trend.isNotEmpty()) {
                Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
                    Text("0 %", fontSize = 11.sp, color = MaterialTheme.colorScheme.onSurfaceVariant)
                    Text("100 %", fontSize = 11.sp, color = MaterialTheme.colorScheme.onSurfaceVariant)
                }
            }
            Text(r.rangeText, fontSize = 12.sp, color = MaterialTheme.colorScheme.onSurfaceVariant)
        }
    }
}

@Composable
private fun SignalCard(s: StsmnStatus?, dimmed: Boolean) {
    if (s == null) return
    val rows = listOf(
        "Fire (flame)" to s.flamePct, "Smoke / gas" to s.smokePct, "Temperature" to s.tempPct,
        "Current" to s.currentPct, "Voltage" to s.voltage?.let { VoltageLevel.of(it).percent },
    )
    if (rows.all { it.second == null }) return
    AppCard {
        Text("Signal strength", fontWeight = FontWeight.Bold)
        Text(
            if (dimmed) "Last known values - NOT live." else "Voltage me level dikhta hai (8 V = 100 %). Baaki me danger ka percent.",
            fontSize = 12.sp, color = MaterialTheme.colorScheme.onSurfaceVariant,
        )
        rows.forEach { (label, pct) ->
            val level = if (label == "Voltage") s.voltage?.let { VoltageLevel.of(it) } else null
            val alertPct = when (label) {
                "Smoke / gas" -> AppConfig.SMOKE_ALERT_PCT
                "Fire (flame)" -> AppConfig.FLAME_WARN_PCT
                else -> null
            }
            val (word, color) = when {
                level != null -> level.word to (if (level.state == VoltageState.FULL) StsmnColors.Safe else StsmnColors.Warning)
                pct == null -> "no data / not fitted" to StsmnColors.Stale
                alertPct != null && pct < alertPct -> "normal" to StsmnColors.Safe
                alertPct != null -> "high" to StsmnColors.Emergency
                pct <= 0 -> "none" to StsmnColors.Safe
                pct < 34 -> "weak" to StsmnColors.Warning
                pct < 67 -> "medium" to StsmnColors.Warning
                else -> "strong" to StsmnColors.Emergency
            }
            Row(Modifier.fillMaxWidth().padding(top = 10.dp), horizontalArrangement = Arrangement.SpaceBetween) {
                Text(label, fontSize = 14.sp)
                Text(if (pct == null) "-" else "$pct%  $word", fontSize = 14.sp, fontWeight = FontWeight.SemiBold, color = color)
            }
            LinearProgressIndicator(
                progress = { (pct ?: 0) / 100f },
                color = color, modifier = Modifier.fillMaxWidth().padding(top = 4.dp),
            )
            if (level != null) Text(level.detail, fontSize = 12.sp, color = color)
        }
    }
}

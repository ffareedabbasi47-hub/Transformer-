package com.stsmn.monitor.domain

import com.stsmn.monitor.config.AppConfig
import java.util.Locale
import kotlin.math.roundToInt

enum class VoltageState { LOW, FULL, HIGH }

data class VoltageLevel(val state: VoltageState, val percent: Int, val differenceV: Double) {
    val word: String get() = when (state) {
        VoltageState.LOW -> "Kam"
        VoltageState.FULL -> "Poora"
        VoltageState.HIGH -> "Zyada"
    }
    val detail: String get() = when (state) {
        VoltageState.LOW -> String.format(Locale.US, "%.2f V kam (%d%% kam)", differenceV, 100 - percent)
        VoltageState.FULL -> "Voltage poora hai (8 - 9 V)"
        VoltageState.HIGH -> String.format(Locale.US, "%.2f V zyada", differenceV)
    }

    companion object {
        fun of(volts: Double): VoltageLevel {
            val percent = (volts / AppConfig.VOLTAGE_FULL_MIN_V * 100.0).roundToInt().coerceIn(0, 100)
            return when {
                volts < AppConfig.VOLTAGE_FULL_MIN_V ->
                    VoltageLevel(VoltageState.LOW, percent.coerceAtMost(99), AppConfig.VOLTAGE_FULL_MIN_V - volts)
                volts > AppConfig.VOLTAGE_FULL_MAX_V + AppConfig.VOLTAGE_HIGH_MARGIN_V ->
                    VoltageLevel(VoltageState.HIGH, 100, volts - AppConfig.VOLTAGE_FULL_MAX_V)
                else -> VoltageLevel(VoltageState.FULL, 100, 0.0)
            }
        }
    }
}

package com.stsmn.monitor.domain

import com.stsmn.monitor.config.AppConfig
import org.json.JSONException
import org.json.JSONObject
import kotlin.math.roundToInt

sealed interface ParseResult {
    data class Valid(val status: StsmnStatus, val anomalies: List<String>) : ParseResult
    data class Invalid(val reason: String) : ParseResult
}

object StatusParser {
    private const val MAX_PACKET_CHARS = 4096

    private class FieldError(message: String) : Exception(message)

    fun parse(raw: String): ParseResult {
        if (raw.isBlank() || raw.length > MAX_PACKET_CHARS) return ParseResult.Invalid("Packet khali ya bahut bada hai")
        val obj = try {
            JSONObject(raw)
        } catch (e: JSONException) {
            return ParseResult.Invalid("JSON kharab hai")
        }
        return try {
            val temperature = obj.sensor("temperature", AppConfig.TEMP_MIN_C, AppConfig.TEMP_MAX_C)
            val voltage = obj.sensor("voltage", AppConfig.VOLTAGE_MIN_V, AppConfig.VOLTAGE_MAX_V)
            val current = obj.sensor("current", AppConfig.CURRENT_MIN_A, AppConfig.CURRENT_MAX_A)
            val oil = obj.sensor("oilLevel", 0.0, 100.0)
            val statusText = obj.str("status", 16)
            val status = SystemStatus.parse(statusText) ?: throw FieldError("Status samajh nahi aaya: '$statusText'")
            val relay = obj.bool("relay")

            val pctObj = obj.optJSONObject("pct")
            fun pct(key: String): Int? {
                val v = pctObj?.opt(key)
                if (v !is Number) return null
                val d = v.toDouble()
                return if (d.isNaN() || d < 0.0 || d > 100.0) null else d.roundToInt()
            }
            val protocol = if (obj.has("protocol")) obj.long("protocol", 0, 10000).toInt() else 0
            val modern = protocol >= 37 || obj.has("phase") || obj.has("faultMask")
            val phase = if (modern) obj.str("phase", 32) else ""
            val mask = if (modern) obj.long("faultMask", 0, 63).toInt() else 0
            val states = obj.optJSONObject("sensors")
            val keys = listOf("temp","current","voltage","smoke","flame","oil")
            val sensorStates = if (states == null) emptyMap() else keys.associateWith { states.str(it, 32) }
            fun signal(key: String): Boolean? =
                if (obj.has(key) && obj.isNull(key)) null else obj.bool(key)
            val smoke = signal("smoke")
            val flame = signal("flame")
            val packet = StsmnStatus(
                deviceId = obj.str("deviceId", 32),
                fw = obj.str("fw", 16),
                uptimeMs = obj.long("uptime", 0L, 9_000_000_000_000_000L),
                temperature = temperature,
                voltage = voltage,
                current = current,
                currentEstimate = if (current == null && mask and 2 != 0)
                    obj.optDouble("currentEstimate", Double.NaN).takeIf { it.isFinite() && it in 0.0..30.0 } else null,
                currentNoiseA = obj.optDouble("currentNoiseA",Double.NaN).takeIf { it.isFinite() && it >= 0 },
                smoke = smoke,
                flame = flame,
                oilLevel = oil?.roundToInt(),
                risk = obj.long("risk", 0L, 100L).toInt(),
                status = status,
                relay = relay,
                alarm = obj.bool("alarm"),
                seq = obj.long("seq", 0L, 9_000_000_000_000_000L),
                smokePct = pct("smoke").takeIf { smoke != null }, flamePct = pct("flame").takeIf { flame != null }, tempPct = pct("temp"),
                currentPct = pct("current"), voltagePct = pct("voltage"),
                protocol = protocol, phase = phase, faultMask = mask, sensorStates = sensorStates,
                resetReady = modern && obj.bool("resetReady"),
                flameWritable = !modern && obj.optBoolean("flameWritable", true),
                trips = obj.optInt("trips", 0).coerceAtLeast(0),
                latched = obj.optBoolean("latched", false), resetWaitS = obj.optInt("resetWaitS", 0).coerceIn(0, 3600),
                oilLow = obj.optBoolean("oilLow", false), uncalibrated = obj.optBoolean("uncal", false), reason = obj.optString("reason", "").take(40),
            )
            val anomalies = buildList {
                if (status == SystemStatus.EMERGENCY && relay) add("Relay fault: EMERGENCY but relay command is ON")
            }
            ParseResult.Valid(packet, anomalies)
        } catch (e: FieldError) {
            ParseResult.Invalid(e.message ?: "Field galat hai")
        }
    }

    private fun JSONObject.str(key: String, maxLen: Int): String {
        val v = opt(key)
        if (v !is String || v.isBlank() || v.length > maxLen) throw FieldError("Field '$key' nahi hai ya galat hai")
        return v
    }

    private fun JSONObject.bool(key: String): Boolean {
        val v = opt(key)
        if (v !is Boolean) throw FieldError("Field '$key' true/false hona chahiye")
        return v
    }

    private fun JSONObject.long(key: String, min: Long, max: Long): Long {
        val v = opt(key)
        if (v !is Number) throw FieldError("Field '$key' nahi hai ya number nahi hai")
        val d = v.toDouble()
        if (d.isNaN() || d != Math.floor(d) || d < min.toDouble() || d > max.toDouble()) {
            throw FieldError("Field '$key' range ke bahar hai")
        }
        return v.toLong()
    }

    private fun JSONObject.sensor(key: String, min: Double, max: Double): Double? {
        if (!has(key)) throw FieldError("Field '$key' nahi hai")
        val v = opt(key)
        if (v == null || v == JSONObject.NULL) return null
        if (v !is Number) throw FieldError("Field '$key' number ya null hona chahiye")
        val d = v.toDouble()
        if (d.isNaN() || d.isInfinite() || d < min || d > max) return null
        return d
    }
}

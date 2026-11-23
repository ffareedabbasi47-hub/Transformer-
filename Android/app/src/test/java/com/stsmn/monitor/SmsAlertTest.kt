package com.stsmn.monitor

import com.stsmn.monitor.domain.SmsAlert
import com.stsmn.monitor.domain.StsmnStatus
import com.stsmn.monitor.domain.SystemStatus
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class SmsAlertTest {
    private fun st(
        status: SystemStatus = SystemStatus.EMERGENCY, risk: Int = 92, temp: Double? = 25.0, cur: Double? = 0.0, volt: Double? = 3.7,
        smoke: Boolean = false, flame: Boolean = false, oil: Int? = 60, relay: Boolean = false,
        tempPct: Int? = 0, curPct: Int? = 0, voltPct: Int? = 0, smokePct: Int? = 0, flamePct: Int? = 0, oilLow: Boolean = false,
    ) = StsmnStatus(
        deviceId = "TR-001", fw = "1.0.0", uptimeMs = 1000, temperature = temp, voltage = volt, current = cur, smoke = smoke, flame = flame,
        oilLevel = oil, risk = risk, status = status, relay = relay, alarm = true, seq = 1,
        smokePct = smokePct, flamePct = flamePct, tempPct = tempPct, currentPct = curPct, voltagePct = voltPct, oilLow = oilLow,
    )

    @Test fun triggersOnEmergencyOrRiskLimit() {
        assertTrue(SmsAlert.shouldAlert(SystemStatus.EMERGENCY, 10))
        assertTrue(SmsAlert.shouldAlert(SystemStatus.WARNING, 80))
        assertFalse(SmsAlert.shouldAlert(SystemStatus.WARNING, 79))
        assertFalse(SmsAlert.shouldAlert(SystemStatus.SAFE, 5))
    }

    @Test fun cooldownBlocksUntilElapsed() {
        val cd = 5 * 60_000L
        assertTrue(SmsAlert.isDue(0L, 1_000L, cd))
        assertFalse(SmsAlert.isDue(1_000L, 1_000L + cd - 1, cd))
        assertTrue(SmsAlert.isDue(1_000L, 1_000L + cd, cd))
        assertTrue(SmsAlert.isDue(10_000L, 5_000L, cd))
    }

    private val loc = SmsAlert.AlertLocation(26.8467, 80.9462, "GPS(8 sats)")

    @Test fun messageHasAllSensorsLocationAndTime() {
        val m = SmsAlert.message(st(temp = 78.0, tempPct = 100, cur = 0.4, curPct = 100, flame = true, flamePct = 90), loc, 1_700_000_000_000L)
        assertTrue(m.contains("STSMN ALERT TR-001"))
        assertTrue(m.contains("EMERGENCY | Risk 92/100"))
        assertTrue(m.contains("Danger: Temperature, Current, Flame"))
        assertTrue(m.contains("Temp: 78.0C DANGER"))
        assertTrue(m.contains("Current: 0.40A DANGER"))
        assertTrue(m.contains("Voltage: 3.7V"))
        assertTrue(m.contains("Gas/Smoke: Normal"))
        assertTrue(m.contains("Flame: DETECTED"))
        assertTrue(m.contains("Oil: 60%"))
        assertTrue(m.contains("Supply: CUT OFF"))
        assertTrue(m.contains("Location: GPS(8 sats) 26.84670,80.94620"))
        assertTrue(m.contains("https://maps.google.com/?q=26.84670,80.94620"))
        assertTrue(m.contains("Open STSMN app: stsmn://open/TR-001"))
        assertTrue(m.contains("Time: "))
    }

    @Test fun missingSensorsAndLocationAreStated() {
        val m = SmsAlert.message(st(temp = null, cur = null, volt = null, oil = null), null, 0L)
        assertTrue(m.contains("Temp: N/A"))
        assertTrue(m.contains("Current: N/A"))
        assertTrue(m.contains("Voltage: N/A"))
        assertTrue(m.contains("Oil: N/A"))
        assertTrue(m.contains("Location: not available"))
    }

    @Test fun gasVoltageAndOilAreListed() {
        val d = SmsAlert.dangerSensors(st(smoke = true, smokePct = 70, volt = 12.0, voltPct = 80, oil = 20, oilLow = true))
        assertEquals(listOf("Voltage 12.0V", "Gas/Smoke", "Oil Level 20%"), d)
    }

    @Test fun noDangerSensorFallsBackToCheckApp() {
        assertTrue(SmsAlert.message(st(risk = 85, status = SystemStatus.WARNING), null, 0L).contains("Danger: check app"))
    }

    @Test fun messageIsAscii() {
        assertTrue(SmsAlert.message(st(temp = 80.0, tempPct = 100), loc, 0L).all { it.code < 128 })
    }
}

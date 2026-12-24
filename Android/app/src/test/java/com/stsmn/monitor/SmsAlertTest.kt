package com.stsmn.monitor

import com.stsmn.monitor.domain.SmsAlert
import com.stsmn.monitor.domain.StsmnStatus
import com.stsmn.monitor.domain.SystemStatus
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class SmsAlertTest {
    @Test fun backupNeedsConsentAndLiveEmergency() {
        fun due(enabled:Boolean=true, foreground:Boolean=true, live:Boolean=true, status:SystemStatus=SystemStatus.EMERGENCY) =
            SmsAlert.backupDue(enabled,foreground,live,status,false,0,500000,300000)
        assertTrue(due())
        assertFalse(due(enabled=false))
        assertFalse(due(foreground=false))
        assertFalse(due(live=false))
        for (s in listOf(SystemStatus.SAFE,SystemStatus.WARNING,SystemStatus.INVALID)) assertFalse(due(status=s))
        assertFalse(com.stsmn.monitor.data.AppSettings().smsEnabled)
    }

    @Test fun backupSuppressesDuplicatesAndClockRollback() {
        fun due(queued:Boolean, now:Long) =
            SmsAlert.backupDue(true,true,true,SystemStatus.EMERGENCY,queued,100000,now,300000)
        assertFalse(due(true,900000))
        assertFalse(due(false,90000))
        assertFalse(due(false,399999))
        assertTrue(due(false,400000))
    }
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

    @Test fun messageNamesDeviceRiskAndDangerSensors() {
        val m = SmsAlert.message(st(temp = 78.0, tempPct = 100, cur = 0.4, curPct = 100, flame = true, flamePct = 90))
        assertTrue(m.contains("TR-001"))
        assertTrue(m.contains("Risk 92/100"))
        assertTrue(m.contains("Temperature 78.0C"))
        assertTrue(m.contains("Current 0.40A"))
        assertTrue(m.contains("Flame"))
        assertFalse(m.contains("Voltage"))
        assertTrue(m.contains("Relay command OFF"))
    }

    @Test fun gasVoltageAndOilAreListed() {
        val d = SmsAlert.dangerSensors(st(smoke = true, smokePct = 70, volt = 12.0, voltPct = 80, oil = 20, oilLow = true))
        assertEquals(listOf("Voltage 12.0V", "Gas/Smoke", "Oil Level 20%"), d)
    }

    @Test fun noDangerSensorFallsBackToCheckApp() {
        assertTrue(SmsAlert.message(st(risk = 85, status = SystemStatus.WARNING)).contains("Danger: check app."))
    }

    @Test fun messageIsAscii() {
        assertTrue(SmsAlert.message(st(temp = 80.0, tempPct = 100)).all { it.code < 128 })
    }
}

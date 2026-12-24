package com.stsmn.monitor

import com.stsmn.monitor.domain.VoltageLevel
import com.stsmn.monitor.domain.VoltageState
import org.junit.Assert.assertEquals
import org.junit.Test

class VoltageLevelTest {
    @Test fun lowShowsHowMuchIsMissing() {
        val v = VoltageLevel.of(6.0)
        assertEquals(VoltageState.LOW, v.state)
        assertEquals(75, v.percent)
        assertEquals(2.0, v.differenceV, 0.001)
    }

    @Test fun eightToNineIsFull() {
        assertEquals(VoltageState.FULL, VoltageLevel.of(8.0).state)
        assertEquals(VoltageState.FULL, VoltageLevel.of(9.0).state)
    }

    @Test fun aboveRangeIsHigh() { assertEquals(VoltageState.HIGH, VoltageLevel.of(9.5).state) }
}

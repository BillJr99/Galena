package com.billmongan.galena.flasher

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class SerialDriversTest {
    @Test fun cdcAcceptsRefusedLineCoding() {
        // A refused SET_LINE_CODING returns -1; CDC still opens at the requested rate.
        assertTrue(SerialDrivers.setupResultOk(SerialDriver.CdcAcm, -1, 7))
        assertTrue(SerialDrivers.setupResultOk(SerialDriver.CdcAcm, 7, 7))
    }

    @Test fun ftdiRejectsRefusedTransfer() {
        assertFalse(SerialDrivers.setupResultOk(SerialDriver.FTDI, -1, 0))
        assertTrue(SerialDrivers.setupResultOk(SerialDriver.FTDI, 0, 0))
    }
}

package com.billmongan.galena.flasher

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class UsbIdTableTest {
    @Test fun knownIdsChooseTheirDriver() {
        assertEquals(SerialDriver.CH340, UsbIdTable.driverFor(0x1a86, 0x7523))
        assertEquals(SerialDriver.CH340, UsbIdTable.driverFor(0x1a86, 0x5523))
        assertEquals(SerialDriver.CP21XX, UsbIdTable.driverFor(0x10c4, 0xea60))
        assertEquals(SerialDriver.CP21XX, UsbIdTable.driverFor(0x10c4, 0xea71))
        assertEquals(SerialDriver.FTDI, UsbIdTable.driverFor(0x0403, 0x6001))
        assertEquals(SerialDriver.FTDI, UsbIdTable.driverFor(0x0403, 0x6015))
        assertEquals(SerialDriver.PROLIFIC, UsbIdTable.driverFor(0x067b, 0x2303))
        assertEquals(SerialDriver.PROLIFIC, UsbIdTable.driverFor(0x067b, 0x23a3))
    }

    @Test fun unknownIdsHaveNoDriverAndFallBackToCdcAcm() {
        assertNull(UsbIdTable.driverFor(0x1234, 0x5678))
        assertEquals(SerialDriver.CdcAcm, UsbIdTable.driverForOrDefault(0x1234, 0x5678))
        assertEquals(SerialDriver.CdcAcm, UsbIdTable.driverForOrDefault(0x1a86, 0x0000))
    }

    @Test fun prolificHxnIsChosenByProductId() {
        assertTrue(UsbIdTable.isProlificHxn(0x23a3))
        assertTrue(UsbIdTable.isProlificHxn(0x23f3))
        assertFalse(UsbIdTable.isProlificHxn(0x2303))
    }

    @Test fun cdcAcmSetupIsOneSetLineCodingTransfer() {
        val coding = byteArrayOf(0x00, 0xC2.toByte(), 0x01, 0x00, 0, 0, 8)
        assertEquals(
            listOf(SetupTransfer(0x21, 0x20, 0, 0, coding, 1000)),
            SerialDrivers.setupSteps(SerialDriver.CdcAcm),
        )
    }

    @Test fun ch340SetupRunsInitThenOpenThenTargetBaud() {
        val steps = SerialDrivers.setupSteps(SerialDriver.CH340, baudRate = 115200)
        // initialize() starts with the 0x5f read and the 0xa1 write.
        assertEquals(SetupTransfer(0xc0, 0x5f, 0, 0, ByteArray(2), 5000), steps[0])
        assertEquals(SetupTransfer(0x40, 0xa1, 0, 0, null, 5000), steps[1])
        // open() sets 9600 baud, then flow control NONE.
        assertEquals(SetupTransfer(0x40, 0x9a, 0x2727, 0x0000, null, 5000), steps[steps.size - 4])
        // setParameters() ends with the target baud, then the 8N1 line control byte.
        assertEquals(SetupTransfer(0x40, 0x9a, 0x1312, 0xcc83, null, 5000), steps[steps.size - 3])
        assertEquals(SetupTransfer(0x40, 0x9a, 0x0f2c, 0x08, null, 5000), steps[steps.size - 2])
        assertEquals(SetupTransfer(0x40, 0x9a, 0x2518, 0xc3, null, 5000), steps[steps.size - 1])
        // init #9 drops DTR and RTS.
        assertTrue(steps.contains(SetupTransfer(0x40, 0xa4, -1, 0, null, 5000)))
    }

    @Test fun cp21xxSetupEnablesUartThenSetsFlowBaudAndLineCtl() {
        val steps = SerialDrivers.setupSteps(SerialDriver.CP21XX, baudRate = 115200)
        assertEquals(5, steps.size)
        assertEquals(SetupTransfer(0x41, 0x00, 0x0001, 0, null, 5000), steps[0])
        assertEquals(SetupTransfer(0x41, 0x07, 0x0300, 0, null, 5000), steps[1])
        assertEquals(SetupTransfer(0x41, 0x13, 0, 0, ByteArray(16), 5000), steps[2])
        assertEquals(
            SetupTransfer(0x41, 0x1e, 0, 0, byteArrayOf(0x00, 0xC2.toByte(), 0x01, 0x00), 5000),
            steps[3],
        )
        assertEquals(SetupTransfer(0x41, 0x03, 0x0800, 0, null, 5000), steps[4])
    }

    @Test fun ftdiSetupResetsThenSetsBaudAndData() {
        val steps = SerialDrivers.setupSteps(SerialDriver.FTDI, baudRate = 115200)
        assertEquals(5, steps.size)
        assertEquals(SetupTransfer(0x40, 0x00, 0x0000, 1, null, 5000), steps[0])
        assertEquals(SetupTransfer(0x40, 0x01, 0x0300, 1, null, 5000), steps[1])
        assertEquals(SetupTransfer(0x40, 0x02, 0x0000, 1, null, 5000), steps[2])
        assertEquals(SetupTransfer(0x40, 0x03, 26, 0, null, 5000), steps[3])
        assertEquals(SetupTransfer(0x40, 0x04, 8, 1, null, 5000), steps[4])
    }

    @Test fun ftdiHighSpeedUsesShiftedBaudIndex() {
        val steps = SerialDrivers.setupSteps(SerialDriver.FTDI, baudRate = 115200, ftdiHighSpeed = true)
        assertEquals(SetupTransfer(0x40, 0x03, 26, 1, null, 5000), steps[3])
        assertTrue(SerialDrivers.isFtdiHighSpeed(0x6010))
        assertTrue(SerialDrivers.isFtdiHighSpeed(0x6011))
        assertTrue(SerialDrivers.isFtdiHighSpeed(0x6014))
        assertFalse(SerialDrivers.isFtdiHighSpeed(0x6001))
    }

    @Test fun cdcAcmLineCodingUsesControlInterfaceIndex() {
        val steps = SerialDrivers.setupSteps(SerialDriver.CdcAcm, controlInterface = 2)
        val coding = byteArrayOf(0x00, 0xC2.toByte(), 0x01, 0x00, 0, 0, 8)
        assertEquals(listOf(SetupTransfer(0x21, 0x20, 0, 2, coding, 1000)), steps)
    }

    @Test fun prolificHxSetupRunsBlackMagicAndLineCoding() {
        val steps = SerialDrivers.setupSteps(SerialDriver.PROLIFIC, baudRate = 115200, prolificHxn = false)
        // purge (2) + black magic (11) + control lines + flow + line coding + purge (2)
        assertEquals(18, steps.size)
        assertTrue(steps.contains(SetupTransfer(0xc0, 0x01, 0x8484, 0, ByteArray(1), 5000)))
        val line = byteArrayOf(0x00, 0xC2.toByte(), 0x01, 0x00, 0, 0, 8)
        assertEquals(SetupTransfer(0x21, 0x20, 0, 0, line, 5000), steps[steps.size - 3])
    }

    @Test fun prolificHxnSetupSkipsBlackMagic() {
        val steps = SerialDrivers.setupSteps(SerialDriver.PROLIFIC, baudRate = 115200, prolificHxn = true)
        // purge (1) + control lines + flow + line coding + purge (1)
        assertEquals(5, steps.size)
        assertFalse(steps.any { it.value == 0x8484 })
        assertEquals(SetupTransfer(0x40, 0x80, 0x07, 0x03, null, 5000), steps[0])
        assertEquals(SetupTransfer(0x40, 0x80, 0x0a, 0xff, null, 5000), steps[2])
    }

    @Test fun setupTransferEqualityUsesPayloadBytes() {
        assertEquals(
            SetupTransfer(0x41, 0x1e, 0, 0, byteArrayOf(1, 2), 5000),
            SetupTransfer(0x41, 0x1e, 0, 0, byteArrayOf(1, 2), 5000),
        )
        assertFalse(
            SetupTransfer(0x41, 0x1e, 0, 0, byteArrayOf(1, 2), 5000) ==
                SetupTransfer(0x41, 0x1e, 0, 0, byteArrayOf(1, 3), 5000),
        )
        assertArrayEquals(
            SerialDrivers.setupSteps(SerialDriver.CdcAcm)[0].payload,
            byteArrayOf(0x00, 0xC2.toByte(), 0x01, 0x00, 0, 0, 8),
        )
    }
}

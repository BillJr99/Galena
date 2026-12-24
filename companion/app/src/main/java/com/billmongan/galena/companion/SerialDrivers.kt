package com.billmongan.galena.companion

/** USB serial adapter chip families the flasher knows how to configure. */
enum class SerialDriver {
    /** CDC-ACM adapters; configured with the standard SET_LINE_CODING request. */
    CdcAcm,
    CH340,
    CP21XX,
    FTDI,
    PROLIFIC,
}

/** One USB vendor/product pair and the driver that configures it. */
data class UsbId(val vendorId: Int, val productId: Int, val driver: SerialDriver)

/** One USB control transfer that configures a serial adapter. */
data class SetupTransfer(
    val requestType: Int,
    val request: Int,
    val value: Int,
    val index: Int,
    val payload: ByteArray? = null,
    val timeoutMs: Int = 1000,
) {
    override fun equals(other: Any?): Boolean {
        if (this === other) return true
        if (other !is SetupTransfer) return false
        return requestType == other.requestType &&
            request == other.request &&
            value == other.value &&
            index == other.index &&
            timeoutMs == other.timeoutMs &&
            payload.contentEquals(other.payload)
    }

    override fun hashCode(): Int {
        var h = requestType
        h = 31 * h + request
        h = 31 * h + value
        h = 31 * h + index
        h = 31 * h + timeoutMs
        h = 31 * h + (payload?.contentHashCode() ?: 0)
        return h
    }
}

/** USB vendor/product ID table for the USB serial adapter chips the flasher supports. */
object UsbIdTable {
    private val prolificHxnIds = setOf(0x23a3, 0x23b3, 0x23c3, 0x23d3, 0x23e3, 0x23f3)

    val ids: List<UsbId> = listOf(
        // Qinheng CH340 / CH341
        UsbId(0x1a86, 0x7523, SerialDriver.CH340),
        UsbId(0x1a86, 0x5523, SerialDriver.CH340),
        // Silicon Labs CP210x (0xea60 covers CP2101, CP2102, CP2103, CP2104, CP2109)
        UsbId(0x10c4, 0xea60, SerialDriver.CP21XX),
        UsbId(0x10c4, 0xea70, SerialDriver.CP21XX),
        UsbId(0x10c4, 0xea71, SerialDriver.CP21XX),
        // FTDI
        UsbId(0x0403, 0x6001, SerialDriver.FTDI), // FT232R
        UsbId(0x0403, 0x6010, SerialDriver.FTDI), // FT2232H
        UsbId(0x0403, 0x6011, SerialDriver.FTDI), // FT4232H
        UsbId(0x0403, 0x6014, SerialDriver.FTDI), // FT232H
        UsbId(0x0403, 0x6015, SerialDriver.FTDI), // FT230X / FT231X / FT234XD
        // Prolific PL2303
        UsbId(0x067b, 0x2303, SerialDriver.PROLIFIC), // HX / T / 01
        UsbId(0x067b, 0x23a3, SerialDriver.PROLIFIC), // GC (HXN)
        UsbId(0x067b, 0x23b3, SerialDriver.PROLIFIC), // GB (HXN)
        UsbId(0x067b, 0x23c3, SerialDriver.PROLIFIC), // GT (HXN)
        UsbId(0x067b, 0x23d3, SerialDriver.PROLIFIC), // GL (HXN)
        UsbId(0x067b, 0x23e3, SerialDriver.PROLIFIC), // GE (HXN)
        UsbId(0x067b, 0x23f3, SerialDriver.PROLIFIC), // GS (HXN)
    )

    /** Returns the driver for a USB vendor/product pair, or null when the chip is not listed. */
    fun driverFor(vendorId: Int, productId: Int): SerialDriver? =
        ids.firstOrNull { it.vendorId == vendorId && it.productId == productId }?.driver

    /** Returns the driver for a USB vendor/product pair, falling back to CDC-ACM for unlisted chips. */
    fun driverForOrDefault(vendorId: Int, productId: Int): SerialDriver =
        driverFor(vendorId, productId) ?: SerialDriver.CdcAcm

    /** True for the Prolific PL2303 HXN variants, which use different vendor requests and skip the black magic. */
    fun isProlificHxn(productId: Int): Boolean = productId in prolificHxnIds
}

/**
 * Pure setup plans for each [SerialDriver], in the order the adapter expects them.
 * The transfers are executed by [AndroidUsb]; control transfers cannot run in a JVM test.
 *
 * The control-transfer sequences are derived from usb-serial-for-android
 * (https://github.com/mik3y/usb-serial-for-android, commit 18be5076eac9609e05fc6f8eb8364c4c97a34695),
 * MIT License; see THIRD-PARTY-LICENSES.md and LICENSES/usb-serial-for-android-MIT.txt.
 */
object SerialDrivers {
    const val DEFAULT_BAUD_RATE = 115200

    fun setupSteps(
        driver: SerialDriver,
        baudRate: Int = DEFAULT_BAUD_RATE,
        prolificHxn: Boolean = false,
        ftdiHighSpeed: Boolean = false,
        controlInterface: Int = 0,
    ): List<SetupTransfer> =
        when (driver) {
            SerialDriver.CdcAcm -> cdcAcmSteps(controlInterface)
            SerialDriver.CH340 -> ch340Steps(baudRate)
            SerialDriver.CP21XX -> cp21xxSteps(baudRate)
            SerialDriver.FTDI -> ftdiSteps(baudRate, ftdiHighSpeed)
            SerialDriver.PROLIFIC -> prolificSteps(baudRate, prolificHxn)
        }

    /** True for FTDI H-series devices that encode the baud index in the high byte. */
    fun isFtdiHighSpeed(productId: Int): Boolean = productId == 0x6010 || productId == 0x6011 || productId == 0x6014

    /**
     * True when a control transfer result is acceptable. CDC ignores the result: a refused
     * SET_LINE_CODING (-1) still opens at the requested rate. Every other driver must get
     * the expected number of bytes back.
     */
    fun setupResultOk(driver: SerialDriver, result: Int, expected: Int): Boolean =
        driver == SerialDriver.CdcAcm || result == expected

    private fun cdcAcmSteps(controlInterface: Int = 0): List<SetupTransfer> {
        // SET_LINE_CODING: 115200 baud, 1 stop bit, no parity, 8 data bits.
        val coding = byteArrayOf(0x00, 0xC2.toByte(), 0x01, 0x00, 0, 0, 8)
        return listOf(SetupTransfer(0x21, 0x20, 0, controlInterface, coding, 1000))
    }

    private const val CH340_OUT = 0x40
    private const val CH340_IN = 0xc0
    private const val CH340_TIMEOUT = 5000
    private const val CH340_INIT_BAUD = 9600

    private fun ch340Steps(baudRate: Int): List<SetupTransfer> {
        val steps = mutableListOf<SetupTransfer>()
        // initialize()
        steps += SetupTransfer(CH340_IN, 0x5f, 0, 0, ByteArray(2), CH340_TIMEOUT) // init #1
        steps += SetupTransfer(CH340_OUT, 0xa1, 0, 0, null, CH340_TIMEOUT) // init #2
        steps += ch340BaudSteps(CH340_INIT_BAUD) // init #3
        steps += SetupTransfer(CH340_IN, 0x95, 0x2518, 0, ByteArray(2), CH340_TIMEOUT) // init #4
        steps += SetupTransfer(CH340_OUT, 0x9a, 0x2518, 0xc3, null, CH340_TIMEOUT) // init #5
        steps += SetupTransfer(CH340_IN, 0x95, 0x0706, 0, ByteArray(2), CH340_TIMEOUT) // init #6
        steps += SetupTransfer(CH340_OUT, 0xa1, 0x501f, 0xd90a, null, CH340_TIMEOUT) // init #7
        steps += ch340BaudSteps(CH340_INIT_BAUD) // init #8
        steps += SetupTransfer(CH340_OUT, 0xa4, -1, 0, null, CH340_TIMEOUT) // init #9, DTR/RTS low
        steps += SetupTransfer(CH340_IN, 0x95, 0x0706, 0, ByteArray(2), CH340_TIMEOUT) // init #10
        // open(): setBaudRate(DEFAULT_BAUD_RATE), then setFlowControl(NONE).
        steps += ch340BaudSteps(CH340_INIT_BAUD)
        steps += SetupTransfer(CH340_OUT, 0x9a, 0x2727, 0x0000, null, CH340_TIMEOUT)
        // setParameters(target, 8N1): setBaudRate(target), then the line control byte.
        steps += ch340BaudSteps(baudRate)
        steps += SetupTransfer(CH340_OUT, 0x9a, 0x2518, 0xc3, null, CH340_TIMEOUT)
        return steps
    }

    private fun ch340BaudSteps(baudRate: Int): List<SetupTransfer> {
        val (val1, val2) = ch340BaudValues(baudRate)
        return listOf(
            SetupTransfer(CH340_OUT, 0x9a, 0x1312, val1, null, CH340_TIMEOUT),
            SetupTransfer(CH340_OUT, 0x9a, 0x0f2c, val2, null, CH340_TIMEOUT),
        )
    }

    private fun ch340BaudValues(baudRate: Int): Pair<Int, Int> {
        var factor: Long
        var divisor: Long
        if (baudRate == 921600) {
            divisor = 7
            factor = 0xf300
        } else if (baudRate == 307200) {
            divisor = 7
            factor = 0xd900
        } else {
            factor = 1532620800L / baudRate
            divisor = 3
            while (factor > 0xfff0 && divisor > 0) {
                factor = factor shr 3
                divisor--
            }
            if (factor > 0xfff0) throw IllegalArgumentException("Unsupported baud rate: $baudRate")
            factor = 0x10000 - factor
        }
        divisor = divisor or 0x0080
        val val1 = ((factor and 0xff00) or divisor).toInt()
        val val2 = (factor and 0xff).toInt()
        return val1 to val2
    }

    private const val CP21XX_OUT = 0x41
    private const val CP21XX_TIMEOUT = 5000

    private fun cp21xxSteps(baudRate: Int): List<SetupTransfer> {
        val flow = ByteArray(16) // no RTS/CTS, DTR/RTS low
        val baud = le32(baudRate)
        return listOf(
            SetupTransfer(CP21XX_OUT, 0x00, 0x0001, 0, null, CP21XX_TIMEOUT), // UART enable
            SetupTransfer(CP21XX_OUT, 0x07, 0x0300, 0, null, CP21XX_TIMEOUT), // DTR/RTS low
            SetupTransfer(CP21XX_OUT, 0x13, 0, 0, flow, CP21XX_TIMEOUT), // flow control NONE
            SetupTransfer(CP21XX_OUT, 0x1e, 0, 0, baud, CP21XX_TIMEOUT), // baud rate
            SetupTransfer(CP21XX_OUT, 0x03, 0x0800, 0, null, CP21XX_TIMEOUT), // 8 data bits, 1 stop, no parity
        )
    }

    private const val FTDI_OUT = 0x40
    private const val FTDI_TIMEOUT = 5000

    private fun ftdiSteps(baudRate: Int, highSpeed: Boolean = false): List<SetupTransfer> {
        val (value, index) = ftdiBaudValues(baudRate, highSpeed)
        return listOf(
            SetupTransfer(FTDI_OUT, 0x00, 0x0000, 1, null, FTDI_TIMEOUT), // reset
            SetupTransfer(FTDI_OUT, 0x01, 0x0300, 1, null, FTDI_TIMEOUT), // DTR/RTS low
            SetupTransfer(FTDI_OUT, 0x02, 0x0000, 1, null, FTDI_TIMEOUT), // flow control NONE
            SetupTransfer(FTDI_OUT, 0x03, value, index, null, FTDI_TIMEOUT), // baud rate
            SetupTransfer(FTDI_OUT, 0x04, 8, 1, null, FTDI_TIMEOUT), // 8 data bits, 1 stop, no parity
        )
    }

    private fun ftdiBaudValues(baudRate: Int, highSpeed: Boolean = false): Pair<Int, Int> {
        if (baudRate <= 0) throw IllegalArgumentException("Invalid baud rate: $baudRate")
        if (baudRate > 3500000) throw UnsupportedOperationException("Baud rate too high")
        val divisor: Int
        val subdivisor: Int
        if (baudRate >= 2500000) {
            divisor = 0
            subdivisor = 0
        } else if (baudRate >= 1750000) {
            divisor = 1
            subdivisor = 0
        } else {
            var d = (24000000 shl 1) / baudRate
            d = (d + 1) shr 1
            subdivisor = d and 0x07
            d = d shr 3
            if (d > 0x3fff) throw UnsupportedOperationException("Baud rate too low")
            divisor = d
        }
        var value = divisor
        var index = 0
        when (subdivisor) {
            0 -> {}
            4 -> value = value or 0x4000
            2 -> value = value or 0x8000
            1 -> value = value or 0xc000
            3 -> index = index or 1
            5 -> {
                value = value or 0x4000
                index = index or 1
            }
            6 -> {
                value = value or 0x8000
                index = index or 1
            }
            7 -> {
                value = value or 0xc000
                index = index or 1
            }
        }
        if (highSpeed) index = (index shl 8) or 1
        return value to index
    }

    private const val PROLIFIC_OUT = 0x40
    private const val PROLIFIC_IN = 0xc0
    private const val PROLIFIC_CTRL_OUT = 0x21
    private const val PROLIFIC_TIMEOUT = 5000

    private fun prolificSteps(baudRate: Int, hxn: Boolean): List<SetupTransfer> {
        val vendorOut = if (hxn) 0x80 else 0x01
        val vendorIn = if (hxn) 0x81 else 0x01
        val steps = mutableListOf<SetupTransfer>()
        steps += prolificPurge(vendorOut, hxn) // resetDevice()
        if (!hxn) steps += prolificBlackMagic(vendorOut, vendorIn)
        steps += SetupTransfer(PROLIFIC_CTRL_OUT, 0x22, 0, 0, null, PROLIFIC_TIMEOUT) // control lines low
        if (hxn) {
            steps += SetupTransfer(PROLIFIC_OUT, vendorOut, 0x0a, 0xff, null, PROLIFIC_TIMEOUT)
        } else {
            steps += SetupTransfer(PROLIFIC_OUT, vendorOut, 0, 0, null, PROLIFIC_TIMEOUT)
        }
        val line = ByteArray(7)
        line[0] = (baudRate and 0xff).toByte()
        line[1] = ((baudRate shr 8) and 0xff).toByte()
        line[2] = ((baudRate shr 16) and 0xff).toByte()
        line[3] = ((baudRate shr 24) and 0xff).toByte()
        line[4] = 0 // 1 stop bit
        line[5] = 0 // no parity
        line[6] = 8 // 8 data bits
        steps += SetupTransfer(PROLIFIC_CTRL_OUT, 0x20, 0, 0, line, PROLIFIC_TIMEOUT)
        steps += prolificPurge(vendorOut, hxn) // resetDevice() after setParameters
        return steps
    }

    private fun prolificBlackMagic(vendorOut: Int, vendorIn: Int): List<SetupTransfer> =
        listOf(
            SetupTransfer(PROLIFIC_IN, vendorIn, 0x8484, 0, ByteArray(1), PROLIFIC_TIMEOUT),
            SetupTransfer(PROLIFIC_OUT, vendorOut, 0x0404, 0, null, PROLIFIC_TIMEOUT),
            SetupTransfer(PROLIFIC_IN, vendorIn, 0x8484, 0, ByteArray(1), PROLIFIC_TIMEOUT),
            SetupTransfer(PROLIFIC_IN, vendorIn, 0x8383, 0, ByteArray(1), PROLIFIC_TIMEOUT),
            SetupTransfer(PROLIFIC_IN, vendorIn, 0x8484, 0, ByteArray(1), PROLIFIC_TIMEOUT),
            SetupTransfer(PROLIFIC_OUT, vendorOut, 0x0404, 1, null, PROLIFIC_TIMEOUT),
            SetupTransfer(PROLIFIC_IN, vendorIn, 0x8484, 0, ByteArray(1), PROLIFIC_TIMEOUT),
            SetupTransfer(PROLIFIC_IN, vendorIn, 0x8383, 0, ByteArray(1), PROLIFIC_TIMEOUT),
            SetupTransfer(PROLIFIC_OUT, vendorOut, 0, 1, null, PROLIFIC_TIMEOUT),
            SetupTransfer(PROLIFIC_OUT, vendorOut, 1, 0, null, PROLIFIC_TIMEOUT),
            // Upstream sends 0x24 for the PL2303 subtype 01 and 0x44 for the HX/T subtypes; that
            // subtype comes from the USB descriptors, which this pure plan does not read.
            SetupTransfer(PROLIFIC_OUT, vendorOut, 2, 0x44, null, PROLIFIC_TIMEOUT),
        )

    private fun prolificPurge(vendorOut: Int, hxn: Boolean): List<SetupTransfer> =
        if (hxn) {
            listOf(SetupTransfer(PROLIFIC_OUT, vendorOut, 0x07, 0x03, null, PROLIFIC_TIMEOUT))
        } else {
            listOf(
                SetupTransfer(PROLIFIC_OUT, vendorOut, 0x08, 0, null, PROLIFIC_TIMEOUT),
                SetupTransfer(PROLIFIC_OUT, vendorOut, 0x09, 0, null, PROLIFIC_TIMEOUT),
            )
        }

    private fun le32(value: Int): ByteArray = byteArrayOf(
        (value and 0xff).toByte(),
        ((value shr 8) and 0xff).toByte(),
        ((value shr 16) and 0xff).toByte(),
        ((value shr 24) and 0xff).toByte(),
    )
}

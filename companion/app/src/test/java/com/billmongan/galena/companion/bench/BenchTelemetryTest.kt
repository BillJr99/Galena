package com.billmongan.galena.companion.bench

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

/** The bench telemetry record against docs/BENCH-TELEMETRY.md and the document's simulator sample. */
class BenchTelemetryTest {

    /** The document's sample record: magic=47425431 uptime=3721 stack=1480 resets=2 cause=1 vec=0 crashes=0 batt=4180 satfix=0x01 crc_bad=0. */
    private fun record(
        magic: Int = 0x47425431,
        uptime: Int = 3721,
        stack: Int = 1480,
        resets: Int = 2,
        cause: Int = 1,
        vec: Int = 0,
        crashes: Int = 0,
        batt: Int = 4180,
        satfix: Int = 0x01,
        crc: Int = 0,
    ): ByteArray = byteArrayOf(
        (magic and 0xFF).toByte(), ((magic shr 8) and 0xFF).toByte(),
        ((magic shr 16) and 0xFF).toByte(), ((magic shr 24) and 0xFF).toByte(),
        (uptime and 0xFF).toByte(), ((uptime shr 8) and 0xFF).toByte(),
        (stack and 0xFF).toByte(), ((stack shr 8) and 0xFF).toByte(),
        resets.toByte(), cause.toByte(), vec.toByte(), crashes.toByte(),
        (batt and 0xFF).toByte(), ((batt shr 8) and 0xFF).toByte(),
        satfix.toByte(), crc.toByte(),
    )

    @Test
    fun parseReadsTheDocumentsSimulatorSample() {
        val t = BenchTelemetry.parse(record())
        assertEquals(BenchTelemetry(3721, 1480, 2, 1, 0, 0, 4180, 0x01, 0), t)
        assertEquals(
            "uptime=3721 s stack=1480 B resets=2 cause=1 vec=0 crashes=0 batt=4180 mV satfix=0x01 crc_bad=0",
            t!!.describe(),
        )
    }

    @Test
    fun parseRefusesAShortRecordOrAWrongMagic() {
        assertNull(BenchTelemetry.parse(byteArrayOf(0x31, 0x54, 0x42)))
        assertNull(BenchTelemetry.parse(record(magic = 0x12345678)))
    }

    /** A record built by [record] and parsed, so a diff test starts from the same bytes the radio sends. */
    private fun telemetry(
        magic: Int = 0x47425431,
        uptime: Int = 3721,
        stack: Int = 1480,
        resets: Int = 2,
        cause: Int = 1,
        vec: Int = 0,
        crashes: Int = 0,
        batt: Int = 4180,
        satfix: Int = 0x01,
        crc: Int = 0,
    ): BenchTelemetry = requireNotNull(BenchTelemetry.parse(record(magic, uptime, stack, resets, cause, vec, crashes, batt, satfix, crc)))

    @Test
    fun diffNamesOnlyTheFieldsThatChanged() {
        val lines = telemetryDiff(telemetry(), telemetry(uptime = 3722, stack = 1400, crc = 1))
        assertEquals(listOf("Uptime +1 s.", "Stack low water -80 B.", "Bad-CRC digital frames +1."), lines)
    }

    @Test
    fun diffTakesTheUptimeWrapAcross65535() {
        assertEquals(listOf("Uptime +11 s."), telemetryDiff(telemetry(uptime = 65530), telemetry(uptime = 5)))
    }

    @Test
    fun diffReportsNoChange() {
        assertEquals(listOf("No change."), telemetryDiff(telemetry(), telemetry()))
    }

    @Test
    fun diffNamesTheStartCauseAndTheGpsByte() {
        val lines = telemetryDiff(telemetry(cause = 1, satfix = 0x01), telemetry(cause = 3, satfix = 0x05))
        assertEquals(listOf("Last start cause 3 (was 1).", "GPS fix byte 0x05 (was 0x01)."), lines)
    }
}

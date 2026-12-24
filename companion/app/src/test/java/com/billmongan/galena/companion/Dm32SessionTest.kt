package com.billmongan.galena.companion

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test

/** Scripted fake radio: every write is recorded and answered by [respond]. */
private class FakeSerialPort(private val respond: (ByteArray) -> ByteArray) : SerialPort {
    val writes = mutableListOf<ByteArray>()
    private var pending = ByteArray(0)
    override fun write(data: ByteArray) { writes += data; pending += respond(data) }
    override fun read(count: Int, timeoutMs: Long): ByteArray {
        val n = minOf(count, pending.size)
        return pending.copyOfRange(0, n).also { pending = pending.copyOfRange(n, pending.size) }
    }
    override fun drop() { pending = ByteArray(0) }
}

/** Fake radio in programming mode serving [flash] for reads. */
private val ack = byteArrayOf(0x06)

private fun programmingFake(flash: ByteArray): FakeSerialPort {
    return FakeSerialPort { w ->
        when {
            w.contentEquals("PSEARCH".toByteArray()) -> byteArrayOf(0x06) + "DP570UV".toByteArray().copyOf(7)
            w.contentEquals("PASSSTA".toByteArray()) -> byteArrayOf(0x50, 0, 0)
            w.contentEquals("SYSINFO".toByteArray()) -> ack
            w[0] == 0x56.toByte() -> ByteArray(11)
            w.size == 12 && w[4] == 0x0C.toByte() -> ack
            w.size == 1 && w[0] == 0x02.toByte() -> ByteArray(8) { 0xFF.toByte() }
            w.contentEquals(ack) -> ack
            w[0] == 0x52.toByte() && w.size == 6 -> {
                val a = (w[1].toInt() and 0xFF) or ((w[2].toInt() and 0xFF) shl 8) or ((w[3].toInt() and 0xFF) shl 16)
                val n = (w[4].toInt() and 0xFF) or ((w[5].toInt() and 0xFF) shl 8)
                w.copyOfRange(0, 6).also { it[0] = 0x57 } + flash.copyOfRange(a, a + n)
            }
            else -> ByteArray(0)
        }
    }
}

/** The only frames a read-only session may send: the programming handshake and flash reads. */
private fun isReadOnlyFrame(w: ByteArray): Boolean = when {
    w.contentEquals("PSEARCH".toByteArray()) -> true
    w.contentEquals("PASSSTA".toByteArray()) -> true
    w.contentEquals("SYSINFO".toByteArray()) -> true
    w.contentEquals(byteArrayOf(0x56, 0, 0, 0, 0x0A)) -> true
    w.size == 12 && w[0] == (-1).toByte() && w[4] == 0x0C.toByte() &&
        String(w, 5, 7, Charsets.US_ASCII) == "PROGRAM" -> true
    w.contentEquals(byteArrayOf(0x02)) -> true
    w.contentEquals(ack) -> true
    w.size == 6 && w[0] == 0x52.toByte() -> true
    else -> false
}

class Dm32SessionTest {
    @Test fun backupReadsTheFlashInBlocks() {
        val flash = ByteArray(3 * Dm32Protocol.PAGE_SIZE) { (it % 251).toByte() }
        val port = programmingFake(flash)
        val got = Dm32Session(port) { }.let { it.enterProgram(); it.backup(flash.size) }
        assertArrayEquals(flash, got)
    }

    @Test fun backupOnlyEverSendsReadOnlyFrames() {
        val flash = ByteArray(2 * Dm32Protocol.PAGE_SIZE)
        val port = programmingFake(flash)
        Dm32Session(port) { }.let { it.enterProgram(); it.backup(flash.size) }
        assertTrue("the session sent a frame that is not a read or handshake frame",
            port.writes.all(::isReadOnlyFrame))
        assertTrue(port.writes.none { it.size > 64 })
    }

    @Test fun enterProgramFailsWhenNothingAnswers() {
        val port = FakeSerialPort { ByteArray(0) }
        assertThrows(IllegalStateException::class.java) { Dm32Session(port) { }.enterProgram() }
    }

    @Test fun backupFailsAfterThreeLostReads() {
        val port = FakeSerialPort { w ->
            when {
                w.contentEquals("PSEARCH".toByteArray()) -> byteArrayOf(0x06) + "DP570UV".toByteArray().copyOf(7)
                w.contentEquals("PASSSTA".toByteArray()) -> byteArrayOf(0x50, 0, 0)
                w.contentEquals("SYSINFO".toByteArray()) -> ack
                w[0] == 0x56.toByte() -> ByteArray(11)
                w.size == 12 && w[4] == 0x0C.toByte() -> ack
                w.size == 1 && w[0] == 0x02.toByte() -> ByteArray(8) { 0xFF.toByte() }
                w.contentEquals(ack) -> ack
                else -> ByteArray(0)
            }
        }
        val s = Dm32Session(port) { }
        s.enterProgram()
        assertThrows(IllegalStateException::class.java) { s.backup(Dm32Protocol.BLOCK_SIZE) }
    }

    @Test fun enterProgramRefusesAShortPsearchAnswer() {
        val port = FakeSerialPort { w ->
            when {
                w.contentEquals("PSEARCH".toByteArray()) -> ack
                else -> ByteArray(0)
            }
        }
        val e = assertThrows(IllegalStateException::class.java) { Dm32Session(port) { }.enterProgram() }
        assertEquals("no radio answered", e.message)
    }

    @Test fun aLostReadIsCableUnpluggedNotGenericFailure() {
        val port = FakeSerialPort { w ->
            when {
                w.contentEquals("PSEARCH".toByteArray()) -> byteArrayOf(0x06) + "DP570UV".toByteArray().copyOf(7)
                w.contentEquals("PASSSTA".toByteArray()) -> byteArrayOf(0x50, 0, 0)
                w.contentEquals("SYSINFO".toByteArray()) -> ack
                w[0] == 0x56.toByte() -> ByteArray(11)
                w.size == 12 && w[4] == 0x0C.toByte() -> ack
                w.size == 1 && w[0] == 0x02.toByte() -> ByteArray(8) { 0xFF.toByte() }
                w.contentEquals(ack) -> ack
                else -> ByteArray(0)
            }
        }
        val s = Dm32Session(port) { }
        s.enterProgram()
        val e = assertThrows(CableUnpluggedException::class.java) { s.backup(Dm32Protocol.BLOCK_SIZE) }
        assertEquals("Cable unplugged", e.message)
    }

    /// M3: the radio answered, but not with its read response.
    @Test fun aWrongAnswerIsToldFromNoAnswer() {
        val port = FakeSerialPort { w ->
            when {
                w.contentEquals("PSEARCH".toByteArray()) -> byteArrayOf(0x06) + "DP570UV".toByteArray().copyOf(7)
                w.contentEquals("PASSSTA".toByteArray()) -> byteArrayOf(0x50, 0, 0)
                w.contentEquals("SYSINFO".toByteArray()) -> ack
                w[0] == 0x56.toByte() -> ByteArray(11)
                w.size == 12 && w[4] == 0x0C.toByte() -> ack
                w.size == 1 && w[0] == 0x02.toByte() -> ByteArray(8) { 0xFF.toByte() }
                w.contentEquals(ack) -> ack
                else -> byteArrayOf(0x00) // a byte, not the response
            }
        }
        val s = Dm32Session(port) { }
        s.enterProgram()
        val e = assertThrows(UnexpectedAnswerException::class.java) { s.backup(Dm32Protocol.BLOCK_SIZE) }
        assertEquals("The radio sent an unexpected answer", e.message)
    }
}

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

private fun programmingFake(flash: ByteArray, pc: Map<Char, ByteArray> = emptyMap()): FakeSerialPort {
    return FakeSerialPort { w ->
        when {
            w.contentEquals("PSEARCH".toByteArray()) -> byteArrayOf(0x06) + "DP570UV".toByteArray().copyOf(7)
            w.contentEquals("PASSSTA".toByteArray()) -> byteArrayOf(0x50, 0, 0)
            w.contentEquals("SYSINFO".toByteArray()) -> ack
            w[0] == 0x56.toByte() -> ByteArray(11)
            w.size == 12 && w[4] == 0x0C.toByte() -> ack
            w.size == 1 && w[0] == 0x02.toByte() -> ByteArray(8) { 0xFF.toByte() }
            w.contentEquals(ack) -> ack
            w.size == 6 && w[0] == 0x52.toByte() -> {
                val a = (w[1].toInt() and 0xFF) or ((w[2].toInt() and 0xFF) shl 8) or ((w[3].toInt() and 0xFF) shl 16)
                val n = (w[4].toInt() and 0xFF) or ((w[5].toInt() and 0xFF) shl 8)
                w.copyOfRange(0, 6).also { it[0] = 0x57 } + flash.copyOfRange(a, a + n)
            }
            // A PC-link request frame (`src/port.c` pc_byte): answered by the payload for its command,
            // or by nothing when the fake has none, which is how a stalled answer is faked.
            w.size >= 6 && w[0] == 0xAB.toByte() && w[1] == 0xCD.toByte() -> pc[w[2].toInt().toChar()] ?: ByteArray(0)
            else -> ByteArray(0)
        }
    }
}

/** A PC-link answer frame for [cmd]: `AB CD cmd|0x80 len(2, LE) payload sum` (`src/port.c` reply). */
private fun pcAnswer(cmd: Char, payload: ByteArray): ByteArray {
    val f = ByteArray(6 + payload.size)
    f[0] = 0xAB.toByte(); f[1] = 0xCD.toByte(); f[2] = (cmd.code or 0x80).toByte()
    f[3] = (payload.size and 0xFF).toByte(); f[4] = (payload.size shr 8 and 0xFF).toByte()
    payload.copyInto(f, 5)
    var s = (f[2].toInt() and 0xFF) + (f[3].toInt() and 0xFF) + (f[4].toInt() and 0xFF)
    for (b in payload) s += b.toInt() and 0xFF
    f[5 + payload.size] = (s and 0xFF).toByte()
    return f
}

/** The real-length payload each read command answers with: the lengths `src/port.c` promises. */
private fun pcPayloads(): Map<Char, ByteArray> = mapOf(
    'I' to ByteArray(IDENTITY_BYTES),
    'S' to ByteArray(STATUS_BYTES),
    'R' to ByteArray(64),
    'N' to ByteArray(HOLDS_BYTES),
    'k' to ByteArray(3 + 22 * 2),
    'c' to ByteArray(4 + 40 * 2),
    'L' to ByteArray(PART_BYTES),
    'r' to ByteArray(PART_BYTES),
    'h' to ByteArray(CRCS_BYTES),
)

/** A fake radio that answers the nine read commands with [pcPayloads]. */
private fun readoutFake(pc: Map<Char, ByteArray> = pcPayloads()): FakeSerialPort =
    programmingFake(ByteArray(0), pc.mapValues { pcAnswer(it.key, it.value) })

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

    // ---- the nine read-only readouts (slice 3b) ----

    @Test fun readoutsReadTheNineCommands() {
        val pc = pcPayloads()
        val s = Dm32Session(readoutFake())
        assertArrayEquals(pc.getValue('I'), s.identity())
        assertArrayEquals(pc.getValue('S'), s.status())
        assertArrayEquals(pc.getValue('R'), s.settings(0, 64))
        assertArrayEquals(pc.getValue('N'), s.holds())
        assertArrayEquals(pc.getValue('k'), s.zones(0))
        assertArrayEquals(pc.getValue('c'), s.zoneChannels(0, 0))
        assertArrayEquals(pc.getValue('L'), s.channelSector(0, 0))
        assertArrayEquals(pc.getValue('r'), s.areaReadback(0, 0, 0))
        assertArrayEquals(pc.getValue('h'), s.sectorCrcs(0))
    }

    /** The nine commands and the programming handshake are the only frames a read-only session sends. */
    @Test fun readoutsOnlyEverSendReadOnlyFrames() {
        val port = readoutFake()
        val s = Dm32Session(port)
        s.identity(); s.status(); s.settings(0, 64); s.holds(); s.zones(0); s.zoneChannels(0, 0)
        s.channelSector(0, 0); s.areaReadback(0, 0, 0); s.sectorCrcs(0)
        val readOnly = "ISRNkcLrh".toSet()
        assertTrue(
            "the session sent a frame that is not a read or handshake frame",
            port.writes.all { w ->
                isReadOnlyFrame(w) ||
                    (w.size >= 6 && w[0] == 0xAB.toByte() && w[1] == 0xCD.toByte() &&
                        w[2].toInt().toChar() in readOnly)
            },
        )
    }

    @Test fun aShortAnswerFailsTheScreenByName() {
        val s = Dm32Session(readoutFake(pcPayloads() + ('S' to ByteArray(40))))
        val e = assertThrows(RadioReadException::class.java) { s.status() }
        assertEquals("Status", e.screen)
        assertEquals("Status answer was 40 bytes, expected 64", e.message)
    }

    @Test fun aStalledAnswerFailsTheScreenByName() {
        val s = Dm32Session(readoutFake(pcPayloads().filterKeys { it != 'S' }))
        val e = assertThrows(RadioReadException::class.java) { s.status() }
        assertEquals("Status", e.screen)
        assertEquals("Status answer was 0 bytes, expected 64", e.message)
    }

    /** 'Q' is a write command (`src/port.c`): a read-only session never sends it, and says so if asked. */
    @Test fun anUnknownCommandFailsTheScreenByName() {
        val s = Dm32Session(readoutFake(pcPayloads() + ('Q' to byteArrayOf(0))))
        val e = assertThrows(RadioReadException::class.java) { s.pcAsk("Readouts", 'Q') }
        assertEquals("Readouts", e.screen)
        assertEquals("Readouts was refused by the radio", e.message)
    }
}

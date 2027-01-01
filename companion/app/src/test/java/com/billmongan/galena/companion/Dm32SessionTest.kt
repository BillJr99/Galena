package com.billmongan.galena.companion

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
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

private fun programmingFake(
    flash: ByteArray,
    pc: Map<Char, ByteArray> = emptyMap(),
    model: ByteArray = "DP570UV".toByteArray(Charsets.US_ASCII),
): FakeSerialPort {
    return FakeSerialPort { w ->
        when {
            w.contentEquals("PSEARCH".toByteArray()) -> byteArrayOf(0x06) + model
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

/** A fake that answers every write with the same [frame], served chunk by chunk as it is read. */
private fun fixedAnswerFake(frame: ByteArray): FakeSerialPort = FakeSerialPort { frame }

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

/** The only frames a read-only session may send: handshake, flash reads, nine read commands and, when
 *  [armed], the map write commands of a confirmed load. */
private fun isReadOnlyFrame(w: ByteArray, armed: Boolean = false): Boolean = when {
    w.contentEquals("PSEARCH".toByteArray()) -> true
    w.contentEquals("PASSSTA".toByteArray()) -> true
    w.contentEquals("SYSINFO".toByteArray()) -> true
    w.contentEquals(byteArrayOf(0x56, 0, 0, 0, 0x0A)) -> true
    w.size == 12 && w[0] == (-1).toByte() && w[4] == 0x0C.toByte() &&
        String(w, 5, 7, Charsets.US_ASCII) == "PROGRAM" -> true
    w.contentEquals(byteArrayOf(0x02)) -> true
    w.contentEquals(ack) -> true
    w.size == 6 && w[0] == 0x52.toByte() -> true
    // A PC-link request frame: the nine read commands, or the map commands only while a load is armed.
    w.size >= 6 && w[0] == 0xAB.toByte() && w[1] == 0xCD.toByte() ->
        pcCommand(w)?.let { it in "ISRNkcLrh" || (armed && it in "nmp") } == true
    else -> false
}

/** The command byte of a PC-link request frame, or null. */
private fun pcCommand(w: ByteArray): Char? =
    if (w.size >= 6 && w[0] == 0xAB.toByte() && w[1] == 0xCD.toByte()) w[2].toInt().toChar() else null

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

    /** The N6 street-map area is read with the same nine commands and never a write. */
    @Test fun theStreetMapAreaSendsOnlyReadCommands() {
        val port = readoutFake()
        val s = Dm32Session(port) { }.also { it.enterProgram() }
        val area = s.mapArea()
        assertEquals(MAP_SAVE_MAX, area.size)
        assertTrue(
            "the session sent a frame that is not a read or handshake frame",
            port.writes.all(::isReadOnlyFrame),
        )
        assertTrue(
            "a map write command was sent",
            port.writes.none { pcCommand(it)?.let { c -> c == 'n' || c == 'm' || c == 'p' } == true },
        )
    }

    /** A confirmed map write sends only armed frames and puts the header sector last. */
    @Test fun aConfirmedLoadUsesOnlyArmedFramesAndWritesTheHeaderLast() {
        val yes = { c: Char -> pcAnswer(c, byteArrayOf(1)) }
        val port = programmingFake(ByteArray(0), mapOf('n' to yes('n'), 'm' to yes('m'), 'p' to yes('p')))
        val s = Dm32Session(port) { }.also { it.enterProgram() }
        assertEquals(2, s.mapWrite(ByteArray(2 * 4096)))
        assertTrue(port.writes.all { isReadOnlyFrame(it, armed = true) })
        val writes = port.writes.mapNotNull { w ->
            if (w.size >= 6 && w[0] == 0xAB.toByte() && w[1] == 0xCD.toByte())
                w[2].toInt().toChar() to w.copyOfRange(5, w.size - 1) else null
        }
        assertEquals('n', writes.first().first)
        // One frame per 1 KB part: four frames per 4 KB sector, sector 1 then header sector 0.
        val mSectors = writes.filter { it.first == 'm' }.map { it.second[1].toInt() and 0xFF }
        assertEquals(listOf(1, 0), mSectors.distinct())
        assertEquals(2 * 4, mSectors.size)
        assertTrue(writes.filter { it.first == 'm' }.all { it.second[0].toInt() == 1 })
        // The header sector is written as four ordered 1 KB parts, so a cut after any one of them
        // leaves the radio without a complete image (src/port.c marks nothing until sector 0's CRC).
        val headerParts = writes.filter { it.first == 'm' && (it.second[1].toInt() and 0xFF) == 0 }
            .map { it.second[3].toInt() }
        assertEquals(listOf(0, 1, 2, 3), headerParts)
    }

    /** The same map commands are refused while no load is armed. */
    @Test fun anUnarmedMapCommandIsRefusedBeforeAnyFrame() {
        val port = programmingFake(ByteArray(0))
        val s = Dm32Session(port) { }
        for (cmd in charArrayOf('n', 'm', 'p')) {
            val e = assertThrows(IllegalArgumentException::class.java) { s.pcAsk("Map", cmd) }
            assertTrue(e.message!!.contains(cmd.toString()))
        }
        assertTrue("a map frame was written", port.writes.none {
            it.size >= 6 && it[0] == 0xAB.toByte() && it[1] == 0xCD.toByte()
        })
    }

    /** A confirmed put-back sends only armed frames and puts the mark sector last. */
    @Test fun aConfirmedPutBackPutsTheMarkSectorLast() {
        val yes = { c: Char -> pcAnswer(c, byteArrayOf(1)) }
        val port = programmingFake(ByteArray(0), mapOf('n' to yes('n'), 'p' to yes('p')))
        val s = Dm32Session(port) { }.also { it.enterProgram() }
        s.mapPutBack(ByteArray(MAP_SAVE_MAX))
        assertTrue(port.writes.all { isReadOnlyFrame(it, armed = true) })
        val p = port.writes.mapNotNull { w ->
            if (w.size >= 6 && w[0] == 0xAB.toByte() && w[1] == 0xCD.toByte() && w[2] == 'p'.code.toByte())
                w.copyOfRange(5, w.size - 1) else null
        }
        val sectors = p.map { it[1].toInt() and 0xFF }
        assertEquals(MAP_SAVE_MAX / 4096 * 4, p.size)
        assertEquals(1, sectors.first())
        assertEquals(MAP_FLAG_SECTOR, sectors.last())
        assertEquals(MAP_SAVE_MAX / 4096, sectors.distinct().size)
        // The mark sector is sent only as the final four parts, so nothing before it marks a map.
        assertTrue(sectors.dropLast(4).none { it == MAP_FLAG_SECTOR })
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

    /** 'Q' is a write command (`src/port.c`): the runtime allowlist refuses it before anything is sent. */
    @Test fun anUnknownCommandIsRefusedByTheAllowlist() {
        val port = readoutFake(pcPayloads() + ('Q' to byteArrayOf(0)))
        val s = Dm32Session(port)
        val e = assertThrows(IllegalArgumentException::class.java) { s.pcAsk("Readouts", 'Q') }
        assertEquals("the companion never sends the Q command", e.message)
        assertTrue("nothing was written", port.writes.none { it.size >= 6 && it[0] == 0xAB.toByte() })
    }

    /**
     * A refusal is one byte, 0. A screen that asks for a fixed length used to get the length complaint
     * instead, because the length check ran before the refusal was read, so the person was told the
     * answer was short rather than that the radio refused the command.
     */
    @Test fun aRefusalIsNamedEvenWhenAFixedLengthWasAsked() {
        val s = Dm32Session(readoutFake(pcPayloads() + ('I' to byteArrayOf(0))))
        val e = assertThrows(RadioReadException::class.java) { s.identity() }
        assertEquals("Identity", e.screen)
        assertEquals("Identity was refused by the radio", e.message)
    }

    // ---- states the first 72 tests did not reach ----

    /** A PSEARCH answer that is eight bytes and ACK, but a different model, must be refused. */
    @Test fun aWrongModelIsRefusedBeforeAnythingElse() {
        val port = FakeSerialPort { w ->
            if (w.contentEquals("PSEARCH".toByteArray())) {
                byteArrayOf(0x06) + "DM-32XX".toByteArray(Charsets.US_ASCII)
            } else ByteArray(0)
        }
        val e = assertThrows(IllegalStateException::class.java) { Dm32Session(port) { }.enterProgram() }
        assertEquals("the radio is a DM-32XX, not a DP570UV", e.message)
        assertEquals("a refused model must stop before the next command", 1, port.writes.size)
    }

    @Test fun aBadPcHeaderIsNamed() {
        val frame = byteArrayOf(0x00, 0x00, ('S'.code or 0x80).toByte(), 64.toByte(), 0x00)
        val e = assertThrows(RadioReadException::class.java) {
            Dm32Session(fixedAnswerFake(frame)).pcAsk("Status", 'S', expectLen = 64)
        }
        assertEquals("Status", e.screen)
        assertEquals("Status answer was not a PC-link answer", e.message)
    }

    @Test fun anAnswerForAnotherCommandIsNamed() {
        val e = assertThrows(RadioReadException::class.java) {
            Dm32Session(fixedAnswerFake(pcAnswer('T', byteArrayOf(0x42)))).pcAsk("Status", 'S')
        }
        assertEquals("Status answer was for a different command", e.message)
    }

    @Test fun aVariableAnswerPastTheCapIsRefused() {
        // A 1031-byte length word, over the 1030-byte reply cap.
        val frame = byteArrayOf(0xAB.toByte(), 0xCD.toByte(), ('k'.code or 0x80).toByte(), 0x07, 0x04)
        val e = assertThrows(RadioReadException::class.java) {
            Dm32Session(fixedAnswerFake(frame)).pcAsk("Zones", 'k')
        }
        assertEquals("Zones answer was 1031 bytes, expected at most 1030", e.message)
    }

    @Test fun aShortHeaderIsNamed() {
        val frame = byteArrayOf(0xAB.toByte(), 0xCD.toByte(), ('S'.code or 0x80).toByte())
        val e = assertThrows(RadioReadException::class.java) {
            Dm32Session(fixedAnswerFake(frame)).pcAsk("Status", 'S', expectLen = 64)
        }
        assertEquals("Status answer was 3 bytes, expected 64", e.message)
    }

    @Test fun aShortBodyIsNamed() {
        val full = pcAnswer('S', ByteArray(64))
        val e = assertThrows(RadioReadException::class.java) {
            Dm32Session(fixedAnswerFake(full.copyOf(15))).pcAsk("Status", 'S', expectLen = 64)
        }
        assertEquals("Status", e.screen)
        assertEquals("Status answer was 64 bytes, expected 64", e.message)
    }

    @Test fun aMissingChecksumIsNamed() {
        val full = pcAnswer('S', ByteArray(64))
        val e = assertThrows(RadioReadException::class.java) {
            Dm32Session(fixedAnswerFake(full.copyOf(full.size - 1))).pcAsk("Status", 'S', expectLen = 64)
        }
        assertEquals("Status answer had no checksum", e.message)
    }

    @Test fun aWrongChecksumIsNamed() {
        val full = pcAnswer('S', ByteArray(64))
        full[full.size - 1] = (full[full.size - 1].toInt() xor 1).toByte()
        val e = assertThrows(RadioReadException::class.java) {
            Dm32Session(fixedAnswerFake(full)).pcAsk("Status", 'S', expectLen = 64)
        }
        assertEquals("Status answer checksum did not match", e.message)
    }

    @Test fun settingsRefusesARangeOutsideTheBlock() {
        val s = Dm32Session(FakeSerialPort { ByteArray(0) })
        assertEquals(
            "that settings range is outside the block",
            assertThrows(IllegalArgumentException::class.java) { s.settings(-1, 16) }.message,
        )
        assertThrows(IllegalArgumentException::class.java) { s.settings(0, 0) }
        assertThrows(IllegalArgumentException::class.java) { s.settings(0, SETTINGS_MAX_READ + 1) }
        assertThrows(IllegalArgumentException::class.java) { s.settings(SETTINGS_BYTES, 1) }
        // An offset near Int.MAX_VALUE overflows `offset + len` to negative, so the old check passed it.
        assertThrows(IllegalArgumentException::class.java) { s.settings(Int.MAX_VALUE, 1) }
        assertThrows(IllegalArgumentException::class.java) { s.settings(SETTINGS_BYTES - 1, 2) }
    }

    @Test fun zonesAndChannelsRefuseNegativeIndexes() {
        val s = Dm32Session(FakeSerialPort { ByteArray(0) })
        assertThrows(IllegalArgumentException::class.java) { s.zones(-1) }
        // The frame carries the first zone in one byte; 300 would silently read zone 44.
        assertThrows(IllegalArgumentException::class.java) { s.zones(256) }
        assertThrows(IllegalArgumentException::class.java) { s.zones(Int.MAX_VALUE) }
        assertThrows(IllegalArgumentException::class.java) { s.zoneChannels(-1, 0) }
        assertThrows(IllegalArgumentException::class.java) { s.zoneChannels(0, -1) }
        // The frame carries the zone in one byte; 256 would silently read zone 0.
        assertThrows(IllegalArgumentException::class.java) { s.zoneChannels(256, 0) }
        assertThrows(IllegalArgumentException::class.java) { s.zoneChannels(Int.MAX_VALUE, 0) }
    }

    @Test fun channelSectorRefusesASectorOrPartOutsideTheArea() {
        val s = Dm32Session(FakeSerialPort { ByteArray(0) })
        assertThrows(IllegalArgumentException::class.java) { s.channelSector(-1, 0) }
        assertThrows(IllegalArgumentException::class.java) { s.channelSector(CH_SECTORS, 0) }
        assertThrows(IllegalArgumentException::class.java) { s.channelSector(0, 4) }
    }

    @Test fun areaReadbackRefusesAnUnknownAreaThenBadParts() {
        val s = Dm32Session(FakeSerialPort { ByteArray(0) })
        val unknown = assertThrows(IllegalStateException::class.java) { s.areaReadback(9, 0, 0) }
        assertEquals("that area is not on the read-back list", unknown.message)
        assertThrows(IllegalArgumentException::class.java) { s.areaReadback(0, 0, 4) }
        assertThrows(IllegalArgumentException::class.java) { s.areaReadback(0, PC_AREA_SECTORS.getValue(0), 0) }
    }

    @Test fun sectorCrcsRefusesAnyOtherArea() {
        val s = Dm32Session(FakeSerialPort { ByteArray(0) })
        assertThrows(IllegalArgumentException::class.java) { s.sectorCrcs(1) }
    }

    @Test fun backupFromReadsTheTailBlockAndAnEmptyRange() {
        val flash = ByteArray(Dm32Protocol.BLOCK_SIZE + 100) { (it % 251).toByte() }
        val port = programmingFake(flash)
        val s = Dm32Session(port) { }
        s.enterProgram()
        assertArrayEquals(flash, s.backupFrom(0, flash.size))
        assertTrue(s.backupFrom(0, 0).isEmpty())
    }

    @Test fun aZeroLengthAnswerIsRefused() {
        val frame = byteArrayOf(0xAB.toByte(), 0xCD.toByte(), ('k'.code or 0x80).toByte(), 0, 0)
        val e = assertThrows(RadioReadException::class.java) {
            Dm32Session(fixedAnswerFake(frame)).pcAsk("Zones", 'k')
        }
        assertEquals("Zones answer was 0 bytes, expected at most 1030", e.message)
    }

    /** Walks the programming handshake, failing at the one step named by [fail]. */
    private fun handshakeFake(fail: String): FakeSerialPort = FakeSerialPort { w ->
        when {
            w.contentEquals("PSEARCH".toByteArray()) -> byteArrayOf(0x06) + RADIO_MODEL.toByteArray(Charsets.US_ASCII)
            fail == "password" && w.contentEquals("PASSSTA".toByteArray()) -> byteArrayOf(0x50, 1, 0)
            w.contentEquals("PASSSTA".toByteArray()) -> byteArrayOf(0x50, 0, 0)
            fail == "sysinfo" && w.contentEquals("SYSINFO".toByteArray()) -> ByteArray(0)
            w.contentEquals("SYSINFO".toByteArray()) -> ack
            w[0] == 0x56.toByte() -> ByteArray(11)
            fail == "program" && w.size == 12 && w[4] == 0x0C.toByte() -> ByteArray(0)
            w.size == 12 && w[4] == 0x0C.toByte() -> ack
            w.size == 1 && w[0] == 0x02.toByte() -> ByteArray(8) { 0xFF.toByte() }
            fail == "final" && w.contentEquals(ack) -> ByteArray(0)
            w.contentEquals(ack) -> ack
            else -> ByteArray(0)
        }
    }

    @Test fun enterProgramRefusesARadioWithAProgrammingPassword() {
        val e = assertThrows(IllegalStateException::class.java) {
            Dm32Session(handshakeFake("password")) { }.enterProgram()
        }
        assertEquals("the radio has a programming password set", e.message)
    }

    @Test fun enterProgramRefusesWhenSysinfoDoesNotAnswer() {
        val e = assertThrows(IllegalStateException::class.java) {
            Dm32Session(handshakeFake("sysinfo")) { }.enterProgram()
        }
        assertEquals("no system info answer", e.message)
    }

    @Test fun enterProgramRefusesWhenTheProgramHandshakeFails() {
        val e = assertThrows(IllegalStateException::class.java) {
            Dm32Session(handshakeFake("program")) { }.enterProgram()
        }
        assertEquals("the radio did not enter programming mode", e.message)
    }

    @Test fun enterProgramRefusesWhenTheFinalAckIsMissing() {
        val e = assertThrows(IllegalStateException::class.java) {
            Dm32Session(handshakeFake("final")) { }.enterProgram()
        }
        assertEquals("programming mode handshake failed", e.message)
    }

    // ---- the bench telemetry record (slice C, docs/BENCH-TELEMETRY.md) ----

    @Test fun benchTelemetryReadsThe16ByteRecord() {
        val record = ByteArray(BENCH_TELEMETRY_BYTES)
        val s = Dm32Session(readoutFake(mapOf('v' to record)))
        assertArrayEquals(record, s.benchTelemetry())
    }

    @Test fun benchTelemetryReturnsNullWhenTheFirmwareDoesNotAnswer16Bytes() {
        val s = Dm32Session(readoutFake(mapOf('v' to ByteArray(12))))
        assertNull(s.benchTelemetry())
    }

    @Test fun benchTelemetryReturnsNullWhenTheCommandIsRefused() {
        val s = Dm32Session(readoutFake(mapOf('v' to byteArrayOf(0))))
        assertNull(s.benchTelemetry())
    }

    @Test fun benchTelemetrySendsOnlyVWithNoClear() {
        val port = readoutFake(mapOf('v' to ByteArray(BENCH_TELEMETRY_BYTES)))
        Dm32Session(port).benchTelemetry()
        val frame = port.writes.single { it.size >= 6 && it[0] == 0xAB.toByte() }
        assertEquals('v'.code, frame[2].toInt())
        assertEquals(0, frame[3].toInt() and 0xFF)
        assertEquals(0, frame[4].toInt() and 0xFF)
    }
}

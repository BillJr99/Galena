package com.billmongan.galena.companion

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

/** The N6 street-map cable flow and the controller around it (`src/port.c` n/m/p, docs/APRS-MAP.md). */
class MapFlowTest {
    @get:Rule val tmp = TemporaryFolder()

    private inner class MapFake(private val stopAfterFirstMapSector: Boolean = false) : SerialPort {
        val writes = mutableListOf<ByteArray>()
        private var mapWrites = 0
        private val part = ByteArray(PART_BYTES) { (it % 251).toByte() }
        override fun write(data: ByteArray) {
            writes += data
            respond(data)
        }

        /** Serves the programming handshake, a 1 KB `r` answer and a one-byte yes for `n`/`m`/`p`. */
        private fun respond(w: ByteArray) {
            pending += when {
                w.contentEquals("PSEARCH".toByteArray()) -> byteArrayOf(0x06) + "DP570UV".toByteArray()
                w.contentEquals("PASSSTA".toByteArray()) -> byteArrayOf(0x50, 0, 0)
                w.contentEquals("SYSINFO".toByteArray()) -> byteArrayOf(0x06)
                w.size == 12 && w[4] == 0x0C.toByte() -> byteArrayOf(0x06)
                w.size == 1 && w[0] == 0x02.toByte() -> ByteArray(8) { 0xFF.toByte() }
                w.contentEquals(byteArrayOf(0x06)) -> byteArrayOf(0x06)
                w.size >= 6 && w[0] == 0xAB.toByte() && w[1] == 0xCD.toByte() -> {
                    val cmd = w[2].toInt().toChar()
                    val payload = w.copyOfRange(5, w.size - 1)
                    when (cmd) {
                        'r' -> mapPcAnswer('r', part)
                        'm' -> {
                            mapWrites++
                            // The cable dies during the second sector: no answer goes back.
                            if (stopAfterFirstMapSector && mapWrites > 1) ByteArray(0) else mapPcAnswer(cmd, byteArrayOf(1))
                        }
                        'n', 'p' -> mapPcAnswer(cmd, byteArrayOf(1))
                        else -> ByteArray(0)
                    }
                }
                else -> ByteArray(0)
            }
        }

        private var pending = ByteArray(0)
        override fun read(count: Int, timeoutMs: Long): ByteArray {
            val n = minOf(count, pending.size)
            return pending.copyOfRange(0, n).also { pending = pending.copyOfRange(n, pending.size) }
        }
        override fun drop() { pending = ByteArray(0) }
    }

    /** The PC-link request payload bytes a frame carries, or null when [w] is not a request. */
    private fun request(w: ByteArray): Pair<Char, ByteArray>? {
        if (w.size < 7 || w[0] != 0xAB.toByte() || w[1] != 0xCD.toByte()) return null
        return w[2].toInt().toChar() to w.copyOfRange(5, w.size - 1)
    }

    private fun le16(b: ByteArray, at: Int): Int = (b[at].toInt() and 0xFF) or ((b[at + 1].toInt() and 0xFF) shl 8)

    @Test fun mapAreaReadsEverySectorAndPart() {
        val port = MapFake()
        val s = Dm32Session(port) { }.also { it.enterProgram() }
        val area = s.mapArea()
        assertEquals(MAP_SAVE_MAX, area.size)
        // 176 sectors x 4 parts, and the repeating fixture shows the right offsets came back.
        assertEquals(176 * 4, port.writes.count { request(it)?.first == 'r' })
        assertEquals((0 % 251).toByte(), area[0])
        assertEquals((1023 % 251).toByte(), area[1023])
    }

    @Test fun mapWriteStartsOnceAndWritesTheHeaderSectorLast() {
        val port = MapFake()
        val s = Dm32Session(port) { }.also { it.enterProgram() }
        val image = ByteArray(2 * 4096)
        s.mapWrite(image)
        val cmds = port.writes.mapNotNull { request(it) }
        assertEquals('n', cmds.first().first)
        val sectors = cmds.filter { it.first == 'm' }.map { le16(it.second, 1) }.distinct()
        assertEquals(listOf(1, 0), sectors)
        assertTrue("every m frame says it was checked", cmds.filter { it.first == 'm' }.all { it.second[0].toInt() == 1 })
    }

    @Test fun mapPutBackWritesTheMarkSectorLast() {
        val port = MapFake()
        val s = Dm32Session(port) { }.also { it.enterProgram() }
        s.mapPutBack(ByteArray(MAP_SAVE_MAX))
        val put = port.writes.mapNotNull { request(it) }.filter { it.first == 'p' }
        val sectors = put.map { le16(it.second, 1) }.distinct()
        assertEquals(MAP_SAVE_MAX / 4096, sectors.size)
        assertEquals(1, sectors.first())
        assertEquals(MAP_FLAG_SECTOR, sectors.last())
        assertTrue("the mark sector was written before the header", sectors.indexOf(0) < sectors.indexOf(MAP_FLAG_SECTOR))
    }

    @Test fun aCutTransferThrowsBeforeTheHeaderSectorIsWritten() {
        val port = MapFake(stopAfterFirstMapSector = true)
        val s = Dm32Session(port) { }.also { it.enterProgram() }
        var threw = false
        try {
            s.mapWrite(ByteArray(4 * 4096))
        } catch (_: RuntimeException) {
            threw = true
        }
        assertTrue("the lost answer must stop the load", threw)
        // The header sector is written last, so a load stopped here has no complete image; the radio
        // marks nothing good until the whole header arrives with a matching CRC (src/port.c).
        val sectors = port.writes.mapNotNull { request(it) }
            .filter { it.first == 'm' }.map { le16(it.second, 1) }
        assertTrue("the header sector went out before the cut", sectors.none { it == 0 })
        assertEquals(listOf(1, 2), sectors)
    }

    @Test fun aSavedAreaIsKeptAndPutBackWithoutTouchingARadioThatHasNone() {
        val dir = tmp.newFolder()
        val savedFile = { java.io.File(dir, MAP_AREA_FILE_NAME) }
        val port = MapFake()
        val c = MapController({ Dm32Session(port) }, savedFile)
        c.saveArea()
        assertTrue(c.hasSavedArea)
        val expected = ByteArray(MAP_SAVE_MAX) { (it % 251).toByte() }
        assertArrayEquals(expected, savedFile().readBytes())

        port.writes.clear()
        val none = MapController({ Dm32Session(port) }, { java.io.File(dir, "none.bin") })
        assertEquals("That backup holds no street-map area; nothing was written.", none.putBack(null))
        assertTrue("no map command was sent", port.writes.none { request(it)?.first?.let { c -> c == 'n' || c == 'm' || c == 'p' } == true })
    }

    @Test fun aBadMapFileIsRefusedBeforeAnythingIsSent() {
        val dir = tmp.newFolder()
        val port = MapFake()
        val c = MapController({ Dm32Session(port) }, { java.io.File(dir, MAP_AREA_FILE_NAME) })
        val r = c.loadMap(ByteArray(100))
        assertTrue(r.contains("not a sector-sized"))
        assertTrue(port.writes.none { request(it)?.first?.let { c -> c == 'n' || c == 'm' || c == 'p' } == true })
    }

    private fun mapPcAnswer(cmd: Char, payload: ByteArray): ByteArray {
        val f = ByteArray(6 + payload.size)
        f[0] = 0xAB.toByte(); f[1] = 0xCD.toByte(); f[2] = (cmd.code or 0x80).toByte()
        f[3] = (payload.size and 0xFF).toByte(); f[4] = (payload.size shr 8 and 0xFF).toByte()
        payload.copyInto(f, 5)
        var s = (f[2].toInt() and 0xFF) + (f[3].toInt() and 0xFF) + (f[4].toInt() and 0xFF)
        for (b in payload) s += b.toInt() and 0xFF
        f[5 + payload.size] = (s and 0xFF).toByte()
        return f
    }
}

package com.billmongan.galena.companion

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File

/** The N6 street-map area as the read-only Companion sees it (`src/port.c` area 4, docs/APRS-MAP.md). */
class MapFlowTest {
    @get:Rule val tmp = TemporaryFolder()

    /** A fake radio that serves [area] as read-back area 4, one 1 KB part at a time. */
    private inner class AreaFake(private val area: ByteArray) : SerialPort {
        val writes = mutableListOf<ByteArray>()
        override fun write(data: ByteArray) {
            writes += data
            pending += respond(data)
        }

        private fun respond(w: ByteArray): ByteArray = when {
            w.contentEquals("PSEARCH".toByteArray()) -> byteArrayOf(0x06) + "DP570UV".toByteArray()
            w.contentEquals("PASSSTA".toByteArray()) -> byteArrayOf(0x50, 0, 0)
            w.contentEquals("SYSINFO".toByteArray()) -> byteArrayOf(0x06)
            w.size == 12 && w[4] == 0x0C.toByte() -> byteArrayOf(0x06)
            w.size == 1 && w[0] == 0x02.toByte() -> ByteArray(8) { 0xFF.toByte() }
            w.contentEquals(byteArrayOf(0x06)) -> byteArrayOf(0x06)
            w.size >= 6 && w[0] == 0xAB.toByte() && w[1] == 0xCD.toByte() && w[2] == 'r'.code.toByte() -> {
                val payload = w.copyOfRange(5, w.size - 1)
                val sector = (payload[1].toInt() and 0xFF) or ((payload[2].toInt() and 0xFF) shl 8)
                val part = payload[3].toInt()
                val at = sector * 4096 + part * 1024
                pcAnswer('r', area.copyOfRange(at, at + 1024))
            }
            else -> ByteArray(0)
        }

        private var pending = ByteArray(0)
        override fun read(count: Int, timeoutMs: Long): ByteArray {
            val n = minOf(count, pending.size)
            return pending.copyOfRange(0, n).also { pending = pending.copyOfRange(n, pending.size) }
        }
        override fun drop() { pending = ByteArray(0) }
    }

    /** The committed saved-area fixture: the made-up town in an otherwise blank area. */
    private fun fixtureArea(): ByteArray {
        var dir: File? = File(System.getProperty("user.dir") ?: ".")
        while (dir != null) {
            val candidate = File(dir, "tests/data/n2mp_town_area.bin")
            if (candidate.isFile) return candidate.readBytes()
            dir = dir.parentFile
        }
        throw AssertionError("tests/data/n2mp_town_area.bin not found above ${System.getProperty("user.dir")}")
    }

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

    @Test fun mapAreaReadsEverySectorAndPart() {
        val area = fixtureArea()
        val port = AreaFake(area)
        val got = Dm32Session(port) { }.let { it.enterProgram(); it.mapArea() }
        assertArrayEquals(area, got)
        // 176 sectors x 4 parts, through the read command only.
        assertEquals(176 * 4, port.writes.count {
            it.size >= 6 && it[0] == 0xAB.toByte() && it[1] == 0xCD.toByte() && it[2] == 'r'.code.toByte()
        })
    }

    @Test fun describeNamesNoMapValidMapAndDamaged() {
        assertEquals(MapAreaState.Empty, MapAreaController.describe(ByteArray(MAP_SAVE_MAX)))

        val valid = MapAreaController.describe(fixtureArea())
        assertTrue("the fixture is a valid map, not $valid", valid is MapAreaState.Valid)
        assertTrue((valid as MapAreaState.Valid).size > 256)
        assertTrue(valid.name.isNotEmpty())

        val broken = fixtureArea().copyOf()
        broken[12] = (broken[12].toInt() xor 0xFF).toByte()
        assertTrue(MapAreaController.describe(broken) is MapAreaState.Damaged)

        val notMap = fixtureArea().copyOf()
        notMap[0] = 0x00
        assertTrue(MapAreaController.describe(notMap) is MapAreaState.Damaged)
    }

    @Test fun savingTheAreaWritesTheExactFileTheWebPageTakesBack() {
        val area = fixtureArea()
        val dir = tmp.newFolder()
        val savedFile = { File(dir, MAP_AREA_FILE_NAME) }
        val c = MapAreaController({ Dm32Session(AreaFake(area)) }, savedFile)
        val status = c.saveArea()
        assertTrue(status.contains("Saved the street-map area"))
        assertTrue(c.hasSavedArea)
        assertArrayEquals(area, savedFile().readBytes())
    }

    @Test fun noWriteCommandIsEverSent() {
        val port = AreaFake(fixtureArea())
        val s = Dm32Session(port) { }.also { it.enterProgram() }
        s.mapArea()
        assertTrue(
            "a map command was sent",
            port.writes.none {
                it.size >= 6 && it[0] == 0xAB.toByte() && it[1] == 0xCD.toByte() &&
                    it[2].toInt().toChar() in charArrayOf('n', 'm', 'p')
            },
        )
    }
}

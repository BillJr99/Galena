package com.billmongan.galena.companion

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File
import java.util.zip.CRC32

/** The N6 street-map area as the read-only Companion sees it (`src/port.c` area 4, docs/APRS-MAP.md). */
class MapFlowTest {
    @get:Rule val tmp = TemporaryFolder()

    /** A fake radio that serves [area] as read-back area 4, one 1 KB part at a time. */
    private inner class AreaFake(
        private val area: ByteArray,
        private val failReads: Boolean = false,
        private val writeBudget: Int = Int.MAX_VALUE,
    ) : SerialPort {
        val writes = mutableListOf<ByteArray>()
        var budget = writeBudget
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
                if (failReads) ByteArray(0) else {
                    val payload = w.copyOfRange(5, w.size - 1)
                    val sector = (payload[1].toInt() and 0xFF) or ((payload[2].toInt() and 0xFF) shl 8)
                    val part = payload[3].toInt()
                    val at = sector * 4096 + part * 1024
                    pcAnswer('r', area.copyOfRange(at, at + 1024))
                }
            }
            w.size >= 6 && w[0] == 0xAB.toByte() && w[1] == 0xCD.toByte() && w[2] == 'n'.code.toByte() ->
                pcAnswer('n', byteArrayOf(1))
            w.size >= 6 && w[0] == 0xAB.toByte() && w[1] == 0xCD.toByte() &&
                (w[2] == 'm'.code.toByte() || w[2] == 'p'.code.toByte()) ->
                if (budget > 0) { budget--; pcAnswer(w[2].toInt().toChar(), byteArrayOf(1)) } else ByteArray(0)
            else -> ByteArray(0)
        }

        private var pending = ByteArray(0)
        override fun read(count: Int, timeoutMs: Long): ByteArray {
            val n = minOf(count, pending.size)
            return pending.copyOfRange(0, n).also { pending = pending.copyOfRange(n, pending.size) }
        }
        override fun drop() { pending = ByteArray(0) }
    }

    /** A fake radio whose street-map area really changes when m/p sectors are written. */
    private inner class LiveFake(
        private val initial: ByteArray,
        private val writeBudget: Int = Int.MAX_VALUE,
    ) : SerialPort {
        var radio = initial.copyOf()
        val writes = mutableListOf<ByteArray>()
        private var pending = ByteArray(0)
        var budget = writeBudget

        override fun write(data: ByteArray) { writes += data; pending += respond(data) }

        override fun read(count: Int, timeoutMs: Long): ByteArray {
            val n = minOf(count, pending.size)
            return pending.copyOfRange(0, n).also { pending = pending.copyOfRange(n, pending.size) }
        }

        override fun drop() { pending = ByteArray(0) }

        private fun respond(w: ByteArray): ByteArray = when {
            w.contentEquals("PSEARCH".toByteArray()) -> byteArrayOf(0x06) + "DP570UV".toByteArray()
            w.contentEquals("PASSSTA".toByteArray()) -> byteArrayOf(0x50, 0, 0)
            w.contentEquals("SYSINFO".toByteArray()) -> byteArrayOf(0x06)
            w.size == 12 && w[4] == 0x0C.toByte() -> byteArrayOf(0x06)
            w.size == 1 && w[0] == 0x02.toByte() -> ByteArray(8) { 0xFF.toByte() }
            w.contentEquals(byteArrayOf(0x06)) -> byteArrayOf(0x06)
            w.size >= 6 && w[0] == 0xAB.toByte() && w[1] == 0xCD.toByte() && w[2] == 'r'.code.toByte() -> {
                val payload = w.copyOfRange(5, w.size - 1)
                val at = ((payload[1].toInt() and 0xFF) or ((payload[2].toInt() and 0xFF) shl 8)) * 4096 +
                    payload[3].toInt() * 1024
                pcAnswer('r', radio.copyOfRange(at, at + 1024))
            }
            w.size >= 6 && w[0] == 0xAB.toByte() && w[1] == 0xCD.toByte() && w[2] == 'n'.code.toByte() -> {
                // The firmware blanks its mark on a start, before any sector.
                for (i in MAP_SAVE_MAX - 4096 until MAP_SAVE_MAX - 4096 + 4) radio[i] = 0xFF.toByte()
                pcAnswer('n', byteArrayOf(1))
            }
            w.size >= 6 && w[0] == 0xAB.toByte() && w[1] == 0xCD.toByte() &&
                (w[2] == 'm'.code.toByte() || w[2] == 'p'.code.toByte()) -> {
                if (budget > 0) {
                    budget--
                    val payload = w.copyOfRange(5, w.size - 1)
                    val sector = (payload[1].toInt() and 0xFF) or ((payload[2].toInt() and 0xFF) shl 8)
                    val part = payload[3].toInt()
                    val data = payload.copyOfRange(4, 4 + 1024)
                    data.copyInto(radio, sector * 4096 + part * 1024)
                    if (w[2] == 'm'.code.toByte() && sector == 0 && part == 3) mark(radio)
                    pcAnswer(w[2].toInt().toChar(), byteArrayOf(1))
                } else ByteArray(0)
            }
            else -> ByteArray(0)
        }
    }

    /** Sets the OK mark in an area's last sector (`src/aprs_map.h`). */
    private fun mark(area: ByteArray) {
        val at = MAP_SAVE_MAX - 4096
        area[at] = 0x4E.toByte(); area[at + 1] = 0x32.toByte()
        area[at + 2] = 0x4F.toByte(); area[at + 3] = 0x4B.toByte()
    }

    /** A clean, marked, valid map with [variant] folded into one payload byte. */
    private fun goodArea(variant: Int): ByteArray {
        val area = fixtureArea()
        area[300] = (area[300].toInt() xor (variant * 7 + 1)).toByte()
        val size = le32(area, 8)
        writeLe32(area, 12, CRC32().apply { update(area, 256, size - 256) }.value.toInt())
        mark(area)
        return area
    }

    /** The same map as a picked `.n2map` file, header length only. */
    private fun mapFile(variant: Int): ByteArray = goodArea(variant).copyOf(le32(goodArea(variant), 8))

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

    @Test fun aFailedLoadThenRetryKeepsTheFirstCopyAndPutBackRestoresIt() {
        val fake = LiveFake(goodArea(0), writeBudget = 1)
        val dir = tmp.newFolder()
        val savedFile = File(dir, MAP_AREA_FILE_NAME)
        val first = MapAreaController({ Dm32Session(fake) }, { savedFile })
        val died = first.loadMap(mapFile(1))
        assertTrue(died, died.contains("old mark is gone"))
        assertArrayEquals(goodArea(0), savedFile.readBytes())

        fake.budget = Int.MAX_VALUE
        val retry = MapAreaController({ Dm32Session(fake) }, { savedFile })
        val loaded = retry.loadMap(mapFile(1))
        assertTrue(loaded, loaded.contains("Street map loaded"))

        val back = MapAreaController({ Dm32Session(fake) }, { savedFile })
        assertTrue(back.restoreArea(savedFile.readBytes()).contains("restored"))
        assertArrayEquals(goodArea(0), fake.radio)
    }

    @Test fun aCutRightAfterTheMarkWentStillRestoresTheFirstCopy() {
        val fake = LiveFake(goodArea(0), writeBudget = 0)
        val dir = tmp.newFolder()
        val savedFile = File(dir, MAP_AREA_FILE_NAME)
        writeDurable(savedFile, goodArea(0))
        val cut = MapAreaController({ Dm32Session(fake) }, { savedFile })
        assertTrue(cut.loadMap(mapFile(1)).contains("old mark is gone"))
        // The header still reads Valid, but the mark is gone, so the saved copy is kept.
        assertArrayEquals(goodArea(0), savedFile.readBytes())

        fake.budget = Int.MAX_VALUE
        val retry = MapAreaController({ Dm32Session(fake) }, { savedFile })
        assertTrue(retry.loadMap(mapFile(1)).contains("Street map loaded"))
        val back = MapAreaController({ Dm32Session(fake) }, { savedFile })
        assertTrue(back.restoreArea(savedFile.readBytes()).contains("restored"))
        assertArrayEquals(goodArea(0), fake.radio)
    }

    @Test fun twoCopiesInOneSecondKeepTheirOrder() {
        val names = listOf("20270102-005735", "20270102-005735-2", "20270102-005736").map { "galena-street-area-$it.bin" }
        assertEquals(names, oldestFirst(names.reversed().map { File(it) }).map { it.name })
    }

    @Test fun sevenGoodMapsKeepTheFirstCopyByName() {
        val fake = LiveFake(goodArea(0))
        val dir = tmp.newFolder()
        val savedFile = File(dir, MAP_AREA_FILE_NAME)
        for (v in 1..7) {
            val c = MapAreaController({ Dm32Session(fake) }, { savedFile })
            assertTrue("map $v loaded", c.loadMap(mapFile(v)).contains("Street map loaded"))
        }
        val copies = dir.listFiles { f -> f.name.startsWith("galena-street-area-") } ?: arrayOf()
        assertTrue("first copy lost: ${copies.map { it.name }}", copies.any { it.readBytes().contentEquals(goodArea(0)) })
        assertTrue("kept ${copies.size} copies", copies.size <= 5)
    }

    @Test fun aBadMapFileIsRefusedBeforeAnythingIsSent() {
        val img = fixtureImage()
        assertTrue(MapAreaController.checkImage(img) is ImageCheck.Ok)
        val bad = img.copyOf(); bad[12] = (bad[12].toInt() xor 0xFF).toByte()
        assertTrue(MapAreaController.checkImage(bad) is ImageCheck.Bad)
        val fake = LiveFake(goodArea(0))
        val dir = tmp.newFolder()
        val c = MapAreaController({ Dm32Session(fake) }, { File(dir, MAP_AREA_FILE_NAME) })
        val status = c.loadMap(bad)
        assertTrue(status, status.contains("not loaded"))
        assertTrue(fake.writes.none {
            it.size >= 6 && it[0] == 0xAB.toByte() && it[1] == 0xCD.toByte()
        })
    }

    @Test fun aCancelDuringTheWriteSaysTheRadioHasNoMap() {
        val fake = LiveFake(goodArea(0))
        val dir = tmp.newFolder()
        val savedFile = File(dir, MAP_AREA_FILE_NAME)
        val c = MapAreaController({ Dm32Session(fake) }, { savedFile })
        val fired = java.util.concurrent.atomic.AtomicBoolean(false)
        val worker = kotlin.concurrent.thread {
            c.loadMap(mapFile(1)) { _, _ ->
                if (!fired.get() && c.phase == "writing") { fired.set(true); c.cancel() }
            }
        }
        worker.join(10_000)
        assertTrue(c.status, c.status.contains("no map"))
        assertArrayEquals(goodArea(0), savedFile.readBytes())
    }

    @Test fun aCutDuringRestoreSaysToTryAgain() {
        val fake = LiveFake(goodArea(0), writeBudget = 2)
        val c = MapAreaController({ Dm32Session(fake) }, { File(tmp.newFolder(), MAP_AREA_FILE_NAME) })
        val status = c.restoreArea(goodArea(0))
        assertTrue(status, status.contains("may show no map"))
    }

    @Test fun aFailedMoveWritesNothingToTheRadioOrTheFile() {
        val dir = tmp.newFolder()
        val savedFile = File(dir, MAP_AREA_FILE_NAME)
        writeDurable(savedFile, goodArea(0))
        val fake = LiveFake(goodArea(1))
        val c = MapAreaController({ Dm32Session(fake) }, { savedFile })
        c.renameOp = { _, _ -> false }
        val status = c.loadMap(mapFile(2))
        assertTrue(status, status.contains("could not keep"))
        assertArrayEquals(goodArea(0), savedFile.readBytes())
        assertTrue(fake.writes.none {
            it.size >= 6 && it[0] == 0xAB.toByte() && it[1] == 0xCD.toByte() &&
                it[2].toInt().toChar() in charArrayOf('n', 'm', 'p')
        })
    }

    private fun fixtureImage(): ByteArray {
        var dir: File? = File(System.getProperty("user.dir") ?: ".")
        while (dir != null) {
            val candidate = File(dir, "tests/data/n2mp_town.n2map")
            if (candidate.isFile) return candidate.readBytes()
            dir = dir.parentFile
        }
        throw AssertionError("tests/data/n2mp_town.n2map not found above ${System.getProperty("user.dir")}")
    }

    @Test fun describeNamesNoMapValidMapAndDamaged() {
        assertEquals(MapAreaState.Empty, MapAreaController.describe(ByteArray(MAP_SAVE_MAX) { 0xFF.toByte() }))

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

    /** A copy of the fixture whose real CRC has bit 31 set ([high]) or clear, stored correctly. */
    private fun areaWithCrc(high: Boolean): ByteArray {
        val base = fixtureArea()
        val size = le32(base, 8)
        for (v in 0..255) {
            val a = base.copyOf()
            a[256] = v.toByte()
            val crc = CRC32().apply { update(a, 256, size - 256) }.value
            if ((crc ushr 31 and 1L) == (if (high) 1L else 0L)) {
                writeLe32(a, 12, crc.toInt())
                return a
            }
        }
        throw AssertionError("no byte gives the wanted CRC top bit")
    }

    private fun le32(b: ByteArray, at: Int): Int =
        (b[at].toInt() and 0xFF) or ((b[at + 1].toInt() and 0xFF) shl 8) or
            ((b[at + 2].toInt() and 0xFF) shl 16) or ((b[at + 3].toInt() and 0xFF) shl 24)

    private fun writeLe32(b: ByteArray, at: Int, v: Int) {
        b[at] = v.toByte(); b[at + 1] = (v shr 8).toByte()
        b[at + 2] = (v shr 16).toByte(); b[at + 3] = (v shr 24).toByte()
    }

    /** A CRC at or above 0x80000000 must not read as damaged: le32 is signed. */
    @Test fun aHighBitCrcIsStillAValidMap() {
        val high = MapAreaController.describe(areaWithCrc(high = true))
        assertTrue("a high-bit CRC was called $high", high is MapAreaState.Valid)
        assertTrue((high as MapAreaState.Valid).crc >= 0x80000000L)
        val low = MapAreaController.describe(areaWithCrc(high = false))
        assertTrue("a low-bit CRC was called $low", low is MapAreaState.Valid)
        assertTrue((low as MapAreaState.Valid).crc < 0x80000000L)
    }

    @Test fun savingTheAreaWritesTheExactFileTheWebPageTakesBack() {
        val area = fixtureArea()
        val dir = tmp.newFolder()
        val savedFile = { File(dir, MAP_AREA_FILE_NAME) }
        val c = MapAreaController({ Dm32Session(AreaFake(area)) }, savedFile)
        val status = c.saveArea()
        assertTrue(status, status.contains("the first copy"))
        assertTrue(c.hasSavedArea)
        assertArrayEquals(area, savedFile().readBytes())
    }

    @Test fun anUnchangedAreaIsNotWrittenAgain() {
        val area = fixtureArea()
        val dir = tmp.newFolder()
        val file = File(dir, MAP_AREA_FILE_NAME)
        writeDurable(file, area)
        val c = MapAreaController({ Dm32Session(AreaFake(area)) }, { file })
        val again = c.saveArea()
        assertTrue(again, again.contains("already holds"))
    }

    @Test fun progressReportsBytesAndACancelWritesNothing() {
        val area = fixtureArea()
        val dir = tmp.newFolder()
        val savedFile = { File(dir, MAP_AREA_FILE_NAME) }
        var last = 0
        val c = MapAreaController({ Dm32Session(AreaFake(area)) }, savedFile)
        c.saveArea { done, _ -> last = done }
        assertEquals(MAP_SAVE_MAX, last)

        val cancelDir = tmp.newFolder()
        val cancelFile = { File(cancelDir, MAP_AREA_FILE_NAME) }
        val cancelled = MapAreaController({ Dm32Session(AreaFake(area)) }, cancelFile)
        var cancelAt = 0
        val cancelStatus = cancelled.saveArea { done, _ ->
            cancelAt = done
            if (done >= 10 * PART_BYTES) cancelled.cancel()
        }
        assertTrue(cancelStatus.contains("Cancelled"))
        assertFalse(cancelFile().exists())
        assertTrue("the read ran on to $cancelAt bytes", cancelAt <= 11 * PART_BYTES)
    }

    @Test fun aTruncatedOrShortAreaIsDamaged() {
        assertTrue(MapAreaController.describe(fixtureArea().copyOf(546)) is MapAreaState.Damaged)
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

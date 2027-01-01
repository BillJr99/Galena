package com.billmongan.galena.companion

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

/** The whole read-only flow against a scripted radio with a made-up channel area. */
class BackupFlowTest {
    @get:Rule val tmp = TemporaryFolder()

    private class AreaFake(
        private val base: ByteArray,
        private val area: ByteArray,
        private val mapArea: ByteArray? = null,
        private val failMap: Boolean = false,
    ) : SerialPort {
        var writes = 0
        var mapReads = 0
        private var last = ByteArray(0)
        private var pending = ByteArray(0)

        override fun write(data: ByteArray) {
            writes++; last = data
            pending += respond(data)
        }

        override fun read(count: Int, timeoutMs: Long): ByteArray {
            val n = minOf(count, pending.size)
            return pending.copyOfRange(0, n).also { pending = pending.copyOfRange(n, pending.size) }
        }

        /** The answer to the last request frame. */
        private fun respond(w: ByteArray): ByteArray {
            val ack = byteArrayOf(0x06)
            return when {
                // the read-only handshake (Dm32Session.enterProgram)
                lastIs("PSEARCH") -> ack + "DP570UV".toByteArray().copyOf(7)
                lastIs("PASSSTA") -> byteArrayOf(0x50, 0, 0)
                lastIs("SYSINFO") -> ack
                lastStarts(0x56) -> ByteArray(11)
                lastIs(byteArrayOf(-1, -1, -1, -1, 0x0C) + "PROGRAM".toByteArray()) -> ack
                lastIs(byteArrayOf(0x02)) -> ByteArray(8) { 0xFF.toByte() }
                lastIs(ack) -> ack
                lastStarts(0x52) -> {
                    val a = (w[1].toInt() and 0xFF) or ((w[2].toInt() and 0xFF) shl 8) or ((w[3].toInt() and 0xFF) shl 16)
                    val n = (w[4].toInt() and 0xFF) or ((w[5].toInt() and 0xFF) shl 8)
                    val src = if (a < base.size) base else area
                    val at = if (a < base.size) a else a - CHANNEL_BASE
                    byteArrayOf(0x57) + w.copyOfRange(1, 4) + w.copyOfRange(4, 6) + src.copyOfRange(at, at + n)
                }
                // An older firmware refuses an unknown PC command; a failing map cable answers nothing.
                lastStarts(0xAB.toByte()) -> when {
                    failMap && w[2] == 'r'.code.toByte() -> ByteArray(0)
                    mapArea != null && w[2] == 'r'.code.toByte() -> {
                        val payload = w.copyOfRange(5, w.size - 1)
                        val sector = (payload[1].toInt() and 0xFF) or ((payload[2].toInt() and 0xFF) shl 8)
                        val part = payload[3].toInt()
                        val at = sector * 4096 + part * 1024
                        mapReads++
                        pcAnswer('r', mapArea.copyOfRange(at, at + 1024))
                    }
                    else -> pcRefusal(w[2])
                }
                else -> ByteArray(0)
            }
        }

        private fun lastIs(b: ByteArray) = last.contentEquals(b)
        private fun lastIs(s: String) = last.contentEquals(s.toByteArray())
        private fun lastStarts(b: Byte) = last.firstOrNull() == b
        override fun drop() {}

        /** `AB CD cmd|0x80 len=1 payload 0 sum`: the radio refuses a command it does not know. */
        private fun pcRefusal(cmd: Byte): ByteArray =
            pcAnswer(cmd.toInt().toChar(), byteArrayOf(0))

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
    }

    @Test fun saveThenOpenLastBackupShowsTheChannels() {
        val base = ByteArray(BackupController.BACKUP_END)
        val area = ByteArray(CHANNEL_LEN)
        area[0] = 'W'.code.toByte(); area[1] = 'X'.code.toByte(); area[2] = 'C'.code.toByte(); area[3] = '1'.code.toByte()
        le16(area, 4, 1); le16(area, 6, 1)
        "Made Up".forEachIndexed { i, c -> area[16 + i] = c.code.toByte() }
        le16(area, 16 + 16, 0); le16(area, 16 + 18, 1)
        le16(area, 0x1000, 0)
        "Made Up A".forEachIndexed { i, c -> area[0x3000 + i] = c.code.toByte() }
        le32(area, 0x3000 + 14, 146_520_000)

        val port = AreaFake(base, area)
        val dir = tmp.newFolder()
        val c = BackupController({ Dm32Session(port) }, { b, ch, _ -> persistBackup(dir, b, ch) })
        assertEquals(
            "This firmware has no street-map area; the flash and channels were backed up.",
            c.backUp(),
        )
        assertTrue("it read the flash", port.writes > 100)

        val saved = loadBackup(dir)!!
        assertNull(saved.map)
        val img = BackupImage.parse(saved.bytes, saved.channels)
        assertTrue("the channel area came back", img.hasChannels)
        assertEquals(listOf("Made Up"), img.zones.map { it.name })
        assertEquals("Made Up A", img.zones[0].channels[0].name)
        assertEquals(146_520_000L, img.zones[0].channels[0].rxHz)
    }

    /** A lost cable while reading the map is not a refusal: nothing is saved from that session. */
    @Test fun aCableLostDuringTheMapReadSavesNothing() {
        val base = ByteArray(BackupController.BACKUP_END)
        val area = ByteArray(CHANNEL_LEN)
        val port = AreaFake(base, area, failMap = true)
        val dir = tmp.newFolder()
        val c = BackupController({ Dm32Session(port) }, { b, ch, _ -> persistBackup(dir, b, ch) })
        val s = c.backUp()
        assertTrue("the status says the map read failed: $s", s.contains("could not be read"))
        assertNull(c.lastRecord)
        assertFalse(java.io.File(dir, BACKUP_FILE_NAME).exists())
    }

    /** The area is read once, with progress, before it goes into the bundle. */
    @Test fun theAreaIsReadOnceBeforeItIsSaved() {
        val base = ByteArray(BackupController.BACKUP_END)
        val area = ByteArray(CHANNEL_LEN)
        val map = ByteArray(MAP_SAVE_MAX) { (it % 197).toByte() }
        val port = AreaFake(base, area, mapArea = map)
        val dir = tmp.newFolder()
        val c = BackupController({ Dm32Session(port) }, { b, ch, m -> persistBackup(dir, b, ch, map = m) })
        assertEquals("Backup saved.", c.backUp())
        assertEquals((MAP_SAVE_MAX / 4096) * 4, port.mapReads)
        assertArrayEquals(map, loadBackup(dir)!!.map)
    }

    private fun le16(b: ByteArray, at: Int, v: Int) {
        b[at] = (v and 0xFF).toByte(); b[at + 1] = ((v ushr 8) and 0xFF).toByte()
    }

    private fun le32(b: ByteArray, at: Int, v: Int) {
        le16(b, at, v); le16(b, at + 2, v ushr 16)
    }
}

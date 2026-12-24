package com.billmongan.galena.companion

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.DataOutputStream
import java.io.File
import java.io.FileOutputStream

class Dm32ProtocolTest {
    @Test fun readFrameCarriesAddressAndLengthLittleEndian() {
        assertArrayEquals(
            byteArrayOf(0x52, 0x00, 0x10, 0x00, 0x00, 0x04),
            Dm32Protocol.buildReadFrame(0x1000, 1024),
        )
    }

    @Test fun parseReadResponseReturnsPayloadAndChecksHeader() {
        val frame = byteArrayOf(0x57, 0x00, 0x10, 0x00, 0x04, 0x00) + byteArrayOf(1, 2, 3, 4)
        assertArrayEquals(byteArrayOf(1, 2, 3, 4), Dm32Protocol.parseReadResponse(frame, 0x1000, 4))
        assertThrows(IllegalArgumentException::class.java) {
            Dm32Protocol.parseReadResponse(frame, 0x2000, 4)
        }
        assertThrows(IllegalArgumentException::class.java) {
            Dm32Protocol.parseReadResponse(frame, 0x1000, 8)
        }
    }
}

class BackupStorageTest {
    @get:Rule val tmp = TemporaryFolder()

    private fun base(): ByteArray = ByteArray(BackupController.BACKUP_END) { (it % 253).toByte() }

    /** The channel area with its WXC1 magic, so the viewer recognizes it as channels. */
    private fun channels(): ByteArray = ByteArray(CHANNEL_LEN) { if (it < 4) "WXC1"[it].code.toByte() else ((it - 4) % 251).toByte() }

    @Test fun persistThenLoadRoundTripsWithTheChannelArea() {
        val dir = tmp.newFolder()
        val record = persistBackup(dir, base(), channels())
        assertEquals(2, record.version)
        val saved = loadBackup(dir)!!
        assertArrayEquals(base(), saved.bytes)
        assertArrayEquals(channels(), saved.channels)
        assertEquals(record, saved.record)
        // and the viewer sees both parts
        assertTrue(BackupImage.parse(saved.bytes, saved.channels).hasChannels)
    }

    @Test fun damagedDataRefusesToLoad() {
        val dir = tmp.newFolder()
        val b = base()
        persistBackup(dir, b, channels())
        val bundle = File(dir, BACKUP_FILE_NAME)
        val raw = bundle.readBytes()
        raw[raw.size - 1] = (raw[raw.size - 1].toInt() xor 0xFF).toByte()
        bundle.writeBytes(raw)
        assertThrows(IllegalStateException::class.java) { loadBackup(dir) }
    }

    /** A version 1 file (the old whole-record layout) still opens, with no channel area. */
    @Test fun anOlderBundleStillOpens() {
        val dir = tmp.newFolder()
        val bytes = base()
        val record = BackupRecord(sha256Hex(bytes), bytes.size.toLong(), System.currentTimeMillis())
        FileOutputStream(File(dir, BACKUP_FILE_NAME)).use { f ->
            val out = DataOutputStream(f)
            out.writeUTF(record.toSidecar())
            out.write(bytes)
        }
        val saved = loadBackup(dir)!!
        assertArrayEquals(bytes, saved.bytes)
        assertNull(saved.channels)
        assertFalse(BackupImage.parse(saved.bytes, saved.channels).hasChannels)
    }

    @Test fun missingBundleLoadsNull() {
        assertNull(loadBackup(tmp.newFolder()))
    }

    @Test fun sidecarRejectsMalformedRecords() {
        assertNull(parseSidecar("sha256=xyz\nsizeBytes=1\nsavedAtMs=2\n"))
        assertNull(parseSidecar("sha256=0000000000000000000000000000000000000000000000000000000000000000\nsizeBytes=1\n"))
        assertNull(parseSidecar("sha256=0000000000000000000000000000000000000000000000000000000000000000\nsizeBytes=0\nsavedAtMs=2\n"))
        assertNull(parseSidecar("sha256=0000000000000000000000000000000000000000000000000000000000000000\nsizeBytes=1\nsavedAtMs=2\nversion=1\n"))
    }

    @Test fun storageCheckRefusesUnknownAndSmall() {
        assertTrue(storageCheck(null, defaultSpaceBudget()) is StorageCheck.Refused)
        assertTrue(storageCheck(-1, defaultSpaceBudget()) is StorageCheck.Refused)
        val small = storageCheck(1L, defaultSpaceBudget())
        assertTrue(small is StorageCheck.Refused)
        val budget = defaultSpaceBudget()
        val ready = storageCheck(budget.totalBytes(), budget)
        assertTrue(ready is StorageCheck.Ready)
    }

    /** A part length that runs past the file, negative or huge, must be refused before allocating. */
    @Test fun aPartLengthPastTheFileIsRefused() {
        val bytes = base()
        val record = BackupRecord(sha256Hex(bytes), bytes.size.toLong(), System.currentTimeMillis(), version = 2)
        for (len in listOf(-1, Int.MAX_VALUE)) {
            val out = java.io.ByteArrayOutputStream()
            java.io.DataOutputStream(out).use { d ->
                d.writeUTF(record.toSidecar())
                d.writeInt(1) // one part
                d.writeInt(0) // the base address
                d.writeInt(len) // the lie
                d.writeUTF(sha256Hex(ByteArray(0)))
            }
            assertNull(parseBundle(out.toByteArray()))
        }
    }

    @Test fun aWrongChannelLengthIsRefused() {
        assertThrows(IllegalArgumentException::class.java) {
            persistBackup(tmp.newFolder(), base(), ByteArray(4))
        }
    }

    private fun assertFalse(value: Boolean) = assertTrue(!value)
}

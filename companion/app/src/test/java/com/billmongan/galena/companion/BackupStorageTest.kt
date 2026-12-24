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
        // Address 0x001000 and length 4, both little endian: 57 00 10 00 04 00.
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

    private fun flash(): ByteArray = ByteArray(BackupController.BACKUP_END) { (it % 253).toByte() }

    @Test fun persistThenLoadRoundTrips() {
        val dir = tmp.newFolder()
        val bytes = flash()
        val record = persistBackup(dir, bytes)
        assertEquals(sha256Hex(bytes), record.sha256)
        val saved = loadBackup(dir)!!
        assertArrayEquals(bytes, saved.bytes)
        assertEquals(record, saved.record)
    }

    @Test fun damagedDataRefusesToLoad() {
        val dir = tmp.newFolder()
        val bytes = flash()
        persistBackup(dir, bytes)
        val bundle = File(dir, BACKUP_FILE_NAME)
        val raw = bundle.readBytes()
        raw[raw.size - 1] = (raw[raw.size - 1].toInt() xor 0xFF).toByte()
        bundle.writeBytes(raw)
        assertThrows(IllegalStateException::class.java) { loadBackup(dir) }
    }

    @Test fun wrongRecordedSizeRefusesToLoad() {
        val dir = tmp.newFolder()
        val bytes = flash()
        val record = BackupRecord(sha256Hex(bytes), bytes.size.toLong() - 1, System.currentTimeMillis())
        FileOutputStream(File(dir, BACKUP_FILE_NAME)).use { f ->
            val out = DataOutputStream(f)
            out.writeUTF(record.toSidecar())
            out.write(bytes)
        }
        assertThrows(IllegalStateException::class.java) { loadBackup(dir) }
    }

    @Test fun missingBundleLoadsNull() {
        assertNull(loadBackup(tmp.newFolder()))
    }

    @Test fun sidecarRejectsMalformedRecords() {
        assertNull(parseSidecar("sha256=xyz\nsizeBytes=1\nsavedAtMs=2\n"))
        assertNull(parseSidecar("sha256=0000000000000000000000000000000000000000000000000000000000000000\nsizeBytes=1\n"))
        assertNull(parseSidecar("sha256=0000000000000000000000000000000000000000000000000000000000000000\nsizeBytes=0\nsavedAtMs=2\n"))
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
}

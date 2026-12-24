package com.billmongan.galena.flasher

import java.io.File
import org.junit.Assert.*
import org.junit.Test

class BackupCommitTest {
    @Test fun aFailedRecordPublishCannotReplaceTheOnlyLegacyCopy() {
        val dir = kotlin.io.path.createTempDirectory().toFile()
        try {
            val legacy = File(dir, "dm32-backup.bin")
            val old = ByteArray(FlasherController.BACKUP_END) { 42 }
            legacy.writeBytes(old)
            // A second rename would fail after replacing the original bytes.
            assertTrue(File(dir, "dm32-backup-record.txt").mkdir())
            runCatching { persistBackup(dir, ByteArray(old.size)) }
            assertArrayEquals(old, legacy.readBytes())
        } finally { dir.deleteRecursively() }
    }

    @Test fun aCorruptBundleNeverFallsBackToAnOlderRadio() {
        val dir = kotlin.io.path.createTempDirectory().toFile()
        try {
            val old = ByteArray(FlasherController.BACKUP_END) { 4 }
            File(dir, "dm32-backup.bin").writeBytes(old)
            assertArrayEquals(old, loadBackup(dir)!!.bytes)
            val next = ByteArray(old.size) { 5 }
            persistBackup(dir, next)
            assertArrayEquals(next, loadBackup(dir)!!.bytes)
            val bundle = File(dir, BACKUP_FILE_NAME)
            val bytes = bundle.readBytes()
            bytes[bytes.lastIndex] = 6
            bundle.writeBytes(bytes)
            assertTrue(runCatching { loadBackup(dir) }.isFailure)
            bundle.writeBytes(bytes.copyOf(12))
            assertTrue(runCatching { loadBackup(dir) }.isFailure)
        } finally { dir.deleteRecursively() }
    }

    @Test fun changedOrTruncatedBytesCannotOpenThePort() {
        var opens = 0
        val controller = FlasherController(FlashWorkflowState(), { opens++; error("no port") }, {})
        val data = ByteArray(FlasherController.BACKUP_END)
        val record = BackupRecord(FirmwareImage.sha256Hex(data), data.size.toLong(), 1L)
        val approved = checkRestore(record, data, true)
        data[0] = 1
        controller.restore(data, approved)
        controller.restore(data.copyOf(4096), RestoreCheck.Ready(null))
        assertEquals(0, opens)
    }
}

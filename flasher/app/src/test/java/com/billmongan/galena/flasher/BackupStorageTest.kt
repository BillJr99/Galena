package com.billmongan.galena.flasher

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Assert.fail
import org.junit.Test

class BackupStorageTest {
    private val budget = SpaceBudget(
        backupBytes = FlasherController.BACKUP_END.toLong(),
        packageBytes = FlasherController.BACKUP_END.toLong() + 65536L,
        restoreWorkingBytes = FlasherController.BACKUP_END.toLong(),
    )

    @Test fun unknownFreeSpaceRefuses() {
        val check = storageCheck(null, budget)
        assertTrue(check is StorageCheck.Refused)
        assertTrue((check as StorageCheck.Refused).reason.contains("unknown", ignoreCase = true))
    }

    @Test fun negativeFreeSpaceIsInvalid() {
        val check = storageCheck(-1L, budget)
        assertTrue(check is StorageCheck.Refused)
    }

    @Test fun insufficientSpaceNamesBothNumbers() {
        val required = budget.totalBytes()
        val check = storageCheck(required - 1, budget)
        assertTrue(check is StorageCheck.Refused)
        val reason = (check as StorageCheck.Refused).reason
        assertTrue("must name free bytes: $reason", reason.contains((required - 1).toString()))
        assertTrue("must name required bytes: $reason", reason.contains(required.toString()))
    }

    @Test fun exactFitIsReady() {
        val required = budget.totalBytes()
        val check = storageCheck(required, budget)
        assertTrue(check is StorageCheck.Ready)
        assertEquals(required, (check as StorageCheck.Ready).requiredBytes)
    }

    @Test fun arithmeticOverflowRefusesInsteadOfWrapping() {
        val huge = SpaceBudget(Long.MAX_VALUE, 1L, 1L)
        val check = storageCheck(Long.MAX_VALUE, huge)
        assertTrue("overflow must refuse, never wrap: $check", check is StorageCheck.Refused)
    }

    @Test fun nonPositiveBudgetIsInvalid() {
        assertTrue(storageCheck(1L shl 40, SpaceBudget(0L, 0L, 0L)) is StorageCheck.Refused)
        assertTrue(storageCheck(1L shl 40, SpaceBudget(-8L, 8L, 8L)) is StorageCheck.Refused)
    }

    @Test fun durableWriteReadsBackWhatWasWritten() {
        val dir = createTempDir("galena-bench")
        try {
            val file = java.io.File(dir, "backup.bin")
            val bytes = ByteArray(257) { (it % 251).toByte() }
            writeDurable(file, bytes)
            assertTrue(file.readBytes().contentEquals(bytes))
        } finally {
            dir.deleteRecursively()
        }
    }

    @Test fun persistBackupWritesBytesAndRecord() {
        val dir = createTempDir("galena-persist")
        try {
            val bytes = ByteArray(FlasherController.BACKUP_END) { (it % 251).toByte() }
            val record = persistBackup(dir, bytes)
            assertEquals(bytes.size.toLong(), record.sizeBytes)
            assertTrue(loadBackup(dir)!!.bytes.contentEquals(bytes))
            assertEquals(record, loadBackup(dir)!!.record)
        } finally {
            dir.deleteRecursively()
        }
    }

    @Test fun persistRecordsTheRadioId() {
        val dir = createTempDir("galena-persist-radio")
        try {
            val bytes = ByteArray(FlasherController.BACKUP_END) { (it % 251).toByte() }
            val record = persistBackup(dir, bytes, deviceId = "radio-a")
            assertEquals("radio-a", record.deviceId)
            assertEquals("radio-a", loadBackup(dir)!!.record!!.deviceId)
        } finally {
            dir.deleteRecursively()
        }
    }

    @Test fun failedPersistBackupLeavesNoPartialFiles() {
        val dir = createTempDir("galena-persist-fail")
        try {
            val bytes = ByteArray(FlasherController.BACKUP_END) { (it % 251).toByte() }
            java.io.File(dir, BACKUP_FILE_NAME).mkdir()
            try {
                persistBackup(dir, bytes)
                fail("must throw when the backup cannot be written")
            } catch (e: RuntimeException) {
                assertTrue("must explain the failed save: ${e.message}", (e.message ?: "").contains("backup", ignoreCase = true))
            }
            assertTrue("no record may survive a failed save", java.io.File(dir, BACKUP_FILE_NAME).isDirectory)
            assertNoTmpFiles(dir)
        } finally {
            dir.deleteRecursively()
        }
    }

    @Test fun failedPersistKeepsThePreviousGoodBackup() {
        val dir = createTempDir("galena-persist-keep")
        try {
            val old = ByteArray(FlasherController.BACKUP_END) { (it % 251).toByte() }
            persistBackup(dir, old)
            val oldRecord = loadBackup(dir)!!.record!!
            val next = ByteArray(FlasherController.BACKUP_END) { (it % 37).toByte() }
            for (point in listOf(PersistFailPoint.AFTER_DATA_TEMP, PersistFailPoint.AFTER_RECORD_TEMP)) {
                try {
                    persistBackup(dir, next, point)
                    fail("must throw at $point")
                } catch (e: RuntimeException) {
                    assertTrue("must name the path: ${e.message}", (e.message ?: "").contains("backup", ignoreCase = true))
                }
            }
            assertTrue("previous backup must survive", loadBackup(dir)!!.bytes.contentEquals(old))
            assertEquals("previous record must survive", oldRecord, loadBackup(dir)!!.record)
            assertNoTmpFiles(dir)
        } finally {
            dir.deleteRecursively()
        }
    }

    @Test fun successfulPersistReplacesThePreviousBackup() {
        val dir = createTempDir("galena-persist-replace")
        try {
            persistBackup(dir, ByteArray(FlasherController.BACKUP_END) { (it % 251).toByte() })
            val next = ByteArray(FlasherController.BACKUP_END) { (it % 37).toByte() }
            val record = persistBackup(dir, next)
            assertTrue(loadBackup(dir)!!.bytes.contentEquals(next))
            assertEquals(record, loadBackup(dir)!!.record)
            assertNoTmpFiles(dir)
        } finally {
            dir.deleteRecursively()
        }
    }

    @Test fun preservedBackupStillVerifiesAfterAFailedPersist() {
        val dir = createTempDir("galena-persist-verify")
        try {
            val old = ByteArray(FlasherController.BACKUP_END) { (it % 251).toByte() }
            persistBackup(dir, old)
            try {
                persistBackup(dir, ByteArray(FlasherController.BACKUP_END) { 0 }, PersistFailPoint.AFTER_DATA_TEMP)
                fail("must throw")
            } catch (e: RuntimeException) {
            }
            val live = loadBackup(dir)!!.bytes
            val record = loadBackup(dir)!!.record
            assertTrue("previous backup still verifies: $live", checkRestore(record, live, consent = true) is RestoreCheck.Ready)
        } finally {
            dir.deleteRecursively()
        }
    }

    private fun assertNoTmpFiles(dir: java.io.File) {
        val left = (dir.listFiles() ?: emptyArray()).filter { it.name.endsWith(".tmp") }
        assertTrue("temp files must never remain: $left", left.isEmpty())
    }
}

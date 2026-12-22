package com.billmongan.galena.flasher

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test

class FlashWorkflowStateTest {
    private fun verifiedSample(): FirmwareImage.Verified {
        val payload = ByteArray(2048) { 0x33 }
        val header = ByteArray(Dm32Protocol.HEADER_SIZE) { 0xFF.toByte() }
        "BFUV32-V2".toByteArray(Charsets.US_ASCII).copyInto(header, 0)
        "END".toByteArray(Charsets.US_ASCII).copyInto(header, 0xFD)
        val full = header + payload
        return FirmwareImage.verifyBaofengImage(full, FirmwareImage.sha256Hex(full))
    }

    @Test fun flashingIsBlockedUntilMandatoryBackupCompletes() {
        val wf = FlashWorkflowState()
        assertFalse(wf.canFlash)
        wf.loadVerifiedImage(verifiedSample())
        assertFalse("image alone must not unlock flashing without backup", wf.canFlash)
        assertThrows(IllegalStateException::class.java) {
            wf.startFlash()
        }
    }

    @Test fun backupThenVerifiedImageUnlocksAndCompletesFlash() {
        val wf = FlashWorkflowState()
        val backupBytes = ByteArray(Dm32Protocol.PAGE_SIZE * 2) { 0x1A }
        wf.beginBackup(backupBytes.size)
        assertEquals(FlashWorkflowState.Phase.BackingUp(0, backupBytes.size), wf.phase)

        wf.recordBackupProgress(Dm32Protocol.PAGE_SIZE, backupBytes.size)
        assertEquals(FlashWorkflowState.Phase.BackingUp(Dm32Protocol.PAGE_SIZE, backupBytes.size), wf.phase)

        val backupDigest = wf.completeBackup(backupBytes)
        assertFalse("backup alone must not unlock flashing without verified image", wf.canFlash)
        assertEquals(FlashWorkflowState.Phase.BackupVerified(backupDigest, backupBytes.size), wf.phase)

        val img = verifiedSample()
        wf.loadVerifiedImage(img)
        assertTrue(wf.canFlash)
        assertEquals(FlashWorkflowState.Phase.ReadyToFlash(backupDigest, img), wf.phase)

        val totalBlocks = wf.startFlash()
        assertEquals(2, totalBlocks)
        assertEquals(FlashWorkflowState.Phase.Flashing(0, 2), wf.phase)

        wf.recordFlashBlock(1)
        assertEquals(FlashWorkflowState.Phase.Flashing(1, 2), wf.phase)

        wf.completeFlash()
        assertEquals(FlashWorkflowState.Phase.Complete(backupDigest, img.sha256Hex), wf.phase)
    }

    @Test fun restoreRejectsCorruptedBackupDigest() {
        val wf = FlashWorkflowState()
        val backup = ByteArray(Dm32Protocol.PAGE_SIZE) { 0x2B }
        assertThrows(IllegalArgumentException::class.java) {
            wf.startRestore(backup, "f".repeat(64))
        }
        val pages = wf.startRestore(backup, FirmwareImage.sha256Hex(backup))
        assertEquals(1, pages)
        assertEquals(FlashWorkflowState.Phase.Restoring(0, 1), wf.phase)
    }
}

package com.billmongan.galena.flasher

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class ControllerGatesTest {
    @Test fun backupRefusedOnInsufficientStorageWithoutTouchingTheRadio() {
        var sessions = 0
        val c = FlasherController(FlashWorkflowState(), { sessions++; error("must not open") }, { })
        val status = c.backUp(StorageCheck.Refused("only 1 byte free, need 3997696"))
        assertTrue("must explain storage: $status", status.contains("1 byte free"))
        assertEquals(0, sessions)
    }

    @Test fun restoreRefusedOnFailedEligibilityWithoutTouchingTheRadio() {
        var sessions = 0
        val c = FlasherController(FlashWorkflowState(), { sessions++; error("must not open") }, { })
        val status = c.restore(ByteArray(8), RestoreCheck.Refused("consent missing"))
        assertTrue("must explain eligibility: $status", status.contains("consent missing"))
        assertEquals(0, sessions)
    }

    @Test fun failedSaveClearsEligibility() {
        val wf = FlashWorkflowState()
        var sessions = 0
        val flash = ByteArray(FlasherController.BACKUP_END) { (it % 13).toByte() }
        val port = programmingFake(flash)
        val c = FlasherController(wf, { sessions++; Dm32Session(port, wf) { } }, { error("disk full") })
        val status = c.backUp()
        assertTrue("must report the failure: $status", status.contains("disk full"))
        assertEquals(1, sessions)
        assertTrue("backup digest must be cleared", wf.backupSha256 == null)
        assertTrue("flashing must stay blocked", !c.canFlash)
    }

    @Test fun restoreUsesTheVerifiedBytesNotASecondLoad() {
        // The signature takes the bytes: there is no loader to consult, so the
        // verified array is what goes to the radio, never a second load hashed
        // against itself.
        val wf = FlashWorkflowState()
        val flash = ByteArray(FlasherController.BACKUP_END) { (it % 13).toByte() }
        val port = programmingFake(flash)
        val data = flash.copyOf()
        val c = FlasherController(wf, { Dm32Session(port, wf) { } }, { })
        val record = BackupRecord(FirmwareImage.sha256Hex(data), data.size.toLong(), 1L)
        val status = c.restore(data, RestoreCheck.Ready(record))
        assertTrue("restore runs on the given bytes: $status", status.startsWith("Restore complete"))
    }
}

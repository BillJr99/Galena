package com.billmongan.galena.flasher

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class FlasherControllerTest {
    private fun imageFile(): ByteArray {
        val header = ByteArray(Dm32Protocol.HEADER_SIZE) { 0xFF.toByte() }
        "BFUV32-V2".toByteArray(Charsets.US_ASCII).copyInto(header, 0)
        "END".toByteArray(Charsets.US_ASCII).copyInto(header, 0xFD)
        return header + ByteArray(2050) { 0x33 }
    }

    @Test fun flashIsRefusedBeforeBackupWithoutTouchingTheRadio() {
        var sessions = 0
        val wf = FlashWorkflowState()
        val c = FlasherController(wf, { sessions++; error("must not open") }, { })
        val img = imageFile()
        c.loadImage(img, FirmwareImage.sha256Hex(img))
        assertFalse(c.canFlash)
        assertTrue(c.flash("g.bin").startsWith("Back up"))
        assertEquals(0, sessions)
    }

    @Test fun badDigestIsReportedAndImageNotLoaded() {
        val c = FlasherController(FlashWorkflowState(), { error("no radio") }, { })
        c.loadImage(imageFile(), "00".repeat(32))
        assertTrue(c.workflow.verifiedImage == null)
    }

    @Test fun backupThenFlashRunsInOrder() {
        val wf = FlashWorkflowState()
        val flash = ByteArray(FlasherController.BACKUP_END) { (it % 13).toByte() }
        var saved: ByteArray? = null
        val port = programmingFake(flash)
        val c = FlasherController(wf, { Dm32Session(port, wf) { } }, { saved = it })
        assertEquals("Backup saved. Now pick a firmware image.", c.backUp())
        assertEquals(FlasherController.BACKUP_SIZE, saved!!.size)
        assertArrayEquals(flash, saved!!.copyOfRange(0, flash.size))
        val img = imageFile()
        c.loadImage(img, FirmwareImage.sha256Hex(img))
        assertTrue(c.canFlash)
        val flashPort = Dm32SessionTest().loader()
        val c2 = FlasherController(wf, { Dm32Session(flashPort, wf) { } }, { })
        assertEquals("Flash complete. The radio restarts.", c2.flash("g.bin"))
    }

    @Test fun restoreReportsRadioFailure() {
        val c = FlasherController(FlashWorkflowState(), { error("no radio") }, { })
        val status = c.restore(ByteArray(FlasherController.BACKUP_END) { it.toByte() }, RestoreCheck.Ready(null))
        assertTrue("must report the failure: $status", status.contains("no radio"))
    }

    @Test fun flashRefusesOnPortStillInProgrammingModeUntilReconnectedInUpdateMode() {
        val wf = FlashWorkflowState()
        val flash = ByteArray(FlasherController.BACKUP_END) { (it % 13).toByte() }
        var saved: ByteArray? = null
        val progPort = programmingFake(flash)
        var currentPort: SerialPort = progPort
        var flashSessions = 0
        val c = FlasherController(wf, {
            if (currentPort !== progPort) flashSessions++
            Dm32Session(currentPort, wf) { }
        }, { saved = it })
        assertEquals("Backup saved. Now pick a firmware image.", c.backUp())
        val img = imageFile()
        c.loadImage(img, FirmwareImage.sha256Hex(img))
        val beforeWrites = progPort.writes.size
        val refused = c.flash("g.bin")
        assertTrue("must instruct update mode (PTT + SK1): $refused", refused.contains("update mode", ignoreCase = true))
        assertEquals("must not send loader hello on programming-mode port", beforeWrites, progPort.writes.size)

        // After reconnecting in update mode, flash proceeds.
        currentPort = Dm32SessionTest().loader()
        c.noteConnected(inUpdateMode = true)
        assertEquals("Flash complete. The radio restarts.", c.flash("g.bin"))
        assertEquals(1, flashSessions)
    }

    @Test fun aNormalConnectKeepsTheProgramModeInterlock() {
        val wf = FlashWorkflowState()
        val flash = ByteArray(FlasherController.BACKUP_END) { (it % 13).toByte() }
        var saved: ByteArray? = null
        val progPort = programmingFake(flash)
        var currentPort: SerialPort = progPort
        var flashSessions = 0
        val c = FlasherController(wf, {
            if (currentPort !== progPort) flashSessions++
            Dm32Session(currentPort, wf) { }
        }, { saved = it })
        assertEquals("Backup saved. Now pick a firmware image.", c.backUp())
        val img = imageFile()
        c.loadImage(img, FirmwareImage.sha256Hex(img))

        // A normal connect is not a radio in update mode, so the interlock a backup raised must survive it.
        c.noteConnected(inUpdateMode = false)
        val refused = c.flash("g.bin")
        assertTrue("a normal connect must keep the interlock: $refused", refused.contains("update mode", ignoreCase = true))
        assertEquals("must not send loader hello after a normal connect", 0, flashSessions)

        // Only a reconnect in update mode clears it.
        currentPort = Dm32SessionTest().loader()
        c.noteConnected(inUpdateMode = true)
        assertEquals("Flash complete. The radio restarts.", c.flash("g.bin"))
        assertEquals(1, flashSessions)
    }
}

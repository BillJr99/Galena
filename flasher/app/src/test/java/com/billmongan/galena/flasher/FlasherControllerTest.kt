package com.billmongan.galena.flasher

import org.json.JSONObject
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File
import java.util.Base64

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

    // ---- the codec slot: the one backup, bound to its radio ----

    /** A made-up module the loader accepts: 136 bytes, a valid header and a tone's worth of entries. */
    private fun codecModule(): ByteArray {
        val b = ByteArray(136)
        fun u32(o: Int, v: Int) { b[o] = (v and 255).toByte(); b[o + 1] = ((v shr 8) and 255).toByte(); b[o + 2] = ((v shr 16) and 255).toByte(); b[o + 3] = ((v shr 24) and 255).toByte() }
        fun u16(o: Int, v: Int) { b[o] = (v and 255).toByte(); b[o + 1] = ((v shr 8) and 255).toByte() }
        u32(0, 0x4D445647); u16(4, 1); u16(6, 1); u32(8, 0x32334D44)
        u32(12, CodecModule.WINDOW_ADDR); u32(16, CodecModule.SLOT_ADDR)
        u32(20, 136); u32(24, CodecModule.HEADER_LEN); u16(28, CodecModule.ENTRIES); u16(30, 0)
        u32(36, 136)
        "made-up test module".forEachIndexed { i, c -> b[72 + i] = c.code.toByte() }
        for (i in 0 until CodecModule.ENTRIES) u32(CodecModule.HEADER_LEN + i * 4, (CodecModule.HEADER_LEN + i * 4) or 1)
        val zeroed = b.copyOf()
        for (i in 32..35) zeroed[i] = 0
        for (i in 40..71) zeroed[i] = 0
        u32(32, CodecModule.crc32(zeroed))
        return b
    }

    /** A fake boot ROM port: a radio with a calibration ID and a slot that writes change. */
    private class FakeCodecPort(
        var radioId: Long,
        initialSlot: ByteArray,
        val writes: MutableList<ByteArray> = mutableListOf(),
        var failWrite: Boolean = false,
    ) : CodecPort {
        var current = initialSlot.copyOf()
        var starts = 0
        override fun start(): Boolean { starts++; return true }
        override fun readSectors(addr: Int, count: Int): ByteArray {
            val at = (addr - 0xE8000).coerceAtLeast(0)
            return current.copyOfRange(at, (at + count * CodecPort.SECTOR).coerceAtMost(current.size))
        }
        override fun writeProgram(data: ByteArray, start: Int): Int {
            if (failWrite) throw IllegalStateException("the cable was pulled")
            val at = (start - 0xE8000).coerceAtLeast(0)
            data.copyInto(current, at)
            writes += data.copyOf()
            return data.size / CodecPort.SECTOR
        }
        override fun radioId(): Long = radioId
    }

    private fun codecController(port: CodecPort): FlasherController =
        FlasherController(FlashWorkflowState(), { error("no programming session") }, { }, { port })

    private fun voiceVectors(): JSONObject {
        var dir = File(System.getProperty("user.dir")).absoluteFile
        while (true) {
            val f = File(dir, "tools/galena/tests/gtv1-vectors.json")
            if (f.isFile) return JSONObject(f.readText())
            dir = dir.parentFile ?: error("gtv1-vectors.json not found")
        }
    }

    private fun voiceValid(): ByteArray = Base64.getDecoder().decode(voiceVectors().getString("valid"))

    @Test fun theFirstSlotBackupSurvivesTheWriteAndTwoRemoves() {
        val original = ByteArray(CodecModule.SLOT_SIZE) { (it % 251).toByte() }
        val port = FakeCodecPort(1L, original)
        val c = codecController(port)
        val module = codecModule()
        c.loadCodecModule(module)
        assertEquals("Codec slot backed up (86,016 bytes).", c.readCodecSlot())
        assertEquals("Codec loaded. The radio restarts.", c.writeCodecModule())
        assertArrayEquals(module, port.current.copyOfRange(0, module.size))
        assertArrayEquals(original.copyOfRange(CodecModule.SLOT_BYTES, CodecModule.SLOT_SIZE),
            port.current.copyOfRange(CodecModule.SLOT_BYTES, CodecModule.SLOT_SIZE))
        assertEquals("Codec removed. The radio restarts.", c.removeCodec())
        assertArrayEquals(original, port.current)
        // A second Remove writes the same original bytes again: it cannot reinstall the module.
        assertEquals("Codec removed. The radio restarts.", c.removeCodec())
        assertArrayEquals(original, port.current)
        assertArrayEquals(original.copyOfRange(0, CodecModule.SLOT_BYTES), port.writes.last())
        assertTrue(c.canRemoveCodec)
    }

    @Test fun theLastThreeSectorsAreNeverWritten() {
        val original = ByteArray(CodecModule.SLOT_SIZE) { (it % 251).toByte() }
        val tail = original.copyOfRange(CodecModule.SLOT_BYTES, CodecModule.SLOT_SIZE)
        val port = FakeCodecPort(1L, original)
        val c = codecController(port)
        c.loadCodecModule(codecModule())
        c.readCodecSlot()
        c.writeCodecModule()
        assertArrayEquals(tail, port.current.copyOfRange(CodecModule.SLOT_BYTES, CodecModule.SLOT_SIZE))
        c.removeCodec()
        assertArrayEquals(tail, port.current.copyOfRange(CodecModule.SLOT_BYTES, CodecModule.SLOT_SIZE))
        assertTrue(port.writes.all { it.size == CodecModule.SLOT_BYTES })
    }

    @Test fun theVoiceContainerInstallsBacksUpAndRemovesWithoutTouchingTheCodecSectors() {
        val original = ByteArray(CodecModule.SLOT_SIZE) { (it * 7 % 249).toByte() }
        val codecRegion = original.copyOfRange(0, CodecModule.SLOT_BYTES)
        val port = FakeCodecPort(1L, original)
        val c = codecController(port)
        assertEquals("That file is not a voice container this radio accepts (short).", c.loadVoiceContainer(byteArrayOf(1, 2, 3)))
        assertFalse(c.canWriteVoice)
        assertEquals("Container verified.", c.loadVoiceContainer(voiceValid()))
        assertFalse(c.canWriteVoice)
        assertEquals("Voice container backed up (12,288 bytes).", c.readVoiceSlot())
        assertTrue(c.canWriteVoice)
        assertEquals("Voice container loaded. The radio restarts.", c.writeVoiceContainer())
        assertArrayEquals("the 21 codec sectors keep every byte", codecRegion, port.current.copyOfRange(0, CodecModule.SLOT_BYTES))
        val image = Gtv1.image(voiceValid())
        assertArrayEquals(image, port.current.copyOfRange(CodecModule.SLOT_BYTES, CodecModule.SLOT_SIZE))
        assertEquals("Container restored. The radio restarts.", c.removeVoiceContainer())
        assertArrayEquals(original, port.current)
    }

    @Test fun aReloadedSessionErasesAnInstalledContainer() {
        val installed = ByteArray(CodecModule.SLOT_SIZE) { (it * 5 % 251).toByte() }
        Gtv1.image(voiceValid()).copyInto(installed, CodecModule.SLOT_BYTES)
        val codecRegion = installed.copyOfRange(0, CodecModule.SLOT_BYTES)
        val port = FakeCodecPort(1L, installed)
        val c = codecController(port)
        c.loadVoiceContainer(voiceValid())
        assertEquals("Voice container backed up (12,288 bytes).", c.readVoiceSlot())
        assertEquals("Voice tables erased. The radio restarts.", c.removeVoiceContainer())
        val erased = ByteArray(Gtv1.IMAGE).also { it.fill(0xFF.toByte()) }
        assertArrayEquals(erased, port.current.copyOfRange(CodecModule.SLOT_BYTES, CodecModule.SLOT_SIZE))
        assertArrayEquals(codecRegion, port.current.copyOfRange(0, CodecModule.SLOT_BYTES))
    }

    @Test fun aDifferentRadioIsRefusedForTheVoiceContainer() {
        val original = ByteArray(CodecModule.SLOT_SIZE)
        val port = FakeCodecPort(1L, original)
        val c = codecController(port)
        c.loadVoiceContainer(voiceValid())
        c.readVoiceSlot()
        port.radioId = 2L
        assertEquals("this slot backup is from a different radio", c.writeVoiceContainer())
        assertEquals("this slot backup is from a different radio", c.removeVoiceContainer())
        assertTrue(port.writes.isEmpty())
    }

    @Test fun readingTheSlotAgainKeepsTheFirstBackup() {
        val original = ByteArray(CodecModule.SLOT_SIZE) { (it % 251).toByte() }
        val port = FakeCodecPort(1L, original)
        val c = codecController(port)
        c.loadCodecModule(codecModule())
        c.readCodecSlot()
        c.writeCodecModule()
        assertEquals("Codec slot backup already saved.", c.readCodecSlot())
        c.removeCodec()
        assertArrayEquals(original.copyOfRange(0, CodecModule.SLOT_BYTES), port.writes.last())
    }

    @Test fun aFailedWriteKeepsTheOriginalBackup() {
        val original = ByteArray(CodecModule.SLOT_SIZE) { (it % 251).toByte() }
        val port = FakeCodecPort(1L, original, failWrite = true)
        val c = codecController(port)
        c.loadCodecModule(codecModule())
        c.readCodecSlot()
        assertEquals("the cable was pulled", c.writeCodecModule())
        assertTrue(port.writes.isEmpty())
        port.failWrite = false
        c.removeCodec()
        assertArrayEquals(original.copyOfRange(0, CodecModule.SLOT_BYTES), port.writes.last())
    }

    @Test fun aDifferentRadioIsRefused() {
        val original = ByteArray(CodecModule.SLOT_SIZE) { (it % 251).toByte() }
        val port = FakeCodecPort(1L, original)
        val c = codecController(port)
        c.loadCodecModule(codecModule())
        c.readCodecSlot()
        port.radioId = 2L
        assertEquals("this slot backup is from a different radio", c.writeCodecModule())
        assertEquals("this slot backup is from a different radio", c.removeCodec())
        assertTrue(port.writes.isEmpty())
    }

    @Test fun aRadioWithNoCalibrationIdIsRefused() {
        val port = FakeCodecPort(0L, ByteArray(CodecModule.SLOT_SIZE))
        val c = codecController(port)
        assertEquals("couldn't read this radio's calibration ID", c.readCodecSlot())
        assertFalse(c.canRemoveCodec)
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

package com.billmongan.galena.flasher

/**
 * UI-facing flow: backup first, then verify an image, then flash. Every action returns a status line
 * and never throws, so the screen only has to show [status].
 */
class FlasherController(
    val workflow: FlashWorkflowState,
    private val newSession: () -> Dm32Session,
    private val saveBackup: (ByteArray) -> Unit,
    private val newBootRom: () -> CodecPort = { throw IllegalStateException("no boot ROM port") },
) {
    var status: String = "Preview: connect the radio, then back up its flash first."
        private set

    private var inProgramMode: Boolean = false

    val canFlash: Boolean get() = workflow.canFlash

    /** Called after a USB connect; only a radio powered on in update mode (PTT + SK1) clears the program-mode interlock. */
    fun noteConnected(inUpdateMode: Boolean) {
        if (inUpdateMode) inProgramMode = false
    }

    private fun run(done: String, block: () -> Unit): String {
        status = try { block(); done } catch (e: RuntimeException) { e.message ?: "failed" }
        return status
    }

    fun backUp(storage: StorageCheck? = null): String {
        (storage as? StorageCheck.Refused)?.let { status = "Backup refused: ${it.reason}"; return status }
        return run("Backup saved. Now pick a firmware image.") {
            val s = newSession()
            s.enterProgram()
            inProgramMode = true
            val bytes = s.backup(BACKUP_END, includeContacts = true)
            try {
                saveBackup(bytes)
            } catch (e: RuntimeException) {
                workflow.reset()
                throw e
            }
        }
    }

    fun loadImage(fileBytes: ByteArray, expectedSha256: String): String = run("Image verified.") {
        workflow.loadVerifiedImage(FirmwareImage.verifyBaofengImage(fileBytes, expectedSha256))
    }

    // ---- the codec slot: a module file, the slot's one backup, and the write ----
    var codecInfo: CodecModule.Info? = null
        private set
    private var codecRaw: ByteArray? = null
    // The slot's original bytes, taken once and kept for good: a later write or Remove never replaces
    // it, a failed write keeps it, and it is bound to the radio it came from (its calibration ID).
    private var codecBackup: ByteArray? = null
    private var codecBackupRadio: Long = 0L
    val canWriteCodec: Boolean get() = codecInfo != null && codecBackup != null
    val canRemoveCodec: Boolean get() = codecBackup != null

    // ---- the optional voice container in the last three sectors, beside the codec region ----
    private var voiceRaw: ByteArray? = null
    private var voiceBackup: ByteArray? = null
    private var voiceBackupRadio: Long = 0L
    val canWriteVoice: Boolean get() = voiceRaw != null && voiceBackup != null
    val canRemoveVoice: Boolean get() = voiceBackup != null

    fun loadCodecModule(bytes: ByteArray): String = run("Module verified: ${CodecModule.validate(bytes).name}.") {
        val info = CodecModule.validate(bytes)
        codecInfo = info; codecRaw = bytes
    }

    /** Reads the codec region (21 sectors); the first read is the backup, and it stays the backup. */
    fun readCodecSlot(): String = run(if (codecBackup == null) "Codec slot backed up (86,016 bytes)." else "Codec slot backup already saved.") {
        val b = newBootRom()
        if (!b.start()) throw IllegalStateException("this radio's bootloader doesn't name it a DM-32")
        val id = b.radioId()
        if (id == 0L) throw IllegalStateException("couldn't read this radio's calibration ID")
        val slot = b.readSectors(0xE8000, CodecModule.SLOT_BYTES / CodecPort.SECTOR)
        val backup = codecBackup
        when {
            backup == null -> { codecBackup = slot; codecBackupRadio = id }
            id != codecBackupRadio -> throw IllegalStateException("this slot backup is from a different radio")
        }
    }

    fun writeCodecModule(): String {
        val info = codecInfo ?: run { status = "Pick a codec module first."; return status }
        val backup = codecBackup ?: run { status = "Read the slot and back it up first."; return status }
        return run("Codec loaded. The radio restarts.") {
            val b = newBootRom()
            if (!b.start()) throw IllegalStateException("this radio's bootloader doesn't name it a DM-32")
            val id = b.radioId()
            if (id == 0L) throw IllegalStateException("couldn't read this radio's calibration ID")
            if (id != codecBackupRadio) throw IllegalStateException("this slot backup is from a different radio")
            val slot = CodecModule.slotBytes(codecRaw!!, info.length)
            b.writeProgram(slot, 0xE8000)
            val back = b.readSectors(0xE8000, CodecModule.SLOT_BYTES / CodecPort.SECTOR)
            if (!back.contentEquals(slot)) throw IllegalStateException("the codec slot read back differently")
            // codecBackup is untouched: it stays the slot's original bytes.
        }
    }

    fun removeCodec(): String {
        val backup = codecBackup ?: run { status = "No slot backup to restore."; return status }
        return run("Codec removed. The radio restarts.") {
            val b = newBootRom()
            if (!b.start()) throw IllegalStateException("this radio's bootloader doesn't name it a DM-32")
            val id = b.radioId()
            if (id == 0L) throw IllegalStateException("couldn't read this radio's calibration ID")
            if (id != codecBackupRadio) throw IllegalStateException("this slot backup is from a different radio")
            b.writeProgram(backup, 0xE8000)
            val back = b.readSectors(0xE8000, CodecModule.SLOT_BYTES / CodecPort.SECTOR)
            if (!back.contentEquals(backup)) throw IllegalStateException("the codec slot read back differently")
            // codecBackup stays the original, so a second Remove writes the same bytes again.
        }
    }

    /** Validate a candidate voice container; it is checked before anything is written. */
    fun loadVoiceContainer(bytes: ByteArray): String {
        val reason = Gtv1.validate(bytes)
        return if (reason == null) {
            voiceRaw = bytes
            "Container verified."
        } else {
            voiceRaw = null
            "That file is not a voice container this radio accepts ($reason)."
        }
    }

    /** Reads the three-sector voice container; the first read is the backup and it stays it. */
    fun readVoiceSlot(): String = run(if (voiceBackup == null) "Voice container backed up (12,288 bytes)." else "Voice container backup already saved.") {
        val b = newBootRom()
        if (!b.start()) throw IllegalStateException("this radio's bootloader doesn't name it a DM-32")
        val id = b.radioId()
        if (id == 0L) throw IllegalStateException("couldn't read this radio's calibration ID")
        val slot = b.readSectors(0xFD000, Gtv1.SECTORS)
        val backup = voiceBackup
        when {
            backup == null -> { voiceBackup = slot; voiceBackupRadio = id }
            id != voiceBackupRadio -> throw IllegalStateException("this slot backup is from a different radio")
        }
    }

    fun writeVoiceContainer(): String {
        val raw = voiceRaw ?: run { status = "Pick a voice container first."; return status }
        if (voiceBackup == null) { status = "Read the container and back it up first."; return status }
        return run("Voice container loaded. The radio restarts.") {
            val b = newBootRom()
            if (!b.start()) throw IllegalStateException("this radio's bootloader doesn't name it a DM-32")
            val id = b.radioId()
            if (id == 0L) throw IllegalStateException("couldn't read this radio's calibration ID")
            if (id != voiceBackupRadio) throw IllegalStateException("this slot backup is from a different radio")
            val image = Gtv1.image(raw)
            b.writeProgram(image, 0xFD000)
            val back = b.readSectors(0xFD000, Gtv1.SECTORS)
            if (!back.contentEquals(image)) throw IllegalStateException("the voice container read back differently")
            // The 21 codec sectors at 0xE8000 are never read or written here.
        }
    }

    fun removeVoiceContainer(): String {
        val backup = voiceBackup ?: run { status = "No container backup to restore."; return status }
        // A backup that is itself a container came from an installed container: Remove erases the
        // three sectors instead of writing it back. Any other backup (empty or stock) is restored.
        val erase = backup.size >= Gtv1.SIZE && Gtv1.validate(backup.copyOf(Gtv1.SIZE)) == null
        val out = if (erase) ByteArray(Gtv1.IMAGE).also { it.fill(0xFF.toByte()) } else backup
        return run(if (erase) "Voice tables erased. The radio restarts." else "Container restored. The radio restarts.") {
            val b = newBootRom()
            if (!b.start()) throw IllegalStateException("this radio's bootloader doesn't name it a DM-32")
            val id = b.radioId()
            if (id == 0L) throw IllegalStateException("couldn't read this radio's calibration ID")
            if (id != voiceBackupRadio) throw IllegalStateException("this slot backup is from a different radio")
            b.writeProgram(out, 0xFD000)
            val back = b.readSectors(0xFD000, Gtv1.SECTORS)
            if (!back.contentEquals(out)) throw IllegalStateException("the voice container read back differently")
        }
    }

    fun flash(name: String): String {
        if (!canFlash) { status = "Back up the radio and verify an image before flashing."; return status }
        if (inProgramMode) {
            status = "Power the radio into update mode (hold PTT + SK1 while turning on) and tap Connect again before flashing."
            return status
        }
        return run("Flash complete. The radio restarts.") { newSession().flash(name) }
    }

    /**
     * Restores exactly [data]: the caller loads the backup once, verifies it, and hands those
     * same bytes here, never a second load hashed against itself.
     */
    fun restore(
        data: ByteArray,
        eligibility: RestoreCheck,
        onRestored: () -> Unit = {},
    ): String {
        (eligibility as? RestoreCheck.Refused)?.let { status = it.reason; return status }
        val record = (eligibility as RestoreCheck.Ready).record
        if ((data.size != BACKUP_SIZE && data.size != BACKUP_END) ||
            (record != null && checkRestore(record, data, true) !is RestoreCheck.Ready)) {
            status = "Incomplete or changed backup. Restore refused."
            return status
        }
        val contacts = data.size == BACKUP_SIZE
        return run("Restore complete. Turn the radio off and on.") {
            val s = newSession()
            s.enterProgram()
            inProgramMode = true
            s.restore(data, record?.sha256 ?: FirmwareImage.sha256Hex(data), contacts = contacts)
            onRestored()
        }
    }

    companion object {
        const val BACKUP_END = 0x140000
        /** The codeplug image plus the two Galena contact sectors; a backup before this change is [BACKUP_END]. */
        const val BACKUP_SIZE = BACKUP_END + Dm32Protocol.CONTACTS_SIZE
    }
}

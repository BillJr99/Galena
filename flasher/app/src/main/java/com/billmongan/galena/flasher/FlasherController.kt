package com.billmongan.galena.flasher

/**
 * UI-facing flow: backup first, then verify an image, then flash. Every action returns a status line
 * and never throws, so the screen only has to show [status].
 */
class FlasherController(
    val workflow: FlashWorkflowState,
    private val newSession: () -> Dm32Session,
    private val saveBackup: (ByteArray) -> Unit,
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

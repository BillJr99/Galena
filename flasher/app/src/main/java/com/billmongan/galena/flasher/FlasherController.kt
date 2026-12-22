package com.billmongan.galena.flasher

/**
 * UI-facing flow: backup first, then verify an image, then flash. Every action returns a status line
 * and never throws, so the screen only has to show [status].
 */
class FlasherController(
    val workflow: FlashWorkflowState,
    private val newSession: () -> Dm32Session,
    private val saveBackup: (ByteArray) -> Unit,
    private val loadBackup: () -> ByteArray?,
) {
    var status: String = "Preview: connect the radio, then back up its flash first."
        private set

    private var inProgramMode: Boolean = false

    val canFlash: Boolean get() = workflow.canFlash

    /** Called after reconnecting USB with the radio powered on in update mode (PTT + SK1). */
    fun noteReconnectedInUpdateMode() {
        inProgramMode = false
    }

    private fun run(done: String, block: () -> Unit): String {
        status = try { block(); done } catch (e: RuntimeException) { e.message ?: "failed" }
        return status
    }

    fun backUp(): String = run("Backup saved. Now pick a firmware image.") {
        val s = newSession()
        s.enterProgram()
        inProgramMode = true
        saveBackup(s.backup(BACKUP_END))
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

    fun restore(): String = run("Restore complete. Turn the radio off and on.") {
        val data = loadBackup() ?: error("No saved backup to restore.")
        val s = newSession()
        s.enterProgram()
        inProgramMode = true
        s.restore(data, FirmwareImage.sha256Hex(data))
    }

    companion object { const val BACKUP_END = 0x140000 }
}

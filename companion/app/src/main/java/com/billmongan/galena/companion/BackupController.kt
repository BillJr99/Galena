package com.billmongan.galena.companion

/**
 * UI-facing backup flow. Every action returns a status line and never throws, so the screen only
 * has to show [status]. There is no write path here: the companion only reads the radio.
 */
class BackupController(
    private val newSession: () -> Dm32Session,
    private val saveBackup: (ByteArray) -> BackupRecord,
) {
    var status: String = "Connect the radio, then back up its flash."
        private set

    /** The record of the most recent saved backup, or null before the first save. */
    var lastRecord: BackupRecord? = null
        private set

    fun backUp(storage: StorageCheck? = null): String {
        (storage as? StorageCheck.Refused)?.let { status = "Backup refused: ${it.reason}"; return status }
        status = try {
            val s = newSession()
            s.enterProgram()
            val bytes = s.backup(BACKUP_END) { done, total -> status = "Reading flash: $done / $total bytes" }
            lastRecord = saveBackup(bytes)
            "Backup saved."
        } catch (e: RuntimeException) {
            e.message ?: "failed"
        }
        return status
    }

    companion object {
        /** End of the DM-32 flash the companion backs up: 0x140000 bytes. */
        const val BACKUP_END = 0x140000

        /** Status shown when a flash read stops answering: the port is closed by the screen. */
        const val CABLE_UNPLUGGED = "Cable unplugged"
    }
}

/** App-private budget for one backup plus its package slack. */
fun defaultSpaceBudget(): SpaceBudget = SpaceBudget(
    backupBytes = BackupController.BACKUP_END.toLong(),
    packageBytes = BackupController.BACKUP_END.toLong() + PACKAGE_SLACK_BYTES,
)

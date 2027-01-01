package com.billmongan.galena.companion

/**
 * UI-facing backup flow. Every action returns a status line and never throws, so the screen only
 * has to show [status]. There is no write path here: the companion only reads the radio.
 */
class BackupController(
    private val newSession: () -> Dm32Session,
    private val saveBackup: (ByteArray, ByteArray, ByteArray?) -> BackupRecord,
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
            val channels = s.backupFrom(BackupController.CHANNEL_BASE, BackupController.CHANNEL_LEN) { done, total -> status = "Reading channels: $done / $total bytes" }
            // N6: the street-map area is saved with the backup when this firmware answers for it. An older
            // firmware refuses area 4, and the backup is still complete without a map; it never blocks the save.
            val map = try {
                s.mapArea().also { status = "Reading the street-map area: $it.size bytes" }
            } catch (e: RuntimeException) {
                status = "This firmware has no street-map area; the backup holds none."
                null
            }
            lastRecord = saveBackup(bytes, channels, map)
            "Backup saved."
        } catch (e: RuntimeException) {
            e.message ?: "failed"
        }
        return status
    }

    companion object {
        /** End of the DM-32 flash the companion backs up first: 0x140000 bytes. */
        const val BACKUP_END = 0x140000

        /** The Galena channel area (src/flash.h FLASH_CH): its address and length. */
        const val CHANNEL_BASE = 0xF80000
        const val CHANNEL_LEN = 0x30000

        /** Status shown when a flash read stops answering: the port is closed by the screen. */
        const val CABLE_UNPLUGGED = "Cable unplugged"

        /** Status shown when a flash read's answer is not the response. */
        const val UNEXPECTED_ANSWER = "The radio sent an unexpected answer"
    }
}

/** App-private budget for one backup plus its package slack. */
fun defaultSpaceBudget(): SpaceBudget = SpaceBudget(
    backupBytes = BackupController.BACKUP_END.toLong() + BackupController.CHANNEL_LEN.toLong() + MAP_LEN + 512L,
    packageBytes = BackupController.BACKUP_END.toLong() + BackupController.CHANNEL_LEN.toLong() + MAP_LEN + PACKAGE_SLACK_BYTES,
)

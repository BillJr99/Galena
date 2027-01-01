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

    /** The result of trying to read the street-map area twice. */
    private data class MapRead(val bytes: ByteArray?, val savedWithout: Boolean, val message: String)

    fun backUp(storage: StorageCheck? = null): String {
        (storage as? StorageCheck.Refused)?.let { status = "Backup refused: ${it.reason}"; return status }
        status = try {
            val s = newSession()
            s.enterProgram()
            val bytes = s.backup(BACKUP_END) { done, total -> status = "Reading flash: $done / $total bytes" }
            val channels = s.backupFrom(BackupController.CHANNEL_BASE, BackupController.CHANNEL_LEN) { done, total -> status = "Reading channels: $done / $total bytes" }
            // N6: the street-map area rides along when this firmware answers for it. An older firmware
            // refuses area 4 and the backup still saves the two parts; a lost cable or a short read is
            // not a refusal, so nothing is saved from a session that may be unsound.
            val map = readStreetMap(s)
            if (map.savedWithout) {
                map.message
            } else {
                lastRecord = saveBackup(bytes, channels, map.bytes)
                "Backup saved."
            }
        } catch (e: RuntimeException) {
            e.message ?: "failed"
        }
        return status
    }

    /** Reads the whole area twice. A clean refusal means no map on this firmware; anything else aborts. */
    private fun readStreetMap(s: Dm32Session): MapRead {
        val first = try {
            s.mapArea().also { status = "Reading the street-map area: ${it.size} bytes" }
        } catch (e: RuntimeException) {
            val refused = e is RadioReadException && e.message?.contains("refused") == true
            return if (refused) {
                MapRead(null, false, "This firmware has no street-map area; the flash and channels were backed up.")
            } else {
                MapRead(null, true, "The street-map area could not be read (${e.message}); nothing was saved.")
            }
        }
        val again = try {
            s.mapArea()
        } catch (e: RuntimeException) {
            return MapRead(null, true, "The street-map area could not be read the second time (${e.message}); nothing was saved.")
        }
        if (!first.contentEquals(again)) {
            return MapRead(null, true, "The street-map area changed while it was read; nothing was saved.")
        }
        return MapRead(first, false, "Backup saved.")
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

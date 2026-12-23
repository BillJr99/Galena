package com.billmongan.galena.flasher

/** Record of a saved backup, persisted beside the backup file. */
data class BackupRecord(
    val sha256: String,
    val sizeBytes: Long,
    val savedAtMs: Long,
    val deviceId: String = "",
)

/** Restore eligibility. A missing backup, a changed reread or missing consent must refuse. */
sealed interface RestoreCheck {
    data class Ready(val record: BackupRecord?) : RestoreCheck
    data class Refused(val reason: String) : RestoreCheck
}

/**
 * Decides whether a backup may be restored. [reread] must be the same bytes that will go to the
 * radio, never a second load hashed against itself: a record mismatch means the file changed
 * since it was recorded. A backup saved before records existed has no record and still restores
 * on consent; the session calibration safeguards compare the connected radio before writing.
 */
fun checkRestore(record: BackupRecord?, reread: ByteArray?, consent: Boolean, deviceId: String? = null): RestoreCheck {
    if (reread == null || reread.isEmpty()) return RestoreCheck.Refused("No saved backup to restore.")
    if (record != null) {
        if (record.sha256.isBlank() || record.sizeBytes <= 0 || record.savedAtMs <= 0) {
            return RestoreCheck.Refused("Backup record is invalid: refusing to restore.")
        }
        if (reread.size.toLong() != record.sizeBytes) {
            return RestoreCheck.Refused("Saved backup changed size since it was recorded: refusing to restore.")
        }
        if (FirmwareImage.sha256Hex(reread) != record.sha256) {
            return RestoreCheck.Refused("Saved backup changed since it was recorded: refusing to restore.")
        }
        // A backup belongs to the radio it was read from: never write radio A's data to radio B.
        if (deviceId != null && deviceId.isNotBlank() && record.deviceId.isNotBlank() && deviceId != record.deviceId) {
            return RestoreCheck.Refused("Saved backup is from another radio: refusing to restore.")
        }
    }
    if (!consent) return RestoreCheck.Refused("Restore consent is missing: refusing to restore.")
    return RestoreCheck.Ready(record)
}

private const val SIDE_CAR_SHA = "sha256"
private const val SIDE_CAR_SIZE = "sizeBytes"
private const val SIDE_CAR_SAVED_AT = "savedAtMs"
private const val SIDE_CAR_DEVICE = "deviceId"

/** Serializes the record as `key=value` lines. */
fun BackupRecord.toSidecar(): String {
    val base = "$SIDE_CAR_SHA=$sha256\n$SIDE_CAR_SIZE=$sizeBytes\n$SIDE_CAR_SAVED_AT=$savedAtMs\n"
    return if (deviceId.isBlank()) base else base + "$SIDE_CAR_DEVICE=$deviceId\n"
}

/** Parses a sidecar back, or null when anything is missing, malformed or unexpected. */
fun parseSidecar(text: String): BackupRecord? {
    val lines = text.split("\n").filter { it.isNotEmpty() }
    if (lines.size != 3 && lines.size != 4) return null
    fun value(key: String, line: String): String? {
        val parts = line.split("=", limit = 2)
        if (parts.size != 2 || parts[0] != key || parts[1].isEmpty()) return null
        return parts[1]
    }
    val sha = value(SIDE_CAR_SHA, lines[0]) ?: return null
    val size = value(SIDE_CAR_SIZE, lines[1])?.toLongOrNull() ?: return null
    val savedAt = value(SIDE_CAR_SAVED_AT, lines[2])?.toLongOrNull() ?: return null
    val device = if (lines.size == 4) value(SIDE_CAR_DEVICE, lines[3]) ?: return null else ""
    if (sha.length != 64 || sha.any { it !in '0'..'9' && it !in 'a'..'f' }) return null
    if (size <= 0 || savedAt <= 0) return null
    return BackupRecord(sha, size, savedAt, device)
}

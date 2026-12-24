package com.billmongan.galena.companion

import java.io.File
import java.io.FileOutputStream
import java.security.MessageDigest

/** SHA-256 of [bytes] as lowercase hex. */
fun sha256Hex(bytes: ByteArray): String =
    MessageDigest.getInstance("SHA-256").digest(bytes).joinToString("") { "%02x".format(it) }

/** App-private backup space budget, all in bytes. */
data class SpaceBudget(
    val backupBytes: Long,
    val packageBytes: Long,
) {
    /** Backup plus the package slack. Throws on overflow. */
    fun totalBytes(): Long = Math.addExact(backupBytes, packageBytes)
}

const val PACKAGE_SLACK_BYTES: Long = 65536L

/** Storage eligibility for a backup run. Unknown, insufficient or invalid space must refuse. */
sealed interface StorageCheck {
    data class Ready(val freeBytes: Long, val requiredBytes: Long) : StorageCheck
    data class Refused(val reason: String) : StorageCheck
}

/** Checks a free-bytes reading against the budget. A null reading means unknown and refuses. */
fun storageCheck(freeBytes: Long?, budget: SpaceBudget): StorageCheck {
    if (freeBytes == null) return StorageCheck.Refused("Free space is unknown: could not read the app storage. Free up space and try again.")
    if (freeBytes < 0) return StorageCheck.Refused("Free space reading is invalid.")
    if (budget.backupBytes <= 0 || budget.packageBytes <= 0) {
        return StorageCheck.Refused("Backup budget is invalid.")
    }
    val required = try {
        budget.totalBytes()
    } catch (e: ArithmeticException) {
        return StorageCheck.Refused("Backup budget overflows: refusing rather than wrapping.")
    }
    if (freeBytes < required) {
        return StorageCheck.Refused("Not enough free space: $freeBytes bytes free, need $required bytes for a backup and its package.")
    }
    return StorageCheck.Ready(freeBytes, required)
}

/** Reads the app-private filesystem free bytes on demand. Null when it cannot be read. */
fun freeBytesOf(dir: File): Long? = runCatching { dir.usableSpace }.getOrNull()?.takeIf { it >= 0 }

/** Writes bytes and forces them to durable storage before returning. Throws on failure. */
fun writeDurable(file: File, bytes: ByteArray) {
    FileOutputStream(file).use { out ->
        out.write(bytes)
        out.fd.sync()
    }
}

const val BACKUP_FILE_NAME = "dm32-backup.v1"

/** Record of a saved backup, persisted beside the backup file. */
data class BackupRecord(
    val sha256: String,
    val sizeBytes: Long,
    val savedAtMs: Long,
)

private const val SIDE_CAR_SHA = "sha256"
private const val SIDE_CAR_SIZE = "sizeBytes"
private const val SIDE_CAR_SAVED_AT = "savedAtMs"

/** Serializes the record as `key=value` lines. */
fun BackupRecord.toSidecar(): String =
    "$SIDE_CAR_SHA=$sha256\n$SIDE_CAR_SIZE=$sizeBytes\n$SIDE_CAR_SAVED_AT=$savedAtMs\n"

/** Parses a sidecar back, or null when anything is missing, malformed or unexpected. */
fun parseSidecar(text: String): BackupRecord? {
    val lines = text.split("\n").filter { it.isNotEmpty() }
    if (lines.size != 3) return null
    fun value(key: String, line: String): String? {
        val parts = line.split("=", limit = 2)
        if (parts.size != 2 || parts[0] != key || parts[1].isEmpty()) return null
        return parts[1]
    }
    val sha = value(SIDE_CAR_SHA, lines[0]) ?: return null
    val size = value(SIDE_CAR_SIZE, lines[1])?.toLongOrNull() ?: return null
    val savedAt = value(SIDE_CAR_SAVED_AT, lines[2])?.toLongOrNull() ?: return null
    if (sha.length != 64 || sha.any { it !in '0'..'9' && it !in 'a'..'f' }) return null
    if (size <= 0 || savedAt <= 0) return null
    return BackupRecord(sha, size, savedAt)
}

data class SavedBackup(val bytes: ByteArray, val record: BackupRecord?)

private fun readBundle(file: File): SavedBackup = file.inputStream().buffered().use { stream ->
    val input = java.io.DataInputStream(stream)
    val record = checkNotNull(parseSidecar(input.readUTF())) { "Invalid backup record" }
    check(record.sizeBytes == BackupController.BACKUP_END.toLong()) { "Incomplete backup" }
    val bytes = ByteArray(BackupController.BACKUP_END)
    input.readFully(bytes)
    check(input.read() == -1 && sha256Hex(bytes) == record.sha256) { "Damaged backup" }
    SavedBackup(bytes, record)
}

/** Loads the saved backup bundle, or null when none was ever saved. */
fun loadBackup(dir: File): SavedBackup? {
    val bundle = File(dir, BACKUP_FILE_NAME)
    if (!bundle.exists()) return null
    return readBundle(bundle)
}

enum class PersistFailPoint { NONE, AFTER_RECORD_TEMP, AFTER_DATA_TEMP }

/** Publish the bundle with one rename in the app's private directory. */
fun persistBackup(
    dir: File,
    bytes: ByteArray,
    failAfter: PersistFailPoint = PersistFailPoint.NONE,
): BackupRecord {
    require(bytes.size == BackupController.BACKUP_END) { "Incomplete radio backup" }
    val record = BackupRecord(sha256Hex(bytes), bytes.size.toLong(), System.currentTimeMillis())
    val tmp = File(dir, "$BACKUP_FILE_NAME.tmp")
    try {
        FileOutputStream(tmp).use { file ->
            val out = java.io.DataOutputStream(file)
            out.writeUTF(record.toSidecar())
            check(failAfter != PersistFailPoint.AFTER_RECORD_TEMP)
            out.write(bytes)
            file.fd.sync()
            check(failAfter != PersistFailPoint.AFTER_DATA_TEMP)
        }
        val saved = readBundle(tmp)
        check(saved.record == record && saved.bytes.contentEquals(bytes))
        check(tmp.renameTo(File(dir, BACKUP_FILE_NAME)))
        return record
    } catch (e: Exception) {
        tmp.delete()
        throw IllegalStateException("Could not save backup", e)
    }
}

package com.billmongan.galena.flasher

import java.io.File
import java.io.FileOutputStream

/** App-private backup space budget, all in bytes. */
data class SpaceBudget(
    val backupBytes: Long,
    val packageBytes: Long,
    val restoreWorkingBytes: Long,
) {
    /** Full same-radio budget: the backup, its package and the restore working copy. Throws on overflow. */
    fun totalBytes(): Long = Math.addExact(Math.addExact(backupBytes, packageBytes), restoreWorkingBytes)
}

/** A full same-radio backup, its package slack and the restore working copy. */
fun defaultSpaceBudget(): SpaceBudget = SpaceBudget(
    backupBytes = FlasherController.BACKUP_SIZE.toLong(),
    packageBytes = FlasherController.BACKUP_SIZE.toLong() + PACKAGE_SLACK_BYTES,
    restoreWorkingBytes = FlasherController.BACKUP_SIZE.toLong(),
)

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
    if (budget.backupBytes <= 0 || budget.packageBytes <= 0 || budget.restoreWorkingBytes <= 0) {
        return StorageCheck.Refused("Backup budget is invalid.")
    }
    val required = try {
        budget.totalBytes()
    } catch (e: ArithmeticException) {
        return StorageCheck.Refused("Backup budget overflows: refusing rather than wrapping.")
    }
    if (freeBytes < required) {
        return StorageCheck.Refused("Not enough free space: $freeBytes bytes free, need $required bytes for a full backup, its package and restore working space.")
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
private const val LEGACY_NAME = "dm32-backup.bin"

data class SavedBackup(val bytes: ByteArray, val record: BackupRecord?)

private fun readBundle(file: File): SavedBackup = file.inputStream().buffered().use { stream ->
    val input = java.io.DataInputStream(stream)
    val record = checkNotNull(parseSidecar(input.readUTF())) { "Invalid backup record" }
    check(record.sizeBytes == FlasherController.BACKUP_SIZE.toLong() ||
          record.sizeBytes == FlasherController.BACKUP_END.toLong()) { "Incomplete backup" }
    val bytes = ByteArray(record.sizeBytes.toInt())
    input.readFully(bytes)
    check(input.read() == -1 && FirmwareImage.sha256Hex(bytes) == record.sha256) { "Damaged backup" }
    SavedBackup(bytes, record)
}

/** Only a missing bundle permits loading the original app's raw backup. */
fun loadBackup(dir: File): SavedBackup? {
    val bundle = File(dir, BACKUP_FILE_NAME)
    if (bundle.exists()) return readBundle(bundle)
    val legacy = File(dir, LEGACY_NAME)
    if (!legacy.exists()) return null
    check(legacy.length() == FlasherController.BACKUP_END.toLong()) { "Incomplete legacy backup" }
    return SavedBackup(legacy.readBytes(), null)
}

enum class PersistFailPoint { NONE, AFTER_RECORD_TEMP, AFTER_DATA_TEMP }

/** Publish both parts with one rename in the app's private directory. */
fun persistBackup(
    dir: File,
    bytes: ByteArray,
    failAfter: PersistFailPoint = PersistFailPoint.NONE,
): BackupRecord {
    require(bytes.size == FlasherController.BACKUP_SIZE || bytes.size == FlasherController.BACKUP_END) {
        "Incomplete radio backup"
    }
    val record = BackupRecord(FirmwareImage.sha256Hex(bytes), bytes.size.toLong(), System.currentTimeMillis())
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

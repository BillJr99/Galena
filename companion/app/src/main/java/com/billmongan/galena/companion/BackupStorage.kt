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
    /** The bundle layout: 1 the old whole-record file, 2 named parts. An older record without the line reads 1. */
    val version: Int = 1,
)

private const val SIDE_CAR_SHA = "sha256"
private const val SIDE_CAR_SIZE = "sizeBytes"
private const val SIDE_CAR_SAVED_AT = "savedAtMs"
private const val SIDE_CAR_VERSION = "version"

/** Serializes the record as `key=value` lines. Version 2 adds its line; version 1 stays byte-for-byte as before. */
fun BackupRecord.toSidecar(): String {
    val base = "$SIDE_CAR_SHA=$sha256\n$SIDE_CAR_SIZE=$sizeBytes\n$SIDE_CAR_SAVED_AT=$savedAtMs\n"
    return if (version >= 2) base + "$SIDE_CAR_VERSION=$version\n" else base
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
    if (sha.length != 64 || sha.any { it !in '0'..'9' && it !in 'a'..'f' }) return null
    if (size <= 0 || savedAt <= 0) return null
    if (lines.size == 4) {
        val version = value(SIDE_CAR_VERSION, lines[3])?.toIntOrNull() ?: return null
        if (version < 2) return null
        return BackupRecord(sha, size, savedAt, version)
    }
    return BackupRecord(sha, size, savedAt, 1)
}

/**
 * A saved backup: the first [BackupController.BACKUP_END] bytes, the channel area from version 2 and, from
 * version 2 with the map part, the N6 street-map area (mark sector included). Every part is optional so an
 * older bundle still opens exactly as it did.
 */
data class SavedBackup(
    val bytes: ByteArray,
    val channels: ByteArray?,
    val map: ByteArray?,
    val record: BackupRecord?,
) {
    val payload: ByteArray
        get() = bytes + (channels ?: ByteArray(0)) + (map ?: ByteArray(0))
}

/** The channel area's flash address and length (src/flash.h FLASH_CH). */
const val CHANNEL_BASE = 0xF80000
const val CHANNEL_LEN = 0x30000

/** The N6 street-map area's flash address and whole saved length, mark sector included (src/flash_area.h). */
const val MAP_BASE = 0x748000
const val MAP_LEN = 0xB0000

private fun readBundle(file: File): SavedBackup = decodeBundle(file.readBytes())

/** A saved bundle from its bytes, or null when it is not one (a raw flash backup). */
fun parseBundle(bytes: ByteArray): SavedBackup? = runCatching { decodeBundle(bytes) }.getOrNull()

private fun decodeBundle(bytes: ByteArray): SavedBackup {
    val input = java.io.DataInputStream(java.io.ByteArrayInputStream(bytes))
    val record = checkNotNull(parseSidecar(input.readUTF())) { "Invalid backup record" }
    if (record.version >= 2) {
        val parts = input.readInt()
        require(parts in 1..4) { "Damaged backup" }
        var base: ByteArray? = null
        var channels: ByteArray? = null
        var map: ByteArray? = null
        repeat(parts) {
            val addr = input.readInt()
            val len = input.readInt()
            // A negative or huge length must be refused before it becomes an allocation.
            require(len in 0..input.available()) { "Damaged backup" }
            val sha = input.readUTF()
            val data = ByteArray(len)
            input.readFully(data)
            check(sha256Hex(data) == sha) { "Damaged backup" }
            when (addr) {
                0 -> base = data
                CHANNEL_BASE -> channels = data
                MAP_BASE -> map = data
                else -> {}
            }
        }
        check(input.read() == -1) { "Damaged backup" }
        val bytes = checkNotNull(base) { "Incomplete backup" }
        check(record.sizeBytes == bytes.size + (channels?.size ?: 0) + (map?.size ?: 0).toLong()) { "Damaged backup" }
        check(record.sha256 == sha256Hex(bytes + (channels ?: ByteArray(0)) + (map ?: ByteArray(0)))) { "Damaged backup" }
        return SavedBackup(bytes, channels, map, record)
    } else {
        check(record.sizeBytes == BackupController.BACKUP_END.toLong()) { "Incomplete backup" }
        val bytes = ByteArray(BackupController.BACKUP_END)
        input.readFully(bytes)
        check(input.read() == -1 && sha256Hex(bytes) == record.sha256) { "Damaged backup" }
        return SavedBackup(bytes, null, null, record)
    }
}

/** Loads the saved backup bundle, or null when none was ever saved. */
fun loadBackup(dir: File): SavedBackup? {
    val bundle = File(dir, BACKUP_FILE_NAME)
    if (!bundle.exists()) return null
    return readBundle(bundle)
}

enum class PersistFailPoint { NONE, AFTER_RECORD_TEMP, AFTER_DATA_TEMP }

/** Publish the bundle with one rename in the app's private directory. [map] is the whole saved area, mark sector included. */
fun persistBackup(
    dir: File,
    bytes: ByteArray,
    channels: ByteArray,
    failAfter: PersistFailPoint = PersistFailPoint.NONE,
    map: ByteArray? = null,
): BackupRecord {
    require(bytes.size == BackupController.BACKUP_END) { "Incomplete radio backup" }
    require(channels.size == CHANNEL_LEN) { "Incomplete radio channel area" }
    if (map != null) require(map.size == MAP_LEN) { "Incomplete street-map area" }
    val payload = bytes + channels + (map ?: ByteArray(0))
    val record = BackupRecord(sha256Hex(payload), payload.size.toLong(), System.currentTimeMillis(), version = 2)
    val tmp = File(dir, "$BACKUP_FILE_NAME.tmp")
    try {
        FileOutputStream(tmp).use { file ->
            val out = java.io.DataOutputStream(file)
            out.writeUTF(record.toSidecar())
            out.writeInt(if (map == null) 2 else 3)
            out.writeInt(0)
            out.writeInt(bytes.size)
            out.writeUTF(sha256Hex(bytes))
            out.write(bytes)
            check(failAfter != PersistFailPoint.AFTER_RECORD_TEMP)
            out.writeInt(CHANNEL_BASE)
            out.writeInt(channels.size)
            out.writeUTF(sha256Hex(channels))
            out.write(channels)
            if (map != null) {
                out.writeInt(MAP_BASE)
                out.writeInt(map.size)
                out.writeUTF(sha256Hex(map))
                out.write(map)
            }
            file.fd.sync()
            check(failAfter != PersistFailPoint.AFTER_DATA_TEMP)
        }
        val saved = readBundle(tmp)
        check(saved.record == record && saved.bytes.contentEquals(bytes) &&
            saved.channels?.contentEquals(channels) == true &&
            (if (map == null) saved.map == null else saved.map?.contentEquals(map) == true))
        check(tmp.renameTo(File(dir, BACKUP_FILE_NAME)))
        return record
    } catch (e: Exception) {
        tmp.delete()
        throw IllegalStateException("Could not save backup", e)
    }
}

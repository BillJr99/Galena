package com.billmongan.galena.flasher

/**
 * Mandatory backup-before-flash state machine for the Galena Flasher UI.
 * Flashing is blocked until a verified backup of the radio's flash exists
 * and a verified firmware image has been loaded.
 */
class FlashWorkflowState {
    sealed interface Phase {
        data object Idle : Phase
        data class BackingUp(val bytesRead: Int, val totalBytes: Int) : Phase
        data class BackupVerified(val backupSha256: String, val bytesRead: Int) : Phase
        data class ReadyToFlash(val backupSha256: String, val image: FirmwareImage.Verified) : Phase
        data class Flashing(val blocksSent: Int, val totalBlocks: Int) : Phase
        data class Complete(val backupSha256: String, val imageSha256: String) : Phase
        data class Restoring(val pagesWritten: Int, val totalPages: Int) : Phase
        data class Failed(val message: String) : Phase
    }

    var phase: Phase = Phase.Idle
        private set

    var backupSha256: String? = null
        private set

    var verifiedImage: FirmwareImage.Verified? = null
        private set

    val canFlash: Boolean
        get() = backupSha256 != null && verifiedImage != null

    fun beginBackup(totalBytes: Int) {
        require(totalBytes > 0) { "totalBytes must be positive" }
        phase = Phase.BackingUp(0, totalBytes)
    }

    fun recordBackupProgress(bytesRead: Int, totalBytes: Int) {
        require(bytesRead in 0..totalBytes) { "bytesRead out of range" }
        phase = Phase.BackingUp(bytesRead, totalBytes)
    }

    fun completeBackup(backupBytes: ByteArray): String {
        require(backupBytes.isNotEmpty() && backupBytes.size % Dm32Protocol.PAGE_SIZE == 0) {
            "backup must be a non-empty multiple of ${Dm32Protocol.PAGE_SIZE} bytes"
        }
        val digest = FirmwareImage.sha256Hex(backupBytes)
        backupSha256 = digest
        val img = verifiedImage
        phase = if (img != null) Phase.ReadyToFlash(digest, img) else Phase.BackupVerified(digest, backupBytes.size)
        return digest
    }

    fun loadVerifiedImage(image: FirmwareImage.Verified) {
        verifiedImage = image
        val backup = backupSha256
        if (backup != null) {
            phase = Phase.ReadyToFlash(backup, image)
        }
    }

    fun startFlash(): Int {
        val backup = backupSha256 ?: throw IllegalStateException("Mandatory backup must complete before flashing")
        val image = verifiedImage ?: throw IllegalStateException("A verified firmware image is required before flashing")
        check(backup.isNotBlank()) { "Backup digest missing" }
        val totalBlocks = image.blockCount
        phase = Phase.Flashing(0, totalBlocks)
        return totalBlocks
    }

    fun recordFlashBlock(blocksSent: Int) {
        val current = phase as? Phase.Flashing ?: throw IllegalStateException("Not currently flashing")
        require(blocksSent in 0..current.totalBlocks) { "blocksSent out of range" }
        phase = Phase.Flashing(blocksSent, current.totalBlocks)
    }

    fun completeFlash() {
        val backup = backupSha256 ?: throw IllegalStateException("Missing backup digest")
        val image = verifiedImage ?: throw IllegalStateException("Missing verified image")
        check(phase is Phase.Flashing) { "Not currently flashing" }
        phase = Phase.Complete(backup, image.sha256Hex)
    }

    fun startRestore(backupBytes: ByteArray, expectedSha256: String): Int {
        require(backupBytes.isNotEmpty() && backupBytes.size % Dm32Protocol.PAGE_SIZE == 0) {
            "restore backup must be a non-empty multiple of ${Dm32Protocol.PAGE_SIZE} bytes"
        }
        val actual = FirmwareImage.sha256Hex(backupBytes)
        require(actual == expectedSha256.trim().lowercase()) { "backup SHA-256 mismatch" }
        val pages = backupBytes.size / Dm32Protocol.PAGE_SIZE
        phase = Phase.Restoring(0, pages)
        return pages
    }

    fun fail(message: String) {
        phase = Phase.Failed(message)
    }

    fun reset() {
        backupSha256 = null
        verifiedImage = null
        phase = Phase.Idle
    }
}

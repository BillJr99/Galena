package com.billmongan.galena.flasher

import java.security.MessageDigest

/**
 * Verifies a DM-32 firmware image before flashing: checks Baofeng BFUV32-V2 framing
 * (matching the Makefile) and SHA-256 integrity against the expected digest.
 */
object FirmwareImage {
    data class Verified(
        val payload: ByteArray,
        val sha256Hex: String,
        val baofengFramed: Boolean,
    ) {
        val blockCount: Int get() = (payload.size + Dm32Protocol.BLOCK_SIZE - 1) / Dm32Protocol.BLOCK_SIZE
    }

    fun sha256Hex(bytes: ByteArray): String {
        val digest = MessageDigest.getInstance("SHA-256").digest(bytes)
        return digest.joinToString("") { "%02x".format(it) }
    }

    /**
     * Verify a Baofeng BFUV32-V2 framed firmware file:
     * 1) SHA-256 matches [expectedSha256Hex] (64 hex chars, case-insensitive).
     * 2) 256-byte header starts with `BFUV32-V2` and ends with `END` at 0xFD..0xFF.
     * 3) Stripped application payload is within `1..MAX_APP_SIZE`.
     */
    fun verifyBaofengImage(fileBytes: ByteArray, expectedSha256Hex: String): Verified {
        val want = expectedSha256Hex.trim().lowercase()
        require(want.length == 64 && want.all { it in '0'..'9' || it in 'a'..'f' }) {
            "expected SHA-256 must be 64 hex characters"
        }
        val actual = sha256Hex(fileBytes)
        require(actual == want) { "SHA-256 mismatch: expected $want, got $actual" }
        require(fileBytes.size > Dm32Protocol.HEADER_SIZE) { "image too short for Baofeng header" }

        val magic = String(fileBytes, 0, 9, Charsets.US_ASCII)
        require(magic == Dm32Protocol.MODEL_TAG) { "missing BFUV32-V2 header tag" }
        val trailer = String(fileBytes, 0xFD, 3, Charsets.US_ASCII)
        require(trailer == "END") { "missing END marker in Baofeng header" }

        val payload = fileBytes.copyOfRange(Dm32Protocol.HEADER_SIZE, fileBytes.size)
        require(payload.size in 1..Dm32Protocol.MAX_APP_SIZE) {
            "firmware payload size out of bounds: ${payload.size}"
        }
        return Verified(payload = payload, sha256Hex = actual, baofengFramed = true)
    }
}

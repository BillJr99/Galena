package com.billmongan.galena.flasher

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test

class FirmwareImageTest {
    private fun wrapBaofeng(payload: ByteArray): ByteArray {
        val header = ByteArray(Dm32Protocol.HEADER_SIZE) { 0xFF.toByte() }
        "BFUV32-V2".toByteArray(Charsets.US_ASCII).copyInto(header, 0)
        "END".toByteArray(Charsets.US_ASCII).copyInto(header, 0xFD)
        return header + payload
    }

    @Test fun validBaofengImageVerifiesHeaderAndSha256() {
        val payload = ByteArray(2050) { (it and 0xFF).toByte() }
        val image = wrapBaofeng(payload)
        val digest = FirmwareImage.sha256Hex(image)

        val verified = FirmwareImage.verifyBaofengImage(image, digest.uppercase())
        assertTrue(verified.baofengFramed)
        assertArrayEquals(payload, verified.payload)
        assertEquals(digest, verified.sha256Hex)
        assertEquals(3, verified.blockCount)
    }

    @Test fun mismatchedSha256IsRejected() {
        val image = wrapBaofeng(ByteArray(1024) { 0x42 })
        assertThrows(IllegalArgumentException::class.java) {
            FirmwareImage.verifyBaofengImage(image, "0".repeat(64))
        }
    }

    @Test fun badBaofengHeaderOrTrailerIsRejected() {
        val image = wrapBaofeng(ByteArray(1024) { 0x42 })
        image[0] = 'X'.code.toByte()
        val digest = FirmwareImage.sha256Hex(image)
        assertThrows(IllegalArgumentException::class.java) {
            FirmwareImage.verifyBaofengImage(image, digest)
        }

        val badTrailer = wrapBaofeng(ByteArray(1024) { 0x42 })
        badTrailer[0xFF] = 'X'.code.toByte()
        val trailerDigest = FirmwareImage.sha256Hex(badTrailer)
        assertThrows(IllegalArgumentException::class.java) {
            FirmwareImage.verifyBaofengImage(badTrailer, trailerDigest)
        }
    }

    @Test fun oversizedOrEmptyPayloadIsRejected() {
        val empty = wrapBaofeng(ByteArray(0))
        assertThrows(IllegalArgumentException::class.java) {
            FirmwareImage.verifyBaofengImage(empty, FirmwareImage.sha256Hex(empty))
        }

        val tooBig = wrapBaofeng(ByteArray(Dm32Protocol.MAX_APP_SIZE + 1))
        assertThrows(IllegalArgumentException::class.java) {
            FirmwareImage.verifyBaofengImage(tooBig, FirmwareImage.sha256Hex(tooBig))
        }
    }
}

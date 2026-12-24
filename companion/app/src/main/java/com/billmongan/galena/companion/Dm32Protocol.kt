package com.billmongan.galena.companion

/**
 * DM-32 programming-mode framing, read-only subset shared with the Galena Flasher.
 *
 * Only the flash read command (`52 a0 a1 a2 l0 l1`) and its `57 ...` response are defined here.
 * The flasher additionally defines the loader header/data packets and the restore page frame;
 * the companion deliberately omits them so no write or flash path can be built on this object.
 */
object Dm32Protocol {
    const val BAUD_RATE = 115200
    const val BLOCK_SIZE = 1024
    const val PAGE_SIZE = 4096

    const val CMD_ACK: Byte = 0x06

    /** Build a 6-byte flash read command: `52 a0 a1 a2 l0 l1` (24-bit LE address, 16-bit LE length). */
    fun buildReadFrame(address: Int, length: Int): ByteArray {
        require(address in 0..0xFFFFFF) { "address out of 24-bit range: $address" }
        require(length in 1..0xFFFF) { "length out of 16-bit range: $length" }
        return byteArrayOf(
            0x52,
            (address and 0xFF).toByte(),
            ((address ushr 8) and 0xFF).toByte(),
            ((address ushr 16) and 0xFF).toByte(),
            (length and 0xFF).toByte(),
            ((length ushr 8) and 0xFF).toByte(),
        )
    }

    /** Parse a `57 a0 a1 a2 l0 l1 <data>` response and verify address and length. */
    fun parseReadResponse(frame: ByteArray, expectedAddress: Int, expectedLength: Int): ByteArray {
        require(frame.size == 6 + expectedLength) { "unexpected read response size: ${frame.size}" }
        require(frame[0] == 0x57.toByte()) { "unexpected response opcode: ${frame[0]}" }
        val addr = (frame[1].toInt() and 0xFF) or
            ((frame[2].toInt() and 0xFF) shl 8) or
            ((frame[3].toInt() and 0xFF) shl 16)
        val len = (frame[4].toInt() and 0xFF) or ((frame[5].toInt() and 0xFF) shl 8)
        require(addr == expectedAddress) { "address mismatch: got $addr expected $expectedAddress" }
        require(len == expectedLength) { "length mismatch: got $len expected $expectedLength" }
        return frame.copyOfRange(6, frame.size)
    }
}

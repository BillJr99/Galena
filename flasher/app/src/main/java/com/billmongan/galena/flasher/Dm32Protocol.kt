package com.billmongan.galena.flasher

/**
 * DM-32 serial framing for firmware updates (PTT + SK1 loader, 115200 8N1)
 * and flash backup/restore (programming mode, 115200 8N1).
 */
object Dm32Protocol {
    const val BAUD_RATE = 115200
    const val BLOCK_SIZE = 1024
    const val PAGE_SIZE = 4096
    const val MAX_APP_SIZE = 0xF4000
    const val HEADER_SIZE = 256
    const val CODEPLUG_START = 0x1000
    const val CODEPLUG_END = 0xC9000
    const val CALIBRATION_PAGE_END = 0x1000
    const val CALIBRATION_PAGE = 0xA7000
    const val CAL_ID_OFFSET = 0xFFF
    const val CAL_ID = 2
    const val CAL_COMPARE_LEN = 0x108
    /** Factory RF calibration page on the DM-32 (4 KB at 0xA7000; see docs/FEATURES.md and sim/sim_hw.c). */
    const val CALIBRATION_PAGE_ADDR = 0xA7000
    /** Page ID byte at page+0xFFF marking a calibration/protected page (tools/dm32-backup.html). */
    const val CALIBRATION_PAGE_ID: Byte = 0x02

    /** Galena's own DMR contacts (src/contacts.h): two sectors used in turn, backed up after the codeplug. */
    const val CONTACTS_START = 0xFBC000
    const val CONTACTS_PAGES = 2
    const val CONTACTS_SIZE = CONTACTS_PAGES * PAGE_SIZE

    const val CMD_HELLO: Byte = 0x52
    const val CMD_ACK: Byte = 0x06
    const val CMD_READY: Byte = 0x43
    const val CMD_DATA: Byte = 0x02
    const val CMD_EOT: Byte = 0x04
    const val MODEL_TAG = "BFUV32-V2"

    /** Standard CRC-16/XMODEM (poly 0x1021, init 0x0000). */
    fun crc16Xmodem(data: ByteArray, offset: Int = 0, length: Int = data.size - offset): Int {
        require(offset >= 0 && length >= 0 && offset + length <= data.size) { "invalid slice" }
        var crc = 0
        for (i in offset until offset + length) {
            crc = crc xor ((data[i].toInt() and 0xFF) shl 8)
            repeat(8) {
                crc = if ((crc and 0x8000) != 0) ((crc shl 1) xor 0x1021) and 0xFFFF else (crc shl 1) and 0xFFFF
            }
        }
        return crc
    }

    /**
     * Build the 132-byte YMODEM-style loader header packet:
     * `[0x00, 0xFF] + 128-byte (filename\0decimalSize\0...) + big-endian CRC-16/XMODEM`.
     */
    fun buildHeaderPacket(filename: String, imageSize: Int): ByteArray {
        require(filename.isNotBlank()) { "filename must not be blank" }
        require(imageSize in 1..MAX_APP_SIZE) { "imageSize out of range: $imageSize" }
        val meta = "$filename\u0000$imageSize\u0000".toByteArray(Charsets.US_ASCII)
        require(meta.size <= 128) { "header metadata exceeds 128 bytes" }
        val payload = ByteArray(128)
        meta.copyInto(payload, 0)
        val crc = crc16Xmodem(payload)
        return ByteArray(132).also { out ->
            out[0] = 0x00
            out[1] = 0xFF.toByte()
            payload.copyInto(out, 2)
            out[130] = ((crc ushr 8) and 0xFF).toByte()
            out[131] = (crc and 0xFF).toByte()
        }
    }

    /**
     * Build a 1028-byte firmware data block packet for 0-based [blockIndex]:
     * `[seq, 0xFF - seq] + 1024-byte zero-padded payload + big-endian CRC-16/XMODEM`.
     */
    fun buildDataBlockPacket(blockIndex: Int, payload: ByteArray): ByteArray {
        require(blockIndex >= 0) { "blockIndex must be non-negative" }
        require(payload.size <= BLOCK_SIZE) { "payload exceeds $BLOCK_SIZE bytes" }
        val seq = (blockIndex + 1) and 0xFF
        val block = ByteArray(BLOCK_SIZE)
        payload.copyInto(block, 0)
        val crc = crc16Xmodem(block)
        return ByteArray(BLOCK_SIZE + 4).also { out ->
            out[0] = seq.toByte()
            out[1] = (0xFF - seq).toByte()
            block.copyInto(out, 2)
            out[BLOCK_SIZE + 2] = ((crc ushr 8) and 0xFF).toByte()
            out[BLOCK_SIZE + 3] = (crc and 0xFF).toByte()
        }
    }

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

    /**
     * Build a 4 KB restore page write frame: `57 a0 a1 a2 00 10 <4096 bytes>`.
     * Like the upstream restore form (`tools/dm32-backup.html`), this is header plus data with no trailing CRC.
     * Refuses writing into page 0 (`< 0x1000`) or the factory calibration page (`0xA7000`) unless [allowCalibration] is true.
     */
    fun buildRestorePageFrame(address: Int, pageData: ByteArray, allowCalibration: Boolean = false): ByteArray {
        require(pageData.size == PAGE_SIZE) { "restore page must be exactly $PAGE_SIZE bytes" }
        require(address % PAGE_SIZE == 0 && address in 0..0xFFF000) { "unaligned address: $address" }
        require(allowCalibration || (address >= CALIBRATION_PAGE_END && address != CALIBRATION_PAGE_ADDR)) {
            "refusing to overwrite factory calibration page at 0x${address.toString(16)}"
        }
        return ByteArray(6 + PAGE_SIZE).also { out ->
            out[0] = 0x57
            out[1] = (address and 0xFF).toByte()
            out[2] = ((address ushr 8) and 0xFF).toByte()
            out[3] = ((address ushr 16) and 0xFF).toByte()
            out[4] = 0x00
            out[5] = 0x10
            pageData.copyInto(out, 6)
        }
    }
}

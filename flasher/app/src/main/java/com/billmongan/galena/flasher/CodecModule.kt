package com.billmongan.galena.flasher

import java.security.MessageDigest

/**
 * The codec module file the loader reads (docs/CODEC-MODULE.md). The same checks the firmware's
 * start-up runs, so a file the loader accepts is a file the radio accepts. No real codec, source
 * or binary is read, linked or named here.
 */
object CodecModule {
    const val SLOT_ADDR = 0x030E8000
    // The codec data is held to the first 21 sectors; the last three [0x030FD000, 0x03100000)
    // hold the optional voice container and must keep every byte.
    const val SLOT_SECTORS = 21
    const val SLOT_LIMIT = 0x030FD000
    const val SLOT_BYTES = SLOT_LIMIT - SLOT_ADDR
    const val SLOT_SIZE = 0x18000		// whole span, reads only
    const val WINDOW_ADDR = 0x00043A00
    const val WINDOW_SIZE = 83456
    const val ENTRIES = 10
    const val HEADER_LEN = 96
    // The factory calibration page (src/cal.c, docs/FEATURES.md) and the radio ID the firmware shows
    // in Settings > About: the CRC-32 of its working image, so a slot backup can be bound to its radio.
    const val CAL_PAGE = 0xA7000
    const val CAL_PAGE_OFFSET = 0xFFF
    const val CAL_PAGE_ID = 2
    const val CAL_WORKING_LEN = 0x16D

    data class Info(val length: Int, val memSize: Int, val name: String, val sha256: String)

    private fun u32(b: ByteArray, o: Int): Int =
        ((b[o].toLong() and 255) or ((b[o + 1].toLong() and 255) shl 8) or
            ((b[o + 2].toLong() and 255) shl 16) or ((b[o + 3].toLong() and 255) shl 24)).toInt()

    private fun u16(b: ByteArray, o: Int): Int = (b[o].toInt() and 255) or ((b[o + 1].toInt() and 255) shl 8)

    fun crc32(b: ByteArray): Int {
        var c = -1
        for (x in b) {
            c = c xor (x.toInt() and 0xFF)
            repeat(8) { c = if ((c and 1) != 0) (c ushr 1) xor 0xEDB88320.toInt() else c ushr 1 }
        }
        return c.inv()
    }

    private fun zeroed(b: ByteArray, len: Int): ByteArray {
        val o = b.copyOfRange(0, len)
        for (i in 32..35) o[i] = 0
        for (i in 40..71) o[i] = 0
        return o
    }

    /** Validate a candidate module file, or throw with the field that failed. */
    fun validate(bytes: ByteArray): Info {
        require(bytes.size >= HEADER_LEN) { "short" }
        val magic = u32(bytes, 0); val version = u16(bytes, 4); val flags = u16(bytes, 6)
        val target = u32(bytes, 8); val loadAddr = u32(bytes, 12); val slotAddr = u32(bytes, 16)
        val length = u32(bytes, 20)
        // Unsigned: a high-bit entry table (for example 0xFFFFFFE0) is a table-end failure, not a
        // negative offset that the earlier bound would call a table failure. The page agrees.
        val entryTable = u32(bytes, 24).toLong() and 0xFFFFFFFFL
        val entryCount = u16(bytes, 28); val reserved = u16(bytes, 30)
        val crc = u32(bytes, 32); val memSize = u32(bytes, 36)
        require(magic == 0x4D445647) { "magic" }
        require(version == 1) { "version" }
        require(target == 0x32334D44) { "target" }
        require((flags and 1) != 0 && reserved == 0) { "flags" }
        require(loadAddr == WINDOW_ADDR && slotAddr == SLOT_ADDR) { "addr" }
        require(length in HEADER_LEN..minOf(bytes.size, SLOT_BYTES) && length <= WINDOW_SIZE) { "length" }
        require(memSize >= length && memSize <= WINDOW_SIZE) { "mem-size" }
        require(entryCount == ENTRIES) { "entry-count" }
        require(entryTable >= HEADER_LEN && entryTable and 3 == 0L) { "table" }
        require(entryTable <= length - ENTRIES * 4) { "table-end" }
        require(crc32(zeroed(bytes, length)) == crc) { "crc" }
        for (i in 0 until ENTRIES) {
            val off = u32(bytes, entryTable.toInt() + i * 4).toLong() and 0xFFFFFFFFL
            require(off >= HEADER_LEN && off < length && (off and 1) == 1L) { "entry" }
        }
        var nameLen = 0
        while (nameLen < 24 && bytes[72 + nameLen].toInt() != 0) nameLen++
        val name = String(bytes, 72, nameLen).ifEmpty { "codec" }
        val sha = MessageDigest.getInstance("SHA-256").digest(zeroed(bytes, length))
            .joinToString("") { "%02x".format(it) }
        return Info(length, memSize, name, sha)
    }

    /**
     * This radio's ID, the number the firmware shows in Settings > About (src/cal.c): the CRC-32 of the
     * calibration page's working image, its first 0x108 bytes, 0x15 at +0x200 and 0x50 at +0x300.
     * 0 when [page] is not a calibration page (no page marker), so a caller can refuse to bind a
     * backup to a radio it cannot identify.
     */
    fun radioId(page: ByteArray): Long {
        if (page.size < 0x1000 || page[CAL_PAGE_OFFSET] != CAL_PAGE_ID.toByte()) return 0L
        val im = ByteArray(CAL_WORKING_LEN)
        page.copyInto(im, 0, 0, 0x108)
        page.copyInto(im, 0x108, 0x200, 0x215)
        page.copyInto(im, 0x11D, 0x300, 0x350)
        return crc32(im).toLong() and 0xFFFFFFFFL
    }

    /** The 21-sector codec region image: the module's stored bytes, then 0xFF. */
    fun slotBytes(bytes: ByteArray, length: Int): ByteArray {
        val out = ByteArray(SLOT_BYTES).also { it.fill(0xFF.toByte()) }
        bytes.copyOfRange(0, length).copyInto(out, 0)
        return out
    }
}

package com.billmongan.galena.flasher

import java.security.MessageDigest

/**
 * The codec module file the loader reads (docs/CODEC-MODULE.md). The same checks the firmware's
 * start-up runs, so a file the loader accepts is a file the radio accepts. No real codec, source
 * or binary is read, linked or named here.
 */
object CodecModule {
    const val SLOT_ADDR = 0x030E8000
    const val SLOT_SIZE = 0x18000
    const val WINDOW_ADDR = 0x00043A00
    const val WINDOW_SIZE = 83456
    const val ENTRIES = 10
    const val HEADER_LEN = 96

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
        val length = u32(bytes, 20); val entryTable = u32(bytes, 24)
        val entryCount = u16(bytes, 28); val reserved = u16(bytes, 30)
        val crc = u32(bytes, 32); val memSize = u32(bytes, 36)
        require(magic == 0x4D445647) { "magic" }
        require(version == 1) { "version" }
        require(target == 0x32334D44) { "target" }
        require((flags and 1) != 0 && reserved == 0) { "flags" }
        require(loadAddr == WINDOW_ADDR && slotAddr == SLOT_ADDR) { "addr" }
        require(length in HEADER_LEN..minOf(bytes.size, SLOT_SIZE) && length <= WINDOW_SIZE) { "length" }
        require(memSize >= length && memSize <= WINDOW_SIZE) { "mem-size" }
        require(entryCount == ENTRIES) { "entry-count" }
        require(entryTable >= HEADER_LEN && entryTable and 3 == 0) { "table" }
        require(entryTable <= length - ENTRIES * 4) { "table-end" }
        require(crc32(zeroed(bytes, length)) == crc) { "crc" }
        for (i in 0 until ENTRIES) {
            val off = u32(bytes, entryTable + i * 4)
            require(off >= HEADER_LEN && off < length && (off and 1) != 0) { "entry" }
        }
        var nameLen = 0
        while (nameLen < 24 && bytes[72 + nameLen].toInt() != 0) nameLen++
        val name = String(bytes, 72, nameLen).ifEmpty { "codec" }
        val sha = MessageDigest.getInstance("SHA-256").digest(zeroed(bytes, length))
            .joinToString("") { "%02x".format(it) }
        return Info(length, memSize, name, sha)
    }

    /** The 96 KB slot image: the module's stored bytes, then 0xFF. */
    fun slotBytes(bytes: ByteArray, length: Int): ByteArray {
        val out = ByteArray(SLOT_SIZE).also { it.fill(0xFF.toByte()) }
        bytes.copyOfRange(0, length).copyInto(out, 0)
        return out
    }
}

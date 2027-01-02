package com.billmongan.galena.flasher

/**
 * The optional voice container the web page and this app can side-load into the last three flash
 * sectors. Same checks as the firmware's read-only start-up check and the page's check; all vectors
 * are made up. Returns null when the container is good, else the failed field.
 */
object Gtv1 {
    const val SIZE = 8976
    const val DATA = 8960
    const val ADDR = 0x030FD000
    const val SECTORS = 3
    const val IMAGE = SECTORS * 4096

    private fun u16(b: ByteArray, o: Int) = (b[o].toInt() and 255) or ((b[o + 1].toInt() and 255) shl 8)

    private fun u32(b: ByteArray, o: Int) =
        (b[o].toLong() and 255) or ((b[o + 1].toLong() and 255) shl 8) or
            ((b[o + 2].toLong() and 255) shl 16) or ((b[o + 3].toLong() and 255) shl 24)

    private fun crcContinue(c0: Int, b: ByteArray, from: Int, len: Int): Int {
        var c = c0
        for (i in from until from + len) {
            c = c xor (b[i].toInt() and 0xFF)
            repeat(8) { c = if ((c and 1) != 0) (c ushr 1) xor 0xEDB88320.toInt() else c ushr 1 }
        }
        return c
    }

    fun validate(b: ByteArray): String? {
        if (b.size < SIZE) return "short"
        if (b.size > SIZE) return "long"
        if ((0 until 16).all { b[it] == 0xFF.toByte() }) return "erased"
        if (b[0] != 'G'.code.toByte() || b[1] != 'T'.code.toByte() ||
            b[2] != 'V'.code.toByte() || b[3] != '1'.code.toByte()) return "magic"
        if (u16(b, 4) != 1) return "version"
        if (b[6] != 'D'.code.toByte() || b[7] != 'M'.code.toByte()) return "target"
        if (u32(b, 8).toInt() != DATA) return "length"
        // CRC-32 over the header without its CRC field, then the payload.
        var c = crcContinue(-1, b, 0, 12)
        c = crcContinue(c, b, 16, DATA)
        return if (c.inv().toLong() and 0xFFFFFFFFL == u32(b, 12)) null else "crc"
    }

    /** The three-sector image to write: the file's bytes then erased padding. */
    fun image(b: ByteArray): ByteArray {
        require(b.size == SIZE) { "container size" }
        return ByteArray(IMAGE).also { it.fill(0xFF.toByte()); b.copyInto(it) }
    }
}

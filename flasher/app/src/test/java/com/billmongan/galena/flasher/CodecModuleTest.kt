package com.billmongan.galena.flasher

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/** The codec module file the loader reads, with a made-up module. No real codec is read or built. */
class CodecModuleTest {
    private val modlen = 136
    private fun build(
        magic: Int = 0x4D445647,
        version: Int = 1,
        flags: Int = 1,
        reserved: Int = 0,
        length: Int = modlen,
        entryTable: Int = CodecModule.HEADER_LEN,
        offMode: Int = 0,
    ): ByteArray {
        val b = ByteArray(modlen)
        fun u32(o: Int, v: Int) { b[o] = (v and 255).toByte(); b[o + 1] = ((v shr 8) and 255).toByte(); b[o + 2] = ((v shr 16) and 255).toByte(); b[o + 3] = ((v shr 24) and 255).toByte() }
        fun u16(o: Int, v: Int) { b[o] = (v and 255).toByte(); b[o + 1] = ((v shr 8) and 255).toByte() }
        u32(0, magic); u16(4, version); u16(6, flags); u32(8, 0x32334D44)
        u32(12, CodecModule.WINDOW_ADDR); u32(16, CodecModule.SLOT_ADDR)
        u32(20, length); u32(24, entryTable); u16(28, CodecModule.ENTRIES); u16(30, reserved)
        u32(36, length)
        "made-up test module".forEachIndexed { i, c -> b[72 + i] = c.code.toByte() }
        if (entryTable in 0..(modlen - CodecModule.ENTRIES * 4)) {
            for (i in 0 until CodecModule.ENTRIES) {
                val off = when (offMode) {
                    1 -> CodecModule.HEADER_LEN + i * 4
                    2 -> 4 + i
                    3 -> length
                    else -> (CodecModule.HEADER_LEN + i * 4) or 1
                }
                u32(entryTable + i * 4, off)
            }
        }
        val crc = CodecModule.crc32(zeroed(b, length))
        u32(32, crc)
        return b
    }

    private fun zeroed(b: ByteArray, len: Int): ByteArray {
        val n = minOf(len, b.size)
        val o = b.copyOfRange(0, n)
        for (i in 32..35) if (i < n) o[i] = 0
        for (i in 40..71) if (i < n) o[i] = 0
        return o
    }

    @Test
    fun acceptsAMadeUpModule() {
        val info = CodecModule.validate(build())
        assertEquals(modlen, info.length)
        assertEquals("made-up test module", info.name)
        assertEquals(64, info.sha256.length)
    }

    @Test
    fun refusesTheBadFields() {
        val cases = listOf(
            { build(magic = 0x12345678) } to "magic",
            { build(version = 2) } to "version",
            { build(flags = 0) } to "flags",
            { build(reserved = 7) } to "flags",
            { build(length = modlen + 1) } to "length",
            { build(entryTable = CodecModule.HEADER_LEN + 4) } to "table-end",
            // A high-bit table offset is unsigned: the page reports table-end, not a negative table.
            { build(entryTable = -32) } to "table-end",
            { build(entryTable = CodecModule.HEADER_LEN + 2) } to "table",
            { build(offMode = 1) } to "entry",
            { build(offMode = 2) } to "entry",
            { build(offMode = 3) } to "entry",
        )
        for ((make, reason) in cases) {
            try {
                CodecModule.validate(make())
                error("accepted a module that should fail: $reason")
            } catch (e: IllegalArgumentException) {
                assertEquals(reason, e.message)
            }
        }
    }

    @Test
    fun radioIdIsTheCrcOfTheCalibrationWorkingImage() {
        val page = ByteArray(0x1000)
        page[0] = 1
        assertEquals(0L, CodecModule.radioId(page))
        page[CodecModule.CAL_PAGE_OFFSET] = CodecModule.CAL_PAGE_ID.toByte()
        val im = ByteArray(CodecModule.CAL_WORKING_LEN)
        page.copyInto(im, 0, 0, 0x108)
        page.copyInto(im, 0x108, 0x200, 0x215)
        page.copyInto(im, 0x11D, 0x300, 0x350)
        val id = CodecModule.radioId(page)
        assertEquals(CodecModule.crc32(im).toLong() and 0xFFFFFFFFL, id)
        assertTrue(id != 0L)
        // A byte outside the working image does not change the ID; one inside it does.
        val outside = page.copyOf(); outside[0x400] = (outside[0x400].toInt() xor 1).toByte()
        assertEquals(id, CodecModule.radioId(outside))
        val inside = page.copyOf(); inside[0x200] = (inside[0x200].toInt() xor 1).toByte()
        assertTrue(CodecModule.radioId(inside) != id)
    }

    @Test
    fun slotBytesAreTheModuleThenFF() {
        val b = build()
        val slot = CodecModule.slotBytes(b, modlen)
        assertEquals(CodecModule.SLOT_BYTES, slot.size)
        assertEquals(0x15000, CodecModule.SLOT_BYTES)
        assertEquals(21, CodecModule.SLOT_SECTORS)
        assertArrayEquals(b, slot.copyOfRange(0, modlen))
        assertTrue(slot.copyOfRange(modlen, slot.size).all { it == 0xFF.toByte() })
    }
}

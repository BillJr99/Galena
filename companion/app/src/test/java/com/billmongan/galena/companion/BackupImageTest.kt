package com.billmongan.galena.companion

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * Made-up whole-chip backups only. The layouts are the ones src/chans.h and src/iddb.c document;
 * nothing here is a real radio's bytes.
 */
class BackupImageTest {
    private fun empty(size: Int = 0xFB0000): ByteArray = ByteArray(size)

    private fun channelArea(img: ByteArray) {
        img[0xF80000] = 'W'.code.toByte()
        img[0xF80001] = 'X'.code.toByte()
        img[0xF80002] = 'C'.code.toByte()
        img[0xF80003] = '1'.code.toByte()
        // two zones, five records in use (informational)
        le16(img, 0xF80004, 2)
        le16(img, 0xF80006, 5)
        // zone table at +16
        zone(img, 0, "Home", first = 0, count = 2)
        zone(img, 1, "Repeaters", first = 2, count = 1)
        // member list at +0x1000
        le16(img, 0xF80000 + 0x1000, 0)
        le16(img, 0xF80000 + 0x1002, 1)
        le16(img, 0xF80000 + 0x1004, 2)
        // records at +0x3000
        record(img, 0, "Made Up A", rx = 146_520_000, tx = 0, flags = 1)
        record(img, 1, "Made Up B", rx = 146_940_000, tx = 146_340_000, rxTone = 1000, txTone = 1000)
        // CHIRP's D023N: the firmware word keeps the octal number, 0o023 = 0x13.
        record(img, 2, "Made Up C", rx = 444_100_000, tx = 449_100_000, dcsRx = 0x13)
        record(img, 3, "Free-ish", rx = 0xFFFFFFFF)
        record(img, 4, "DMR One", rx = 438_800_000, tx = 438_800_000, digital = 1, color = 2, timeslot2 = true, tg = 9)
    }

    private fun contacts(img: ByteArray) {
        val base = 0x800000
        img[base] = 'W'.code.toByte()
        img[base + 1] = 'X'.code.toByte()
        img[base + 2] = 'I'.code.toByte()
        img[base + 3] = 'D'.code.toByte()
        le32(img, base + 4, 2)
        img[base + 8] = 24
        contact(img, 0, 1234567, "N0CALL", "Invented One")
        contact(img, 1, 7654321, "N0CALL2", "Second Person")
    }

    @Test fun parsesZonesChannelsAndContactsFromMadeUpAreas() {
        val img = empty()
        channelArea(img)
        contacts(img)
        val parsed = BackupImage.parse(img)
        assertTrue(parsed.hasChannels)
        assertTrue(parsed.hasContacts)
        assertEquals(listOf("Home", "Repeaters"), parsed.zones.map { it.name })
        val home = parsed.zones[0].channels
        assertEquals(2, home.size)
        assertEquals("Made Up A", home[0].name)
        assertEquals(146_520_000L, home[0].rxHz)
        assertEquals(null, home[0].txHz)
        assertEquals("Made Up B", home[1].name)
        assertEquals(146_940_000L, home[1].rxHz)
        assertEquals(146_340_000L, home[1].txHz)
        assertEquals("100.0 Hz", home[1].rxTone)
        val rpt = parsed.zones[1].channels
        assertEquals("Made Up C", rpt[0].name)
        assertEquals("D023N", rpt[0].rxTone)
        assertEquals(2, parsed.contacts.size)
        assertEquals("N0CALL", parsed.contacts[0].call)
        assertEquals("Invented One", parsed.contacts[0].name)
        assertEquals(7654321L, parsed.contacts[1].id)
    }

    @Test fun freeRecordsAreNotChannels() {
        val img = empty()
        channelArea(img)
        val parsed = BackupImage.parse(img)
        assertTrue(parsed.zones.all { zone -> zone.channels.none { it.rxHz == null && it.name.isNotEmpty() } })
        assertEquals(3, parsed.zones.sumOf { it.channels.size })
    }

    @Test fun missingAreasAreMarkedUnknownRatherThanGuessed() {
        val parsed = BackupImage.parse(ByteArray(BackupController.BACKUP_END))
        assertFalse(parsed.hasChannels)
        assertFalse(parsed.hasContacts)
        assertTrue(parsed.zones.isEmpty())
        assertTrue(parsed.contacts.isEmpty())
    }

    @Test fun shortFileWithOnlyAHeaderIsNotParsed() {
        val img = empty(0xF80010)
        img[0xF80000] = 'W'.code.toByte()
        img[0xF80001] = 'X'.code.toByte()
        img[0xF80002] = 'C'.code.toByte()
        img[0xF80003] = '1'.code.toByte()
        assertFalse(BackupImage.parse(img).hasChannels)
    }

    @Test fun wrongMagicIsNotParsed() {
        val img = empty()
        img[0xF80000] = 'X'.code.toByte()
        assertFalse(BackupImage.parse(img).hasChannels)
    }

    private fun zone(img: ByteArray, index: Int, name: String, first: Int, count: Int) {
        val at = 0xF80000 + 16 + index * 24
        name.forEachIndexed { i, c -> img[at + i] = c.code.toByte() }
        le16(img, at + 16, first)
        le16(img, at + 18, count)
        img[at + 20] = 0
    }

    private fun record(
        img: ByteArray,
        index: Int,
        name: String,
        rx: Long,
        tx: Long = 0,
        rxTone: Int = 0,
        txTone: Int = 0,
        dcsRx: Int = -1,
        digital: Int = 0,
        color: Int = 0,
        timeslot2: Boolean = false,
        tg: Int = 0,
        flags: Int = 0,
    ) {
        val at = 0xF80000 + 3 * 4096 + index * 40
        val rxToneWord = if (dcsRx >= 0) 0x8000 or dcsRx else rxTone
        name.forEachIndexed { i, c -> img[at + i] = c.code.toByte() }
        le32(img, at + 14, rx.toInt())
        le32(img, at + 18, tx.toInt())
        le16(img, at + 22, rxToneWord)
        le16(img, at + 24, txTone)
        img[at + 26] = flags.toByte()
        img[at + 27] = digital.toByte()
        img[at + 28] = ((color and 0x0F) or if (timeslot2) 0x10 else 0).toByte()
        le32(img, at + 30, tg)
    }

    private fun contact(img: ByteArray, index: Int, id: Int, call: String, name: String) {
        val at = 0x800000 + 4096 + index * 24
        img[at] = (id and 0xFF).toByte()
        img[at + 1] = ((id ushr 8) and 0xFF).toByte()
        img[at + 2] = ((id ushr 16) and 0xFF).toByte()
        call.forEachIndexed { i, c -> img[at + 3 + i] = c.code.toByte() }
        name.forEachIndexed { i, c -> img[at + 10 + i] = c.code.toByte() }
    }

    private fun le16(img: ByteArray, at: Int, v: Int) {
        img[at] = (v and 0xFF).toByte()
        img[at + 1] = ((v ushr 8) and 0xFF).toByte()
    }

    private fun le32(img: ByteArray, at: Int, v: Int) {
        le16(img, at, v)
        le16(img, at + 2, v ushr 16)
    }
}

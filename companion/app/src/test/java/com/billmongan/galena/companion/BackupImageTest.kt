package com.billmongan.galena.companion

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * Made-up backups only. The layout is the one src/chans.h and tools/chirp/galena_dm32.py document; nothing here is a
 * real radio's bytes.
 */
class BackupImageTest {
    private fun base(): ByteArray = ByteArray(BackupController.BACKUP_END)

    private fun area(): ByteArray = ByteArray(BackupImage.CH_END - BackupImage.CH_BASE)

    private fun channelArea(img: ByteArray) {
        img[0] = 'W'.code.toByte()
        img[1] = 'X'.code.toByte()
        img[2] = 'C'.code.toByte()
        img[3] = '1'.code.toByte()
        // two zones, five records in use (informational)
        le16(img, 4, 2)
        le16(img, 6, 5)
        zone(img, 0, "Home", first = 0, count = 2)
        zone(img, 1, "Repeaters", first = 2, count = 1)
        // member list at +0x1000
        le16(img, 0x1000, 0)
        le16(img, 0x1002, 1)
        le16(img, 0x1004, 2)
        // records at +0x3000
        record(img, 0, "Made Up A", rx = 146_520_000, tx = 0, flags = 1)
        record(img, 1, "Made Up B", rx = 146_940_000, tx = 146_340_000, rxTone = 1000, txTone = 1000)
        // CHIRP's D023N: the firmware word keeps the octal number, 0o023 = 0x13.
        record(img, 2, "Made Up C", rx = 444_100_000, tx = 449_100_000, dcsRx = 0x13)
        record(img, 3, "Free-ish", rx = 0xFFFFFFFF)
        record(img, 4, "DMR One", rx = 438_800_000, tx = 438_800_000, digital = 1, color = 2, timeslot2 = true, tg = 9)
    }

    @Test fun parsesZonesAndChannelsFromAMadeUpArea() {
        val img = area().also(::channelArea)
        val parsed = BackupImage.parse(base(), img)
        assertTrue(parsed.hasChannels)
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
    }

    @Test fun freeRecordsAreNotChannels() {
        val parsed = BackupImage.parse(base(), area().also(::channelArea))
        assertEquals(3, parsed.zones.sumOf { it.channels.size })
    }

    /** Made-up records only: the group bit on and off a DMR channel, and on an FM channel. */
    @Test fun groupFlagShowsOnDigitalChannelsOnly() {
        val img = area()
        img[0] = 'W'.code.toByte(); img[1] = 'X'.code.toByte(); img[2] = 'C'.code.toByte(); img[3] = '1'.code.toByte()
        le16(img, 4, 1)
        le16(img, 6, 3)
        zone(img, 0, "DMR", first = 0, count = 3)
        le16(img, 0x1000, 0)
        le16(img, 0x1002, 1)
        le16(img, 0x1004, 2)
        record(img, 0, "Grp", rx = 438_800_000, tx = 438_800_000, digital = 1, color = 1, tg = 9, flags = 0x03)
        record(img, 1, "Priv", rx = 438_800_000, tx = 438_800_000, digital = 1, color = 1, tg = 9, flags = 0x01)
        record(img, 2, "Ana", rx = 146_520_000, tx = 0, digital = 0, flags = 0x03)
        val parsed = BackupImage.parse(base(), img)
        val ch = parsed.zones.single().channels
        assertEquals(3, ch.size)
        assertEquals("DMR", ch[0].digitalName)
        assertTrue(ch[0].groupCall)
        assertEquals("DMR", ch[1].digitalName)
        assertFalse(ch[1].groupCall)
        assertEquals(null, ch[2].digitalName)
        assertTrue(ch[2].groupCall)
        val rows = Rows(parsed.zones)
        assertEquals(5, rows.total)
        assertTrue(rows.at(1).text, rows.at(1).text.endsWith("group call"))
        assertTrue(rows.at(2).text, rows.at(2).text.endsWith("private call"))
        assertFalse(rows.at(3).text, rows.at(3).text.contains("call"))
    }

    @Test fun noAreaMeansUnknownRatherThanGuessed() {
        val parsed = BackupImage.parse(base(), null)
        assertFalse(parsed.hasChannels)
        assertTrue(parsed.zones.isEmpty())
    }

    @Test fun shortAreaOrWrongMagicIsNotParsed() {
        val short = area().copyOf(0x10)
        short[0] = 'W'.code.toByte(); short[1] = 'X'.code.toByte(); short[2] = 'C'.code.toByte(); short[3] = '1'.code.toByte()
        assertFalse(BackupImage.parse(base(), short).hasChannels)
        val wrong = area().also(::channelArea)
        wrong[0] = 'X'.code.toByte()
        assertFalse(BackupImage.parse(base(), wrong).hasChannels)
    }

    /** A damaged member list must not read past the 4096 entries as channel records. */
    @Test fun membersPastTheTableAreSkipped() {
        val img = area().also(::channelArea)
        zone(img, 0, "Broken", first = 4095, count = 8)
        val parsed = BackupImage.parse(base(), img)
        val broken = parsed.zones.first { it.name == "Broken" }
        assertTrue("got ${broken.channels.size}", broken.channels.size <= 2)
    }

    /** The largest area the format allows: 4000 records, every one named. */
    @Test fun theFormatMaximumParses() {
        val img = area()
        img[0] = 'W'.code.toByte(); img[1] = 'X'.code.toByte(); img[2] = 'C'.code.toByte(); img[3] = '1'.code.toByte()
        le16(img, 4, 1)
        le16(img, 6, 4000)
        zone(img, 0, "All", first = 0, count = 64)
        for (i in 0 until 64) le16(img, 0x1000 + i * 2, i)
        for (i in 0 until 4000) record(img, i, "CH$i", rx = 146_000_000L + i)
        val parsed = BackupImage.parse(base(), img)
        assertEquals(64, parsed.zones[0].channels.size)
    }

    /** 1.7: byte 28 bit 7 on a digital record means bytes 22-25 are mode settings, not tones. */
    @Test fun aDigitalRecordWithTheSettingsMarkerHidesItsTones() {
        val img = area()
        img[0] = 'W'.code.toByte(); img[1] = 'X'.code.toByte(); img[2] = 'C'.code.toByte(); img[3] = '1'.code.toByte()
        le16(img, 4, 1)
        le16(img, 6, 1)
        zone(img, 0, "DG", first = 0, count = 1)
        le16(img, 0x1000, 0)
        record(img, 0, "DG-17", rx = 438_800_000, tx = 438_800_000, digital = 1, color = 5, timeslot2 = true, tg = 9, settings = true)
        val ch = BackupImage.parse(base(), img).zones.single().channels.single()
        assertNull(ch.rxTone)
        assertNull(ch.txTone)
        assertEquals("DMR", ch.digitalName)
    }

    /** A digital record whose byte 28 is FF is an old record: bytes 22-25 are still tones. */
    @Test fun aDigitalRecordWithFFByte28KeepsItsTones() {
        val img = area()
        img[0] = 'W'.code.toByte(); img[1] = 'X'.code.toByte(); img[2] = 'C'.code.toByte(); img[3] = '1'.code.toByte()
        le16(img, 4, 1)
        le16(img, 6, 1)
        zone(img, 0, "LEG", first = 0, count = 1)
        le16(img, 0x1000, 0)
        record(img, 0, "LEG", rx = 438_800_000, tx = 438_800_000, rxTone = 885, digital = 1, ff28 = true)
        val ch = BackupImage.parse(base(), img).zones.single().channels.single()
        assertEquals("88.5 Hz", ch.rxTone)
    }

    /** The radio uses mode 5 for dPMR. */
    @Test fun digitalFiveIsDpmr() {
        val img = area()
        img[0] = 'W'.code.toByte(); img[1] = 'X'.code.toByte(); img[2] = 'C'.code.toByte(); img[3] = '1'.code.toByte()
        le16(img, 4, 1)
        le16(img, 6, 1)
        zone(img, 0, "DPMR", first = 0, count = 1)
        le16(img, 0x1000, 0)
        record(img, 0, "DPMR", rx = 438_800_000, tx = 438_800_000, digital = 5, settings = true)
        assertEquals("dPMR", BackupImage.parse(base(), img).zones.single().channels.single().digitalName)
        record(img, 0, "DPMR", rx = 438_800_000, tx = 438_800_000, digital = 5)
        assertEquals("dPMR", BackupImage.parse(base(), img).zones.single().channels.single().digitalName)
        record(img, 0, "UNKNOWN", rx = 438_800_000, tx = 438_800_000, digital = 9, settings = true)
        assertEquals("872.1 Hz", BackupImage.parse(base(), img).zones.single().channels.single().rxTone)
    }

    private fun zone(img: ByteArray, index: Int, name: String, first: Int, count: Int) {
        val at = 16 + index * 24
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
        settings: Boolean = false,
        ff28: Boolean = false,
    ) {
        val at = 3 * 4096 + index * 40
        val rxToneWord = if (dcsRx >= 0) 0x8000 or dcsRx else rxTone
        name.forEachIndexed { i, c -> img[at + i] = c.code.toByte() }
        le32(img, at + 14, rx.toInt())
        le32(img, at + 18, tx.toInt())
        le16(img, at + 22, rxToneWord)
        le16(img, at + 24, txTone)
        img[at + 26] = flags.toByte()
        img[at + 27] = digital.toByte()
        val b28 = when {
            ff28 -> 0xFF
            settings -> (color and 0x0F) or (if (timeslot2) 0x10 else 0) or 0x80
            else -> (color and 0x0F) or (if (timeslot2) 0x10 else 0)
        }
        img[at + 28] = b28.toByte()
        if (settings) { le16(img, at + 22, 0x2211); le16(img, at + 24, 0x4433) }
        le32(img, at + 30, tg)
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

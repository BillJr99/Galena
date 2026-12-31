package com.billmongan.galena.companion

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test

/** Writes a little-endian u16 into [b] at [at]. */
private fun put16(b: ByteArray, at: Int, v: Int) {
    b[at] = (v and 0xFF).toByte()
    b[at + 1] = (v shr 8 and 0xFF).toByte()
}

/** Writes a little-endian 32-bit value into [b] at [at]. */
private fun put32(b: ByteArray, at: Int, v: Long) {
    for (i in 0..3) b[at + i] = (v shr (8 * i) and 0xFF).toByte()
}

/** Writes [s] as ASCII at [at], leaving the rest of the field zero. */
private fun putText(b: ByteArray, at: Int, s: String) {
    s.toByteArray(Charsets.US_ASCII).copyInto(b, at)
}

class RadioReadoutTest {
    // ---- 'I': identity (src/port.c) ----

    @Test fun identityCarriesTheLabelAndTheLayout() {
        val b = ByteArray(IDENTITY_BYTES)
        putText(b, 0, "WAVEX DM-32 1.6")
        put16(b, 24, SETTINGS_BYTES)
        b[26] = 5
        put32(b, 28, 0x11223344L)
        b[32] = 1
        val i = parseIdentity(b)
        assertEquals("WAVEX DM-32 1.6", i.who)
        assertEquals("1.6", i.version)
        assertEquals(2120, i.settingsBytes)
        assertEquals(5, i.layout)
        assertEquals(0x11223344L, i.flashId)
        assertEquals(1, i.portMode)
    }

    // ---- 'S': status (src/port.c) ----

    @Test fun statusCarriesTheLiveFields() {
        val b = ByteArray(STATUS_BYTES)
        put32(b, 0, 446_006_250L)
        b[4] = 1
        b[5] = (1 or 8).toByte() // rx and am
        b[6] = 7
        put16(b, 7, -60)
        put32(b, 9, 3100L)
        put32(b, 13, 9L)
        putText(b, 17, "Parrot")
        putText(b, 33, "N0CALL")
        put16(b, 40, 7800)
        b[42] = 88
        b[43] = 3
        b[44] = 9
        put32(b, 45, 4_000_000L)
        put32(b, 49, -7_500_000L)
        b[53] = 3
        b[54] = 1
        put32(b, 55, 446_006_250L)
        b[59] = 2
        val s = parseStatus(b)
        assertEquals(446_006_250L, s.hz)
        assertEquals(1, s.mode)
        assertTrue(s.rx)
        assertFalse(s.tx)
        assertTrue(s.am)
        assertEquals(7, s.level)
        assertEquals(-60, s.dbm)
        assertEquals(3100L, s.sourceId)
        assertEquals(9L, s.talkGroup)
        assertEquals("Parrot", s.name)
        assertEquals("N0CALL", s.call)
        assertEquals(7800, s.batteryMv)
        assertEquals(88, s.batteryPct)
        assertEquals(3, s.gpsFix)
        assertEquals(9, s.gpsUsed)
        assertEquals(40.0, s.lat!!, 0.0)
        assertEquals(-75.0, s.lon!!, 0.0)
        assertEquals(3, s.squelch)
        assertTrue(s.wide)
        assertEquals(446_006_250L, s.txHz)
        assertEquals(2, s.newTexts)
    }

    /** No fix yet: the firmware's no-position word, and the zero the GPS leaves before its first fix. */
    @Test fun statusShowsNoFixWhenTheRadioHasNone() {
        val none = ByteArray(STATUS_BYTES)
        put32(none, 45, 0x7FFFFFFFL)
        put32(none, 49, 0x7FFFFFFFL)
        assertNull(parseStatus(none).lat)
        assertNull(parseStatus(none).lon)
        // A radio that never had a fix reports 0, 0 (`src/gps.h`); that is not a position in the Gulf of Guinea.
        val zero = ByteArray(STATUS_BYTES)
        val s = parseStatus(zero)
        assertEquals(0, s.gpsFix)
        assertNull(s.lat)
        assertNull(s.lon)
    }

    // ---- 'N': what the radio holds (src/port.c) ----

    @Test fun holdsCarriesTheCountsAndTheBitmask() {
        val b = ByteArray(HOLDS_BYTES)
        put32(b, 0, 1200L)
        put32(b, 4, 48L)
        b[8] = 32
        b[9] = 1
        b[10] = 1
        b[11] = 4
        b[12] = 1
        b[13] = 7
        val h = parseHolds(b)
        assertEquals(1200L, h.idRecords)
        assertEquals(48L, h.repeaters)
        assertEquals(32, h.satellites)
        assertEquals(1, h.satellitesFromWeb)
        assertTrue(h.bootPicture)
        assertEquals(4, h.channelZones)
        assertEquals(1, h.knowsHly)
        assertTrue(h.readsAreas)
        assertTrue(h.readsZones)
        assertTrue(h.readsCrcs)
    }

    @Test fun holdsSaysWhenTheRadioKnowsNoneOfTheReadCommands() {
        val h = parseHolds(ByteArray(HOLDS_BYTES))
        assertFalse(h.readsAreas)
        assertFalse(h.readsZones)
        assertFalse(h.readsCrcs)
    }

    // ---- 'k': zones (src/pcread.c) ----

    @Test fun zonesCarryTheirKindCountAndFlags() {
        val b = ByteArray(3 + 22 * 2)
        b[0] = 5; b[1] = 2; b[2] = 2
        b[3] = 3; b[4] = 3; put16(b, 5, 12); putText(b, 7, "Local")
        b[25] = 1; b[26] = 1; put16(b, 27, 64); putText(b, 29, "Memories")
        val p = parseZones(b)
        assertEquals(5, p.total)
        assertEquals(2, p.first)
        assertEquals(2, p.zones.size)
        assertEquals(2, p.zones[0].number)
        assertEquals(3, p.zones[0].kind)
        assertEquals("yours", p.zones[0].kindName)
        assertTrue(p.zones[0].shown)
        assertTrue(p.zones[0].ticked)
        assertEquals(12, p.zones[0].channelCount)
        assertEquals("Local", p.zones[0].name)
        assertEquals(3, p.zones[1].number)
        assertEquals("Memories", p.zones[1].name)
        assertFalse(p.zones[1].ticked)
    }

    /** A `k` answer whose count does not match its bytes is named, not read past the end. */
    @Test fun aShortZonesAnswerFailsTheScreenByName() {
        val e = assertThrows(RadioReadException::class.java) { parseZones(byteArrayOf(5, 0, 2, 3, 3)) }
        assertEquals("Zones", e.screen)
    }

    // ---- 'c': a zone's channels (src/pcread.c, src/chans.h) ----

    @Test fun channelsCarryTheirModeTonesAndTalkGroup() {
        val b = ByteArray(4 + 40 * 2)
        b[0] = 3; put16(b, 1, 0); b[3] = 2
        // record 0: a DMR channel, wide and a group call, mid power, CC 3 TS 2, talk group 9
        putText(b, 4, "Parrot")
        put32(b, 4 + 14, 446_006_250L)
        put32(b, 4 + 18, 446_006_250L)
        b[4 + 26] = (1 or 2 or (2 shl 4)).toByte()
        b[4 + 27] = 1
        b[4 + 28] = (3 or 0x10).toByte()
        b[4 + 29] = 5
        put32(b, 4 + 30, 9L)
        b[4 + 34] = 1
        // record 1: an FM simplex channel, receive only, CTCSS 12.3 in
        putText(b, 44, "Simplex")
        put32(b, 44 + 14, 145_500_000L)
        put32(b, 44 + 18, 0L)
        put16(b, 44 + 22, 123)
        b[44 + 27] = 0
        b[44 + 28] = 0
        put32(b, 44 + 30, 0xFFFFFFFFL)
        val p = parseChannels(b)
        assertEquals(3, p.zone)
        assertEquals(2, p.channels.size)
        val dmr = p.channels[0]
        assertEquals(0, dmr.index)
        assertEquals("Parrot", dmr.name)
        assertEquals(446_006_250L, dmr.rxHz)
        assertEquals(446_006_250L, dmr.txHz)
        assertEquals("DMR", dmr.digitalName)
        assertEquals("DMR", dmr.mode)
        assertEquals(3, dmr.colorCode)
        assertEquals(2, dmr.timeslot)
        assertEquals(9L, dmr.talkGroup)
        assertEquals(1, dmr.receiveGroup)
        assertEquals(2, dmr.power)
        assertTrue(dmr.wide)
        assertTrue(dmr.groupCall)
        val fm = p.channels[1]
        assertEquals(1, fm.index)
        assertEquals("Simplex", fm.name)
        assertNull(fm.txHz)
        assertNull(fm.digitalName)
        assertEquals("FM", fm.mode)
        assertEquals("12.3", fm.rxToneText)
        assertNull(fm.txToneText)
        assertNull(fm.talkGroup)
    }

    /** A record whose transmit is all ones is receive only, as `chans_decode` reads it. */
    @Test fun anAllOnesTransmitIsReceiveOnly() {
        val b = ByteArray(4 + 40)
        b[3] = 1
        put32(b, 4 + 14, 145_500_000L)
        put32(b, 4 + 18, 0xFFFFFFFFL)
        val c = parseChannels(b).channels[0]
        assertNull(c.txHz)
    }

    /** 1.7: byte 28 bit 7 on a digital record means bytes 22-25 are mode settings, not tones. */
    @Test fun aDigitalRecordWithTheSettingsMarkerHidesItsTones() {
        val b = ByteArray(4 + 40)
        b[3] = 1
        putText(b, 4, "DG-17")
        put32(b, 4 + 14, 438_800_000L)
        put32(b, 4 + 18, 438_800_000L)
        put16(b, 4 + 22, 0x2211)          // a setting, not a tone
        put16(b, 4 + 24, 0x4433)
        b[4 + 27] = 1                      // DMR
        b[4 + 28] = 0x95.toByte()          // cc 5, slot 2, bit 7 set
        b[4 + 35] = 'X'.code.toByte()      // the cable answer's name tail
        b[4 + 36] = 'Y'.code.toByte()
        val c = parseChannels(b).channels[0]
        assertNull(c.rxToneText)
        assertNull(c.txToneText)
        assertEquals("DG-17XY", c.name)
        assertEquals("DMR", c.digitalName)
    }

    /** A digital record whose byte 28 is FF is an old record: bytes 22-25 are still tones. */
    @Test fun aDigitalRecordWithFFByte28KeepsItsTones() {
        val b = ByteArray(4 + 40)
        b[3] = 1
        putText(b, 4, "LEG")
        put32(b, 4 + 14, 438_800_000L)
        put32(b, 4 + 18, 438_800_000L)
        put16(b, 4 + 22, 885)
        b[4 + 27] = 1
        b[4 + 28] = 0xFF.toByte()
        val c = parseChannels(b).channels[0]
        assertEquals("88.5", c.rxToneText)
    }

    /** The radio uses mode 5 for dPMR. */
    @Test fun digitalFiveIsDpmr() {
        val b = ByteArray(4 + 40)
        b[3] = 1
        put32(b, 4 + 14, 438_800_000L)
        b[4 + 27] = 5
        b[4 + 28] = 0x95.toByte()
        assertEquals("dPMR", parseChannels(b).channels[0].digitalName)
        b[4 + 28] = 0
        assertEquals("dPMR", parseChannels(b).channels[0].digitalName)
        b[4 + 27] = 9
        b[4 + 28] = 0x80.toByte()
        put16(b, 4 + 22, 885)
        assertEquals("88.5", parseChannels(b).channels[0].rxToneText)
    }

    // ---- 'L' and 'r': a raw 1 KB part ----

    @Test fun aReadPartKeepsItsBytesAndSaysWhereTheyCameFrom() {
        val bytes = ByteArray(PART_BYTES) { (it % 256).toByte() }
        val p = parsePart("Channels back", "Channels back", 7, 2, bytes)
        assertEquals(7, p.sector)
        assertEquals(2, p.part)
        assertEquals(PART_BYTES, p.bytes.size)
        assertEquals(bytes.toList(), p.bytes.toList())
    }

    // ---- 'h': channel-area sector CRCs (src/pcread.c) ----

    @Test fun sectorCrcsCarryOneCrcPerSector() {
        val b = ByteArray(CRCS_BYTES)
        b[1] = 48
        put32(b, 2, 0xDEADBEEFL)
        put32(b, 2 + 4 * 47, 0x00000001L)
        val c = parseSectorCrcs(0, b)
        assertEquals(0, c.area)
        assertEquals(48, c.count)
        assertEquals(48, c.crcs.size)
        assertEquals(0xDEADBEEFL, c.crcs[0])
        assertEquals(1L, c.crcs[47])
    }

    @Test fun aShortSectorCrcAnswerFailsTheScreenByName() {
        val b = ByteArray(2)
        b[1] = 48
        val e = assertThrows(RadioReadException::class.java) { parseSectorCrcs(0, b) }
        assertEquals("Sector CRCs", e.screen)
    }

    // ---- 'R': the settings block, masked ----

    @Test fun settingsMaskTheKeysIdsAndPinAndSayWhichOffsets() {
        val base = 1830
        val raw = ByteArray(18) { 0x5A }
        putText(raw, 1832 - base, "N0CALL")
        val block = SettingsBlock(base, raw)
        assertEquals(listOf("1832..1841 (callsign)", "1842..1842 (APRS SSID)", "1844..1847 (DMR ID)"), block.withheld)
        // 1830, 1831 and 1843 are not sensitive; 1832..1842 and 1844..1847 are masked (the rest, 1846..1847, is a second row).
        val expected = "0726: " + (listOf("5A", "5A") + List(11) { "--" } + listOf("5A") + List(2) { "--" }).joinToString(" ")
        assertEquals(expected, block.lines.first())
        assertFalse("the callsign reached the screen", block.lines.first().contains("4E 30 43 41 4C 4C"))
    }

    @Test fun aSettingsSliceOutsideTheSensitiveRangesShowsEverything() {
        val block = SettingsBlock(0, ByteArray(16) { (it + 1).toByte() })
        assertTrue(block.withheld.isEmpty())
        assertEquals("0000: 01 02 03 04 05 06 07 08 09 0A 0B 0C 0D 0E 0F 10", block.lines.single())
    }

    @Test fun theSensitiveOffsetsAreTheOnesTheFirmwareCopies() {
        assertTrue(isSensitiveSetting(1832))
        assertTrue(isSensitiveSetting(1841))
        assertFalse(isSensitiveSetting(1831))
        assertFalse(isSensitiveSetting(1843))
        assertTrue(isSensitiveSetting(1925))
        assertTrue(isSensitiveSetting(1962))
        assertTrue(isSensitiveSetting(2061))
        assertTrue(isSensitiveSetting(2065))
        assertFalse(isSensitiveSetting(2066))
    }

    // ---- states the first 72 tests did not reach ----

    @Test fun aShortIdentityAnswerIsNamed() {
        val e = assertThrows(RadioReadException::class.java) { parseIdentity(ByteArray(32)) }
        assertEquals("Identity", e.screen)
        assertEquals("Identity answer was 32 bytes, expected 40", e.message)
    }

    /** The parser's minimum is the wire length itself, so a 33-byte `I` answer is refused by name. */
    @Test fun anIdentityAnswerOneByteShortOfWireLengthIsRefused() {
        val e = assertThrows(RadioReadException::class.java) { parseIdentity(ByteArray(IDENTITY_BYTES - 1)) }
        assertEquals("Identity answer was 39 bytes, expected 40", e.message)
    }

    @Test fun aShortStatusAnswerIsNamed() {
        val e = assertThrows(RadioReadException::class.java) { parseStatus(ByteArray(63)) }
        assertEquals("Status", e.screen)
        assertEquals("Status answer was 63 bytes, expected 64", e.message)
    }

    @Test fun aShortHoldsAnswerIsNamed() {
        val e = assertThrows(RadioReadException::class.java) { parseHolds(ByteArray(15)) }
        assertEquals("What the radio holds", e.screen)
        assertEquals("What the radio holds answer was 15 bytes, expected 16", e.message)
    }

    @Test fun aTwoByteZonesAnswerIsNamed() {
        val e = assertThrows(RadioReadException::class.java) { parseZones(byteArrayOf(5, 0)) }
        assertEquals("Zones", e.screen)
        assertEquals("Zones answer was 2 bytes, expected 3", e.message)
    }

    @Test fun aThreeByteZoneChannelsAnswerIsNamed() {
        val e = assertThrows(RadioReadException::class.java) { parseChannels(byteArrayOf(1, 0, 0)) }
        assertEquals("Zone channels", e.screen)
        assertEquals("Zone channels answer was 3 bytes, expected 4", e.message)
    }

    /** A `c` answer whose count does not match its bytes is named, not read past the end. */
    @Test fun aZoneChannelsCountThatDoesNotFitItsBytesIsNamed() {
        val e = assertThrows(RadioReadException::class.java) {
            parseChannels(byteArrayOf(1, 0, 0, 2) + ByteArray(40))
        }
        assertEquals("Zone channels", e.screen)
        assertEquals("Zone channels answer was 44 bytes, expected 84", e.message)
    }

    @Test fun aShortReadPartIsNamed() {
        val e = assertThrows(RadioReadException::class.java) {
            parsePart("Area readback", "Area readback", 0, 0, ByteArray(PART_BYTES - 1))
        }
        assertEquals("Area readback", e.screen)
        assertEquals("Area readback answer was 1023 bytes, expected 1024", e.message)
    }

    @Test fun sectorCrcsRefuseAZeroOrTooLargeCount() {
        val zero = assertThrows(RadioReadException::class.java) { parseSectorCrcs(0, byteArrayOf(0, 0)) }
        assertEquals("Sector CRCs said 0 sectors, expected 1..48", zero.message)
        val tooMany = assertThrows(RadioReadException::class.java) {
            parseSectorCrcs(0, byteArrayOf(0, 49) + ByteArray(4 * 49))
        }
        assertEquals("Sector CRCs said 49 sectors, expected 1..48", tooMany.message)
    }

    /** A slice that starts inside one range and ends inside another masks only the overlap. */
    @Test fun aSliceEndingInsideASensitiveRangeMasksOnlyTheOverlap() {
        val block = SettingsBlock(1838, ByteArray(8) { 0x5A })
        assertEquals(
            listOf("1838..1841 (callsign)", "1842..1842 (APRS SSID)", "1844..1845 (DMR ID)"),
            block.withheld,
        )
        assertEquals("072E: -- -- -- -- -- 5A -- --", block.lines.single())
    }

    /** The privacy-key range crosses three rows, so masking must hold on every one of them. */
    @Test fun thePrivacyKeysAreMaskedAcrossEveryRowTheyCross() {
        val block = SettingsBlock(1920, ByteArray(48) { 0x5A })
        assertEquals(listOf("1925..1962 (privacy keys)"), block.withheld)
        assertEquals(
            listOf(
                "0780: 5A 5A 5A 5A 5A -- -- -- -- -- -- -- -- -- -- --",
                "0790: -- -- -- -- -- -- -- -- -- -- -- -- -- -- -- --",
                "07A0: -- -- -- -- -- -- -- -- -- -- -- 5A 5A 5A 5A 5A",
            ),
            block.lines,
        )
    }
}

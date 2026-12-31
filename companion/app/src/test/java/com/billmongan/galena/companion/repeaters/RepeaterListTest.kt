package com.billmongan.galena.companion.repeaters

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

/** The repeater list: a CHIRP or RepeaterBook CSV, kept on the phone, nearest first. Made-up rows only. */
class RepeaterListTest {
    @get:Rule val folder = TemporaryFolder()

    private val chirp = """
        Location,Name,Frequency,Duplex,Offset,Tone,rToneFreq,cToneFreq,Mode,Comment
        1,Made Up A,145.270000,+,0.600000,Tone,100.0,100.0,FM,A made up repeater
        2,Made Up B,445.000000,-,5.000000,,,88.5,NFM,
        3,Far Away,460.000000,+,0.600000,,,88.5,FM,
    """.trimIndent()

    private fun store() = RepeaterStore(folder.newFile("galena-repeaters.json"))

    @Test fun aChirpCsvListsEveryRowWithItsFields() {
        val result = RepeaterCsv.parse(chirp)
        assertEquals(2, result.keptCount)
        assertEquals(1, result.skippedCount)
        val first = result.kept[0]
        assertEquals("Made Up A", first.name)
        assertEquals(145_270_000L, first.rxHz)
        assertEquals(145_870_000L, first.txHz)
        assertEquals("FM", first.mode)
        assertEquals("100.0", first.tone)
        assertEquals("A made up repeater", first.comment)
        assertEquals(null, first.latitude)
    }

    @Test fun aRepeaterBookCsvIsRead() {
        val text = """
            Callsign,City,Frequency,TX Frequency,RX Tone,TX Tone,Mode,Latitude,Longitude
            W1ABC,Made Up City,145.270,144.670,100.0,none,FM,40.000000,-75.000000
        """.trimIndent()
        val result = RepeaterCsv.parse(text)
        assertEquals(1, result.keptCount)
        val r = result.kept[0]
        assertEquals("W1ABC", r.name)
        assertEquals(145_270_000L, r.rxHz)
        assertEquals(144_670_000L, r.txHz)
        assertEquals("100.0", r.tone)
        assertEquals(40.0, r.latitude!!, 1e-9)
        assertEquals(-75.0, r.longitude!!, 1e-9)
    }

    @Test fun theListIsNearestFirstAndRowsWithoutAPositionFollow() {
        val text = """
            Location,Name,Frequency,Duplex,Offset,Mode,Latitude,Longitude
            1,Near,145.270000,+,0.600000,FM,40.010000,-75.000000
            2,Far,145.300000,+,0.600000,FM,41.000000,-75.000000
            3,Nowhere,145.330000,+,0.600000,FM,,
        """.trimIndent()
        val result = RepeaterCsv.parse(text)
        val near = result.kept.nearest(40.0, -75.0)
        assertEquals(listOf("Near", "Far", "Nowhere"), near.map { it.name })
        assertTrue(near[0].latitude != null)
        assertTrue(near[2].latitude == null)
    }

    @Test fun aSecondImportReplacesTheFirstNeverDuplicates() {
        val s = store()
        val first = s.import(chirp)
        assertEquals(2, first.keptCount)
        assertEquals(2, s.repeaters.size)
        val second = s.import("Location,Name,Frequency,Duplex,Offset,Mode\n1,Only,145.270000,+,0.600000,FM")
        assertEquals(1, second.keptCount)
        assertEquals(listOf("Only"), s.repeaters.map { it.name })
    }

    @Test fun aBadFileChangesNothingAndSaysWhy() {
        val s = store()
        s.import(chirp)
        val before = s.repeaters
        val error = runCatching { s.import("Location,Name,Frequency\n1,No Duplex,145.270000") }.exceptionOrNull()
        assertTrue(error != null)
        assertTrue(error!!.message!!.contains("CHIRP or RepeaterBook"))
        assertEquals(before, s.repeaters)
    }

    @Test fun aRowOutsideTheBandsIsSkippedAndCounted() {
        val text = """
            Location,Name,Frequency,Duplex,Offset,Mode
            1,In Band,145.270000,+,0.600000,FM
            2,Airband,130.000000,+,0.600000,FM
        """.trimIndent()
        val result = RepeaterCsv.parse(text)
        assertEquals(1, result.keptCount)
        assertEquals(1, result.skippedCount)
        assertTrue(result.skipped[0].contains("Airband"))
    }
}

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
        val error = runCatching { s.import("Location,Name\n1,No Duplex") }.exceptionOrNull()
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

    @Test fun thePagesOwnRepeaterBookFixtureIsRead() {
        val text = "Name,Frequency,County,State,Callsign,FM Analog,Tone,Longitude,Latitude\n" +
            "Test,146.520,Test,PA,W1AW,Yes,,,-75.0,40.0\n"
        val result = RepeaterCsv.parse(text)
        assertEquals(1, result.keptCount)
        val r = result.kept[0]
        assertEquals("W1AW", r.name)
        assertEquals(146_520_000L, r.rxHz)
        assertEquals(146_520_000L, r.txHz)
        assertEquals("FM", r.mode)
        // The page's own fixture carries one more field than its header: Longitude reads empty, so no position.
        assertEquals(null, r.latitude)
        assertEquals(null, r.longitude)
    }

    @Test fun aLowercaseRepeaterBookHeaderIsRead() {
        val text = "frequency,tx frequency,rx tone,tx tone,mode,latitude,longitude\n" +
            "145.270,144.670,100.0,none,FM,40.000000,-75.000000\n"
        val result = RepeaterCsv.parse(text)
        assertEquals(1, result.keptCount)
        val r = result.kept[0]
        assertEquals(145_270_000L, r.rxHz)
        assertEquals(144_670_000L, r.txHz)
        assertEquals("100.0", r.tone)
        assertEquals(40.0, r.latitude!!, 1e-9)
        assertEquals(-75.0, r.longitude!!, 1e-9)
    }

    @Test fun aFileWithNoUsableRowIsRefusedAndChangesNothing() {
        val s = store()
        s.import(chirp)
        val before = s.repeaters
        val error = runCatching { s.import("frequency,tx frequency,mode\nnot a number,144.670,FM\n") }.exceptionOrNull()
        assertTrue(error != null)
        assertTrue(error!!.message!!.contains("no usable repeater rows"))
        assertEquals(before, s.repeaters)
    }

    @Test fun aRowWithAnOutOfRangePositionIsKeptButHasNone() {
        val text = "frequency,tx frequency,latitude,longitude\n145.270,144.670,91,999\n"
        val result = RepeaterCsv.parse(text)
        assertEquals(1, result.keptCount)
        assertEquals(null, result.kept[0].latitude)
        assertEquals(null, result.kept[0].longitude)
    }

    @Test fun aRowWithANonFinitePositionIsKeptButHasNone() {
        val text = "frequency,tx frequency,latitude,longitude\n145.270,144.670,NaN,Infinity\n"
        val result = RepeaterCsv.parse(text)
        assertEquals(1, result.keptCount)
        assertEquals(null, result.kept[0].latitude)
        assertEquals(null, result.kept[0].longitude)
    }

    @Test fun aBadTypedPositionIsRefused() {
        assertEquals(null, positionOf("91", "-75"))
        assertEquals(null, positionOf("40", "999"))
        assertEquals(null, positionOf("NaN", "-75"))
        assertEquals(null, positionOf("forty", "-75"))
        assertEquals(null, positionOf("", ""))
        assertEquals(40.0 to -75.0, positionOf("40.0", "-75.0"))
    }

    @Test fun aCrossRowShowsItsTone() {
        val text = "Location,Name,Frequency,Duplex,Offset,Tone,rToneFreq,cToneFreq,CrossMode,Mode\n" +
            "1,Cross,145.270000,+,0.600000,Cross,100.0,100.0,Tone->Tone,FM\n"
        val result = RepeaterCsv.parse(text)
        assertEquals(1, result.keptCount)
        assertEquals("100.0", result.kept[0].tone)
    }

    @Test fun rowsWithTheSameNameAndPositionAreOrderedByReceiveFrequency() {
        val text = "Callsign,Frequency,TX Frequency,Latitude,Longitude\n" +
            "W1ABC,145.300,144.700,40.000000,-75.000000\n" +
            "W1ABC,145.270,144.670,40.000000,-75.000000\n"
        val result = RepeaterCsv.parse(text)
        val near = result.kept.nearest(40.0, -75.0)
        assertEquals(listOf(145_270_000L, 145_300_000L), near.map { it.rxHz })
    }
}

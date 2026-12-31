package com.billmongan.galena.companion.log

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * The ADIF interchange: an export read back is the same log, a length counts UTF-8 bytes rather than characters, a
 * field the app does not use survives, a damaged record is named and skipped, and a duplicate is counted.
 */
class AdifTest {

    private fun contact(
        id: String = "l1",
        timeUtc: String = "2026-01-02 03:04",
        call: String = "N0CALL",
        band: String = "2 m",
        mode: String = "FM",
        sentReport: String = "59",
        receivedReport: String = "59",
        name: String = "",
        note: String = "",
        extra: List<Pair<String, String>> = emptyList(),
    ) = Contact(id, timeUtc, call, band, mode, sentReport, receivedReport, name, note, extra = extra)

    @Test
    fun exportThenImportRoundTrips() {
        val contacts = listOf(
            contact(),
            contact(id = "l2", call = "N1CALL", mode = "SSB", sentReport = "57", note = "a note"),
        )
        val read = readAdif(writeAdif(contacts))
        assertTrue("wanted no damaged records, got ${read.skipped}", read.skipped.isEmpty())
        assertEquals(0, read.duplicates)
        assertEquals(contacts, read.contacts)
    }

    @Test
    fun aNonAsciiNameCountsBytesNotCharacters() {
        val name = "Café"
        assertEquals(4, name.length)
        assertEquals(5, name.toByteArray(Charsets.UTF_8).size)
        val out = writeAdif(listOf(contact(name = name)))
        assertTrue("wanted <name:5>Café in\n$out", out.contains("<name:5>Café"))
        assertEquals(name, readAdif(out).contacts.single().name)
    }

    @Test
    fun unknownFieldsSurviveImportThenExport() {
        val extra = listOf("gridsquare" to "AB12cd", "myfield" to "xyz")
        val text = writeAdif(listOf(contact().copy(extra = extra)))
        val read = readAdif(text)
        assertTrue(read.skipped.isEmpty())
        assertEquals(extra, read.contacts.single().extra)
        val again = writeAdif(read.contacts)
        assertTrue("wanted the unknown field back in\n$again", again.contains("<gridsquare:6>AB12cd"))
        assertTrue(again.contains("<myfield:3>xyz"))
        assertEquals(extra, readAdif(again).contacts.single().extra)
    }

    @Test
    fun aDamagedRecordIsReportedByNumberAndSkipped() {
        val good = "<call:6>N0CALL<band:3>2 m<mode:2>FM<eor>\n"
        val bad = "<call:six>N0CALL<eor>\n"
        val goodAgain = "<call:6>N2CALL<band:3>2 m<mode:2>FM<eor>\n"
        val read = readAdif(good + bad + goodAgain)
        assertEquals(1, read.skipped.size)
        assertTrue(read.skipped.single(), read.skipped.single().startsWith("record 2:"))
        assertEquals(listOf("N0CALL", "N2CALL"), read.contacts.map { it.call })
    }

    @Test
    fun aTruncatedRecordIsDamaged() {
        val read = readAdif("<call:6>N0CALL<name:9>abc")
        assertEquals(1, read.skipped.size)
        assertTrue(read.skipped.single(), read.skipped.single().startsWith("record 1:"))
        assertTrue(read.contacts.isEmpty())
    }

    @Test
    fun aRecordWithNoCallIsDamaged() {
        val read = readAdif("<qso_date:8>20261225<time_on:4>0304<eor>\n")
        assertEquals(listOf("record 1: no call sign"), read.skipped)
        assertTrue(read.contacts.isEmpty())
    }

    @Test
    fun duplicatesAreSkippedAndCounted() {
        val a = contact(call = "N0CALL")
        val b = contact(call = "n0call") // same call, band, mode and minute, only the case differs
        val c = contact(call = "N1CALL")
        val read = readAdif(writeAdif(listOf(a, b, c)))
        assertTrue(read.skipped.isEmpty())
        assertEquals(listOf("N0CALL", "N1CALL"), read.contacts.map { it.call })
        assertEquals(1, read.duplicates)
    }

    @Test
    fun anEmptyFileHasNoContacts() {
        val read = readAdif("")
        assertTrue(read.contacts.isEmpty())
        assertTrue(read.skipped.isEmpty())
        assertEquals(0, read.duplicates)
    }
}

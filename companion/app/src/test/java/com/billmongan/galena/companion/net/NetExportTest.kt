package com.billmongan.galena.companion.net

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

/** Exporting a net as text and CSV, and handing chosen check-ins to the contact log. */
class NetExportTest {

    private fun tmp(name: String) = File.createTempFile(name, ".json").apply { deleteOnExit() }

    private fun net(): NetStore {
        val store = NetStore(
            tmp("export"),
            Net(name = "Club net", frequency = "146.52", startedUtc = "2026-12-26 19:00"),
        )
        store.checkIn(NetCheckIn(call = "N0AAA", name = "Ann", location = "Home", timeUtc = "2026-12-26 19:01"))
        store.checkIn(
            NetCheckIn(call = "N0BBB", name = "Bo, b", location = "Town", traffic = true, note = "two\npages", timeUtc = "2026-12-26 19:01"),
        )
        return store
    }

    @Test fun textExportCarriesTheNetAndEveryCheckIn() {
        val out = net().toText()
        assertTrue(out.contains("Club net"))
        assertTrue(out.contains("146.52"))
        assertTrue(out.contains("1 N0AAA Ann Home 2026-12-26 19:01"))
        // The status is printed between the time and the traffic note.
        assertTrue("second line with its status and traffic:\n$out", out.contains("2 N0BBB Bo, b Town 2026-12-26 19:01 in traffic: two\npages"))
    }

    @Test fun csvQuotesCommasQuotesAndLineBreaks() {
        val rows = net().toCsvRows()
        assertTrue("a header row", rows.first().contains("Call"))
        val body = rows.joinToString("\n")
        assertTrue("a comma is quoted", body.contains("\"Bo, b\""))
        assertTrue("a line break is quoted", body.contains("\"two\npages\""))
        assertEquals("one row per check-in plus the header", 3L, rows.size.toLong())
    }

    @Test fun aCellStartingWithAFormulaCharacterGetsALeadingApostrophe() {
        assertEquals("'=SUM(A1)", NetStore.csvCell("=SUM(A1)"))
        assertEquals("'+1", NetStore.csvCell("+1"))
        assertEquals("'-1", NetStore.csvCell("-1"))
        assertEquals("'@x", NetStore.csvCell("@x"))
        assertEquals("plain", NetStore.csvCell("plain"))
    }

    @Test fun chosenCheckInsBecomeContactsForTheLog() {
        val store = net()
        val chosen = store.checkIns.take(1).map { it.toContact() }
        assertEquals("N0AAA", chosen.single().call)
        assertEquals("Ann", chosen.single().name)
        // No band or mode was entered on checking in, so the contact carries none rather than inventing one.
        assertTrue(chosen.single().band.isEmpty())
    }

    @Test fun thePickedIdsChooseWhichCheckInsAreHandedOver() {
        val store = net()
        val picked = setOf(store.checkIns.first().id)
        val chosen = store.checkIns.filter { it.id in picked }.map { it.toContact() }
        assertEquals(listOf("N0AAA"), chosen.map { it.call })
    }

    @Test fun chosenContactsAreStoredOnceEvenAcrossImports() {
        val file = tmp("contacts")
        val log = com.billmongan.galena.companion.log.ContactStore(file)
        val chosen = net().checkIns.take(1)
        assertEquals("Added 1 to the contact log.", addToLog(log, chosen))
        assertEquals("Already in the contact log (1).", addToLog(log, chosen))
        assertEquals("N0AAA", log.contacts.single().call)
        val saved = com.billmongan.galena.companion.log.ContactStore(file).contacts.single()
        assertEquals("N0AAA", saved.call)
        assertEquals("Ann", saved.name)
        assertEquals(chosen.single().timeUtc, saved.timeUtc)
    }

    @Test fun theAddToLogMessageSaysWhatHappened() {
        assertEquals("Added 2 to the contact log.", addToLogMessage(2, 0))
        assertEquals("Already in the contact log (3).", addToLogMessage(0, 3))
        assertEquals("Added 1 to the contact log; 2 were already there.", addToLogMessage(1, 2))
        assertEquals("No check-ins to add.", addToLogMessage(0, 0))
    }

    @Test fun anEmptyNetStillExportsAHeader() {
        val rows = NetStore(tmp("empty")).toCsvRows()
        assertTrue(rows.isNotEmpty())
        assertFalse(rows.first().contains("N0"))
    }
}

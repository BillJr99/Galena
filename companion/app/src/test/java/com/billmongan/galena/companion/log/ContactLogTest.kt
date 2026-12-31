package com.billmongan.galena.companion.log

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

/** The contact log: round trip, byte lengths, a damaged record, a damaged store, and duplicates. */
class ContactLogTest {

    private fun tmp(name: String) = File.createTempFile(name, ".json").apply { deleteOnExit() }

    private fun contact(
        id: String = "c1",
        call: String = "N0CALL",
        band: String = "2 m",
        mode: String = "FM",
        timeUtc: String = "2026-01-02 03:04",
        name: String = "",
        note: String = "",
    ) = Contact(id, timeUtc, call, band, mode, "59", "59", name, note)

    // ---- round trip ---------------------------------------------------------------

    @Test fun theListRoundTripsThroughTheStore() {
        val f = tmp("round")
        val store = ContactStore(f)
        store.upsert(contact())
        val reloaded = ContactStore(f)
        assertEquals(listOf(contact()), reloaded.contacts)
        assertNull(reloaded.damaged)
    }

    @Test fun anEditReplacesAndADeleteIsUndone() {
        val f = tmp("edit")
        val store = ContactStore(f)
        store.upsert(contact(name = "Before"))
        store.upsert(contact(name = "After"))
        assertEquals(listOf("After"), store.contacts.map { it.name })
        store.delete("c1")
        assertTrue(store.contacts.isEmpty())
        assertTrue(store.canUndoDelete())
        store.undoDelete()
        assertEquals(listOf("After"), store.contacts.map { it.name })
    }

    // ---- byte length --------------------------------------------------------------

    /** An accented name is more bytes than characters, and ADIF counts bytes. */
    @Test fun anAdifLengthCountsBytesNotCharacters() {
        val name = "Café"
        assertEquals(4, name.length)
        assertTrue(name.toByteArray(Charsets.UTF_8).size > name.length)
        val out = writeAdif(listOf(contact(name = name)))
        assertTrue(out, "<name:${name.toByteArray(Charsets.UTF_8).size}>" in out)
    }

    @Test fun anAdifFileSurvivesAnImportThenExportWithUnknownFields() {
        val extra = listOf("my_grid" to "FN31", "operator" to "N0CALL")
        val text = writeAdif(listOf(contact().copy(extra = extra)))
        val read = readAdif(text)
        assertTrue(read.skipped.isEmpty())
        assertEquals(extra, read.contacts.single().extra)
        val again = writeAdif(read.contacts)
        for ((tag, value) in extra) {
            assertTrue("$tag survived", "<$tag:${value.length}>$value" in again || "<$tag:${value.toByteArray(Charsets.UTF_8).size}>$value" in again)
        }
    }

    // ---- damaged record -----------------------------------------------------------

    @Test fun aDamagedRecordIsReportedByNumberAndSkipped() {
        val good = "<call:6>N0CALL\n<band:3>2 m\n<mode:2>FM\n<eor>\n"
        val bad = "<call:six>N0CALL\n<eor>\n"
        val read = readAdif(ADIF_HEADER + good + bad)
        assertEquals(1, read.contacts.size)
        assertEquals(1, read.skipped.size)
        assertTrue(read.skipped.single(), read.skipped.single().startsWith("record 2:"))
    }

    // ---- damaged store ------------------------------------------------------------

    @Test fun aDamagedStoreIsKeptAsideAndToldToTheUser() {
        val f = tmp("damaged")
        f.writeText("this is not json")
        val store = ContactStore(f)
        assertTrue(store.contacts.isEmpty())
        assertTrue("a damaged file must be reported", store.damaged != null)
        // Nothing was overwritten, so the person can look at what is there, and a copy is kept beside it.
        assertEquals("this is not json", f.readText())
        // The copy aside is named for the file with a number.
        assertTrue("the copy is there: ${store.damagedCopy?.name}", store.damagedCopy != null && store.damagedCopy!!.exists())
    }

    @Test fun aRowThatIsNotAnObjectIsSkippedAndDoesNotDamageTheFile() {
        val f = tmp("odd")
        f.writeText(
            """[{"id":"c1","timeUtc":"2026-01-02 03:04","call":"N0CALL","band":"2 m","mode":"FM"},"not an object",42]""",
        )
        val store = ContactStore(f)
        assertEquals(listOf("N0CALL"), store.contacts.map { it.call })
        assertNull("one odd element must not mark the whole file damaged", store.damaged)
    }

    @Test fun aRowWithNoCallSignIsNotShown() {
        val f = tmp("nocall")
        f.writeText("""[{"id":"c1","timeUtc":"2026-01-02 03:04","call":"N0CALL"},{"id":"c2","name":"No call sign"}]""")
        val store = ContactStore(f)
        assertEquals(listOf("N0CALL"), store.contacts.map { it.call })
        assertNull(store.damaged)
    }

    @Test fun aMissingStoreIsNotDamaged() {
        val f = tmp("missing").apply { delete() }
        val store = ContactStore(f)
        assertNull(store.damaged)
    }

    // ---- duplicate ----------------------------------------------------------------

    @Test fun aDuplicateCallBandModeMinuteIsSkippedAndCounted() {
        val a = contact(call = "N0CALL")
        val b = contact(call = "n0call") // same minute, only the case differs
        val c = contact(call = "N1XYZ")
        val read = readAdif(writeAdif(listOf(a, b, c)))
        assertEquals(listOf("N0CALL", "N1XYZ"), read.contacts.map { it.call })
        assertEquals(1, read.duplicates)
    }

    @Test fun aDifferentMinuteIsNotADuplicate() {
        val a = contact(timeUtc = "2026-01-02 03:04")
        val b = contact(timeUtc = "2026-01-02 03:05")
        val read = readAdif(writeAdif(listOf(a, b)))
        assertEquals(2, read.contacts.size)
        assertEquals(0, read.duplicates)
    }
}

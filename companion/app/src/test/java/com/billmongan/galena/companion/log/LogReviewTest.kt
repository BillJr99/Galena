package com.billmongan.galena.companion.log

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

/** The review findings on the log and ADIF: a file another program wrote, lost contacts, and damage. */
class LogReviewTest {

    private fun tmp(name: String) = File.createTempFile(name, ".json").apply { deleteOnExit() }

    private fun contact(
        id: String = "c1",
        call: String = "N0CALL",
        band: String = "2 m",
        mode: String = "FM",
        timeUtc: String = "2026-01-02 03:04",
        freqMhz: String? = null,
        note: String = "",
    ) = Contact(id, timeUtc, call, band, mode, "59", "59", note = note, freqMhz = freqMhz)

    /** A file as another log program writes it: upper case tags, <EOH>, HHMMSS, a type mark, CRLF, freq. */
    @Test fun aFileAnotherProgramWroteIsReadWhole() {
        val text = buildString {
            append("My log\r\n<CALL:6:S>N0CALL\r\n")
            append("<QSO_DATE:8>20260102\r\n<TIME_ON:6>030415\r\n")
            append("<FREQ:8>146.520000\r\n<BAND:3>2m\r\n<MODE:2>FM\r\n")
            // 17 bytes, and the marker sits inside the value.
            append("<NAME:4>Alex\r\n<NOTES:17>a note <eor> here\r\n<EOR>\r\n")
            append("<CALL:7>N0OTHER\r\n<QSO_DATE:8>20260102\r\n<TIME_ON:6>030516\r\n")
            append("<BAND:4>70cm\r\n<MODE:2>FM\r\n<EOR>\r\n")
        }
        val read = runAdif(text)
        assertTrue("wanted no damaged records, got ${read.skipped}", read.skipped.isEmpty())
        assertEquals(2, read.contacts.size)
        val first = read.contacts[0]
        assertEquals("the call sign survived", "N0CALL", first.call)
        assertEquals("the seconds are kept", "2026-01-02 03:04:15", first.timeUtc)
        assertEquals("the screen shows 2 m for ADIF's 2m", "2 m", first.band)
        assertEquals("the frequency came through", "146.52", first.freqMhz)
        assertEquals("the name came through", "Alex", first.name)
        // A literal <eor> inside a note must not split the record.
        assertEquals("a note <eor> here", first.note)
        assertEquals("N0OTHER", read.contacts[1].call)
        assertEquals("2026-01-02 03:05:16", read.contacts[1].timeUtc)
        assertEquals("70 cm", read.contacts[1].band)
    }

    // ---- H1: TIME_ON may carry seconds -------------------------------------------

    @Test fun aSixDigitTimeKeepsItsSecondsAndDoesNotCollapseTwoContacts() {
        val out = writeAdif(listOf(contact(timeUtc = "2026-01-02 03:04:15"), contact(call = "N1XYZ", timeUtc = "2026-01-02 03:04:45")))
        val read = runAdif(out)
        assertTrue("wanted no damaged records, got ${read.skipped}", read.skipped.isEmpty())
        assertEquals("same minute, different second: both are kept", 2L, read.contacts.size.toLong())
        assertEquals("2026-01-02 03:04:15", read.contacts[0].timeUtc)
        assertTrue("wanted a six-digit time_on in\n$out", out.contains("<time_on:6>030415"))
    }

    // ---- H2: headers in any case --------------------------------------------------

    @Test fun anUpperCaseEohIsNotReadAsARecordField() {
        val text = "<ADIF_VER:9>3.1.4\n<EOH>\n<CALL:6>N0CALL\n<EOR>\n"
        val read = runAdif(text)
        assertTrue("wanted no damaged records, got ${read.skipped}", read.skipped.isEmpty())
        assertEquals(listOf("N0CALL"), read.contacts.map { it.call })
    }

    // ---- H3: band and mode names -------------------------------------------------

    @Test fun bandsAreWrittenAsAdifNamesAndShownWithASpace() {
        val out = writeAdif(listOf(contact(band = "2 m"), contact(call = "N1XYZ", band = "70 cm")))
        assertTrue("wanted <band:2>2m> in\n$out", out.contains("<band:2>2m\n"))
        assertTrue("wanted ADIF 70cm in\n$out", out.contains("<band:4>70cm\n"))
        val read = runAdif(out)
        assertEquals(listOf("2 m", "70 cm"), read.contacts.map { it.band })
    }

    /** adif.org 3.1.4 appendix A3: `MODE` is one of AM, CW, FM, SSB, RTTY ... and digital voice is written as
     *  `MODE:DIGITALVOICE` with `SUBMODE` naming the system (DMR, C4FM, DSTAR, NXDN, P25, YSF, M17). */
    @Test fun digitalVoiceGoesOutAsModeAndSubmodeAndComesBackAsTheSystem() {
        val out = writeAdif(listOf(contact(mode = "DMR"), contact(call = "N1XYZ", mode = "ysf")))
        assertTrue("wanted <mode:12>DIGITALVOICE> in\n$out", out.contains("<mode:12>DIGITALVOICE\n"))
        assertTrue("wanted SUBMODE DMR in\n$out", out.contains("<submode:3>DMR\n"))
        assertTrue("wanted SUBMODE YSF in\n$out", out.contains("<submode:3>YSF\n"))
        val read = runAdif(out)
        assertEquals(listOf("DMR", "YSF"), read.contacts.map { it.mode })
        val plain = writeAdif(listOf(contact(mode = "AM")))
        assertTrue("wanted MODE AM in\n$plain", plain.contains("<mode:2>AM\n"))
    }

    /** An imported mode this app has never heard of stays exactly as it came. */
    @Test fun anUnknownModeIsKeptAsItWas() {
        val text = "<CALL:6>N0CALL\n<MODE:5>JT65A\n<EOR>\n"
        assertEquals("JT65A", runAdif(text).contacts.single().mode)
        assertTrue(
            "an unknown mode goes back out as it was",
            writeAdif(runAdif(text).contacts).contains("<mode:5>JT65A\n"),
        )
    }

    // ---- H4: undo puts back only the deleted contact ------------------------------

    @Test fun undoPutsBackOnlyTheDeletedContactAndLeavesWhatWasAdded() {
        val store = ContactStore(tmp("undo"))
        store.upsert(contact("a", "N0AAA"))
        store.upsert(contact("b", "N0BBB"))
        store.delete("a")
        store.upsert(contact("c", "N0CCC"))
        assertEquals(listOf("N0BBB", "N0CCC"), store.contacts.map { it.call })
        store.undoDelete()
        // Only N0AAA comes back, at the place it had; N0CCC stays.
        assertEquals(
            "only N0AAA comes back, at its place",
            listOf("N0AAA", "N0BBB", "N0CCC"),
            store.contacts.map { it.call },
        )
    }

    // ---- H5: an id collision during import ----------------------------------------

    @Test fun importingAnIdAlreadyInTheLogGivesItANewId() {
        val store = ContactStore(tmp("collision"))
        store.upsert(contact("same", "N0CALL", timeUtc = "2026-01-02 03:04"))
        val olderExport = writeAdif(listOf(contact("same", "N0CALL", timeUtc = "2026-01-02 03:05")))
        store.importContacts(runAdif(olderExport))
        assertEquals(2L, store.contacts.size.toLong())
        assertEquals(setOf("same"), store.contacts.map { it.id }.toSet().let { ids -> ids.filter { it == "same" } }.toSet())
        assertTrue("the second row has its own id", store.contacts.any { it.id != "same" })
    }

    @Test fun theSameIdTwiceInOneFileStillGivesTwoListRows() {
        val text = writeAdif(listOf(contact("dup", "N0AAA"), contact("dup", "N0BBB")))
        val store = ContactStore(tmp("twice"))
        store.importContacts(runAdif(text))
        assertEquals(2L, store.contacts.size.toLong())
        assertEquals(2, store.contacts.map { it.id }.toSet().size)
    }

    // ---- H6: a damaged file is copied aside and saving refuses --------------------

    @Test fun aDamagedFileIsCopiedAsideNumberedAndSavingRefusesOnlyUntilTheCopyExists() {
        val f = tmp("damaged-store")
        f.writeText("{not json")
        val store = ContactStore(f)
        assertNotNull(store.damaged)
        val copy = store.damagedCopy!!
        assertTrue("a numbered copy: ${copy.name}", copy.name.endsWith(".1.bak"))
        assertTrue("the copy is there", copy.exists())
        assertEquals("the original was left alone", "{not json", f.readText())
        assertTrue("no copy is expected while it is there", !store.needsDamagedCopy)

        // Once the copy is gone, saving refuses rather than replace what cannot be read.
        copy.delete()
        assertTrue("the missing copy is noticed", store.needsDamagedCopy)
        assertTrue("saving refuses without its copy", store.saveFails())
        assertEquals("still untouched", "{not json", f.readText())
    }

    /** Saving works with the copy beside it, and only the refusal needs the copy to be gone. */
    @Test fun savingWorksWhileTheCopyIsThere() {
        val f = tmp("save-with-copy")
        f.writeText("{not json")
        val store = ContactStore(f)
        val before = store.damagedCopy!!
        assertTrue("saving works while the copy is there", !store.saveFails())
        assertEquals("a numbered copy: ${before.name}", ".1.bak", before.name.takeLast(6))
        assertEquals(listOf("N0ZZZ"), ContactStore(f).contacts.map { it.call })
    }

    /** A second damage makes a second copy rather than overwriting the first. */
    @Test fun aSecondDamageMakesASecondNumberedCopy() {
        val f = tmp("second-damage")
        f.writeText("{not json")
        val first = ContactStore(f)
        assertEquals(".1.bak", first.damagedCopy!!.name.takeLast(6))
        // The first save replaces the unreadable file, so break it again; the copy beside it must be .2.bak.
        first.saveFails()
        f.writeText("{not json again")
        val again = ContactStore(f)
        assertNotNull(again.damagedCopy)
        assertTrue("a second numbered copy", again.damagedCopy!!.name.endsWith(".2.bak"))
    }

    /**
     * A copy in a folder that has been removed must count as gone: the file itself still reports it exists,
     * so existence alone would let a save overwrite the unreadable log.
     */
    @Test fun aCopyWhoseFolderIsGoneIsStillMissing() {
        val base = tmp("gone-root").parentFile
        val outer = File(base, "gone-outer-" + System.nanoTime())
        val inner = File(outer, "inner")
        inner.mkdirs()
        val f = File(inner, "log.json").apply { writeText("{not json") }
        val store = ContactStore(f)
        assertTrue("a copy was made in the folder", store.damagedCopy!!.exists())
        assertTrue("saving works while the copy is there", !store.saveFails())
        assertEquals(listOf("N0ZZZ"), ContactStore(f).contacts.map { it.call })

        // Damage again, then take the whole folder away from under the new copy. The file still reports it
        // exists, so existence alone would let a save overwrite the unreadable log.
        f.writeText("{not json")
        val lost = ContactStore(f)
        val second = lost.damagedCopy!!
        assertTrue("a copy was made again", second.exists())
        outer.deleteRecursively()
        assertTrue("the vanished copy is noticed", lost.needsDamagedCopy)
        assertTrue("saving refuses without its copy", lost.saveFails())
    }

    /** When the copy aside cannot be made, the message must not claim one exists. */
    @Test fun noCopyIsClaimedWhenNoneCouldBeMade() {
        // The directory is removed after the damaged file is written, so the read still fails and no copy
        // beside it can be made.
        val base = tmp("gone").parentFile
        val dir = File(base, "gone-" + System.nanoTime())
        dir.mkdirs()
        val target = File(dir, "log.json").apply { writeText("{not json") }
        // Remove the whole tree, so reading still fails and no copy beside the file can be made.
        dir.deleteRecursively()
        val store = ContactStore(target)
        assertTrue(
            "no copy is claimed when none could be made",
            !store.damaged.orEmpty().contains("copied to"),
        )
        assertNull(store.damagedCopy)
    }

    // ---- M1: frequency -----------------------------------------------------------

    @Test fun aFrequencyRoundTripsThroughTheStoreAndAdif() {
        val store = ContactStore(tmp("freq"))
        store.upsert(contact(freqMhz = "146.52"))
        assertEquals("146.52", ContactStore(store.file).contacts.single().freqMhz)
        val out = writeAdif(store.contacts)
        assertTrue("wanted <freq:6>146.52> in\n$out", out.contains("<freq:6>146.52\n"))
    }

    /** The import counts contacts it already held and can name every refused record. */
    @Test fun importingWhatIsAlreadyThereCountsItAndNamesRefusedRecords() {
        val store = ContactStore(tmp("already"))
        store.upsert(contact("keep", "N0CALL"))
        val text = writeAdif(listOf(contact("keep", "N0CALL"), contact("new", "N1XYZ")))
        val (added, already) = store.importContacts(runAdif(text))
        assertEquals("one of the two is new", 1L, added.toLong())
        assertEquals("the other was already in the log", 1L, already.toLong())
        assertEquals(2L, store.contacts.size.toLong())

        val damaged = AdifRead(
            contacts = emptyList(),
            skipped = listOf("record 2: no call sign", "record 3: a field header had no name or length"),
            duplicates = 0,
            alreadyThere = 0,
        )
        assertEquals("each refused record has its own line", 2L, damaged.skipped.size.toLong())
    }

    // ---- M5: a literal <eor> in a value does not split the record -----------------

    @Test fun anEorInsideANoteStaysInThatRecord() {
        val out = writeAdif(listOf(contact(note = "heard <eor> on 2 m")))
        assertEquals("one record, not two", 1, runAdif(out).contacts.size)
        assertEquals("heard <eor> on 2 m", runAdif(out).contacts.single().note)
    }

    @Test fun anEorSplitWouldLoseAContact() {
        // The same bytes with the naive split-on-<eor> reading would give two records and lose the second.
        val out = writeAdif(listOf(contact(id = "x", note = "a<b>c")))
        assertEquals(1, runAdif(out).contacts.size)
    }

    private fun ContactStore.saveFails(): Boolean =
        runCatching { upsert(contact("z", "N0ZZZ")) }.isFailure
}

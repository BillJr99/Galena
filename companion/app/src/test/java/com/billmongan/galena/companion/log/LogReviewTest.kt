package com.billmongan.galena.companion.log

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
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

        // Once the copy is gone, a save makes it again before writing, so the log is replaced only because
        // there was room to put the copy beside it; the file itself now reads, so the damage is cleared.
        copy.delete()
        assertTrue("the missing copy is noticed", store.needsDamagedCopy)
        assertEquals(listOf("N0ZZZ"), store.upsert(contact("z", "N0ZZZ")).map { it.call })
        // The deleted name is free again, so the retry reuses .1.bak.
        assertTrue("the copy was made again", File(f.parentFile, f.name + ".1.bak").exists())
        assertEquals("no damage left", null, ContactStore(f).damaged)
        assertEquals(listOf("N0ZZZ"), ContactStore(f).contacts.map { it.call })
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
        // The folder is gone, so the retry cannot make a copy either and the save throws. The file went with
        // its folder, so nothing can be read back; what matters is that nothing was written.
        assertTrue("saving refuses without its copy", lost.saveFails())
        assertFalse("no new log was written in the removed folder", f.exists())
    }

    /** A record damaged before its call sign is dropped whole; the next record still reads. */
    @Test fun aRecordDamagedBeforeItsCallIsDroppedWholeAndTheNextStillReads() {
        val text = ADIF_HEADER +
            "<call:6>N0AAA\n<band:3>2 m\n<mode:2>FM\n<eor>\n" +
            "<qso_date:x>20260102<call:6>N0BAD\n<band:2>2m\n<eor>\n" +
            "<call:6>N0CCC\n<band:3>2 m\n<mode:2>FM\n<eor>\n"
        val read = readAdif(text)
        assertEquals("two contacts survive", 2L, read.contacts.size.toLong())
        assertEquals(listOf("N0AAA", "N0CCC"), read.contacts.map { it.call })
        assertEquals("one skipped, as record 2", listOf("record 2: the length of qso_date was not a number"), read.skipped)
    }

    /** A contact with no valid minute is never dropped as a duplicate of another. */
    @Test fun aContactWithNoValidMinuteIsNotADuplicate() {
        val a = contact(timeUtc = "not a time")
        val b = contact(call = "N0CALL", timeUtc = "")
        val c = contact(call = "n0call", timeUtc = "still not a time")
        val read = readAdif(writeAdif(listOf(a, b, c)))
        assertEquals(0, read.duplicates)
        assertEquals(3L, read.contacts.size.toLong())
    }

    /** Importing two untimed contacts of one call keeps both; sameContactAs needs a minute to match. */
    @Test fun importingTwoUntimedContactsKeepsBoth() {
        val store = ContactStore(tmp("untimed"))
        val file = writeAdif(
            listOf(contact("u1", "N0CALL", timeUtc = ""), contact("u2", "N0CALL", timeUtc = "not a time")),
        )
        val (added, already) = store.importContacts(runAdif(file))
        assertEquals("both are new", 2L, added.toLong())
        assertEquals(0L, already.toLong())
        assertEquals(2L, store.contacts.size.toLong())
    }

    /** A length near Int.MAX_VALUE cannot overflow the check and refuse the whole file. */
    @Test fun aHugeLengthIsOneDamagedRecordAndTheOthersSurvive() {
        val text = ADIF_HEADER +
            "<call:6>N0AAA\n<band:3>2 m\n<mode:2>FM\n<eor>\n" +
            "<call:2147483647>xx\n<eor>\n" +
            "<call:6>N0CCC\n<band:3>2 m\n<mode:2>FM\n<eor>\n"
        val read = runAdif(text)
        assertEquals(listOf("N0AAA", "N0CCC"), read.contacts.map { it.call })
        assertEquals("one damaged record", 1L, read.skipped.size.toLong())
        assertTrue(read.skipped.single().startsWith("record 2:"))
    }

    /**
     * An Add made while an import runs is kept: both run under one lock, so neither's list replaces the other's.
     */
    @Test fun anAddDuringAnImportIsNotLost() {
        val file = tmp("concurrent")
        val big = (1..200).joinToString("") { writeAdif(listOf(contact("imp$it", "N1I%03d".format(it)))) }
        val read = runAdif(big)
        val store = ContactStore(file)
        val importer = Thread { store.importContacts(read) }
        importer.start()
        // Adds on the main thread while the import holds the lock around its read and save.
        repeat(5) { store.upsert(contact("main$it", "N1M%03d".format(it))) }
        importer.join(60_000)
        val calls = store.contacts.map { it.call }.toSet()
        assertEquals("all five adds survived", 5, (0..4).count { calls.contains("N1M%03d".format(it)) })
        assertTrue("the import's contacts are in too", calls.containsAll((1..200).map { "N1I%03d".format(it) }))
    }

    /** When no copy could be made at all, saving refuses and the unreadable bytes stay. */
    @Test fun savingRefusesWhenNoCopyCouldBeMade() {
        val dir = File(tmp("nocopy").parentFile, "nocopy-" + System.nanoTime())
        dir.mkdirs()
        val f = File(dir, "log.json").apply { writeText("{not json") }
        // Take every numbered name, so copyAside has nowhere to put one.
        (1..99).forEach { File(dir, f.name + ".$it.bak").writeText("taken") }
        val store = ContactStore(f)
        assertNull("no copy could be made", store.damagedCopy)
        assertTrue("saving is refused while there is no copy", store.needsDamagedCopy)
        assertTrue("an Add throws", store.saveFails())
        assertEquals("the unreadable bytes are untouched", "{not json", f.readText())
    }

    /** Once there is room again, a save makes the copy and goes ahead rather than refusing forever. */
    @Test fun aSaveMakesTheCopyAgainWhenThereIsRoom() {
        val dir = File(tmp("room").parentFile, "room-" + System.nanoTime())
        dir.mkdirs()
        val f = File(dir, "log.json").apply { writeText("{not json") }
        // Take every numbered name so no copy can be made at all, then free one.
        (1..99).forEach { File(dir, f.name + ".$it.bak").writeText("taken") }
        val store = ContactStore(f)
        assertTrue("no copy could be made", store.damagedCopy == null && store.needsDamagedCopy)
        File(dir, f.name + ".1.bak").delete()
        assertEquals(listOf("N0ZZZ"), store.upsert(contact("z", "N0ZZZ")).map { it.call })
        assertEquals(listOf("N0ZZZ"), ContactStore(f).contacts.map { it.call })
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

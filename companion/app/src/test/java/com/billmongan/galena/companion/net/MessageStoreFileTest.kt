package com.billmongan.galena.companion.net

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

/** The shared storage the message form uses, and its text export. */
class MessageStoreFileTest {

    private fun tmp(name: String) = File.createTempFile(name, ".json").apply { deleteOnExit() }

    @Test fun aSaveRecreatesAMissingBackupBeforeReplacingADamagedFile() {
        val dir = File(tmp("msg-folder").parentFile, "msg-" + System.nanoTime())
        dir.mkdirs()
        val f = File(dir, "messages.json")
        f.writeText("{not json")

        val store = MessageStore(f)
        assertNotNull(store.damaged)
        assertTrue("a numbered copy: ${store.damagedCopy!!.name}", store.damagedCopy!!.name.endsWith(".1.bak"))
        assertEquals("the original is left alone", "{not json", f.readText())

        store.damagedCopy!!.delete()
        assertTrue("the copy is gone", store.needsDamagedCopy)
        assertFalse("a save can recreate the backup", runCatching { store.save(Message(to = "N0TEST")) }.isFailure)
        assertEquals("{not json", File(dir, "messages.json.1.bak").readText())
        assertEquals("N0TEST", MessageStore(f).messages.single().to)
    }

    @Test fun aSaveRefusesWhenEveryBackupNameIsTaken() {
        val f = tmp("full")
        f.writeText("{not json")
        (1..99).forEach { File(f.parentFile, f.name + ".$it.bak").apply {
            writeText("taken")
            deleteOnExit()
        } }
        val store = MessageStore(f)
        assertTrue(store.needsDamagedCopy)
        assertTrue(runCatching { store.save(Message(to = "N0TEST")) }.isFailure)
        assertEquals("the damaged bytes are untouched", "{not json", f.readText())
    }

    @Test fun aNonObjectDoesNotHideValidMessagesOnEitherSide() {
        val f = tmp("badrow")
        f.writeText("""[{"id":"a"},"not an object",{"id":"b"}]""")
        val store = MessageStore(f)
        assertNull(store.damaged)
        assertEquals(listOf("a", "b"), store.messages.map { it.id })
        store.save(Message(id = "c"))
        assertEquals(listOf("a", "b", "c"), MessageStore(f).messages.map { it.id })
    }

    @Test fun messagesSurviveAReopenInTheOrderTheyWereSaved() {
        val f = tmp("reopen")
        val store = MessageStore(f)
        val a = store.save(Message(to = "N0NET", subject = "First"))
        val b = store.save(Message(to = "N0NET", subject = "Second"))
        val again = MessageStore(f)
        assertEquals(listOf(a.id, b.id), again.messages.map { it.id })
        assertTrue(again.messages.first().to == "N0NET")
    }

    /** The exported text is the form, field by field, so anyone can read it without the app. */
    @Test fun theTextExportCarriesEveryFieldOfTheForm() {
        val store = MessageStore(tmp("export"))
        store.save(
            Message(incident = "Flood watch", to = "N0NET", from = "N0CALL", subject = "Water rising",
                date = "2026-12-27", time = "19:00", body = "The road is closed.", approvedBy = "N0DIR",
                position = "Net control"),
        )
        val out = store.toText()
        for (line in listOf("ICS-213", "Incident: Flood watch", "To: N0NET", "From: N0CALL",
                "Subject: Water rising", "Date: 2026-12-27", "Time: 19:00", "Message: The road is closed.",
                "Approved by: N0DIR", "Position: Net control")) {
            assertTrue("missing <$line>:\n$out", out.contains(line))
        }
    }

    /** An empty form still exports, saying what it is, so a blank sheet is never lost. */
    @Test fun anEmptySheetStillExportsAsTheForm() {
        val out = MessageStore(tmp("blank")).toText()
        assertTrue(out.contains("ICS-213"))
    }
}

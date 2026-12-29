package com.billmongan.galena.companion.net

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

/**
 * The fields of the public FEMA ICS-213 form, and what one message holds. Every value is text: the form is
 * filled by hand, and a date or time the person typed wrong stays exactly as typed.
 */
class MessageTest {

    private fun tmp(name: String) = File.createTempFile(name, ".json").apply { deleteOnExit() }

    @Test fun aRepeatedOrEmptyIdGetsANewKey() {
        val store = MessageStore(tmp("keys"))
        val original = store.save(Message(subject = "Test"))
        store.save(original)
        store.save(original.copy(id = ""))
        assertEquals(3, store.messages.map { it.id }.distinct().size)
        assertTrue(store.messages.none { it.id.isBlank() })
    }

    @Test fun exportDuringAnEditContainsOneCompleteVersion() {
        val store = MessageStore(tmp("snapshot"))
        val original = store.save(Message(subject = "First", reply = "Pending"))
        val editor = java.util.concurrent.FutureTask {
            store.edit(original.id, original.copy(subject = "Second", reply = "Received"))
        }
        Thread(editor).start()
        val text = store.toText()
        editor.get(10, java.util.concurrent.TimeUnit.SECONDS)
        assertTrue((text.contains("Subject: First") && text.contains("Reply: Pending")) ||
            (text.contains("Subject: Second") && text.contains("Reply: Received")))
        assertTrue(store.toText().contains("Reply: Received"))
    }

    @Test fun everyFieldOfTheFormIsKept() {
        val m = MessageStore(tmp("msg")).save(
            Message(incident = "Flood watch", to = "N0NET", from = "N0CALL", subject = "Water rising",
                date = "2026-12-27", time = "19:00", body = "The road is closed.", approvedBy = "N0DIR",
                position = "Net control"),
        )
        assertEquals("Flood watch", m.incident)
        assertEquals("N0NET", m.to)
        assertEquals("N0CALL", m.from)
        assertEquals("Water rising", m.subject)
        assertEquals("2026-12-27", m.date)
        assertEquals("19:00", m.time)
        assertEquals("The road is closed.", m.body)
        assertEquals("N0DIR", m.approvedBy)
        assertEquals("Net control", m.position)
        assertNotNull("a saved message has an id", m.id)
    }

    @Test fun aSavedMessageComesBackFromTheFile() {
        val file = tmp("round")
        val store = MessageStore(file)
        val first = store.save(Message(to = "N0NET", from = "N0AAA", subject = "First"))
        val again = MessageStore(file)
        assertEquals(listOf(first), again.messages)
        assertEquals("the reply starts empty", "", first.reply)
    }

    /** The reply part is optional and kept beside its own fields. */
    @Test fun aReplyIsKeptWithItsOwnFields() {
        val store = MessageStore(tmp("reply"))
        val sent = store.save(Message(to = "N0NET", from = "N0AAA", reply = "Seen.", repliedBy = "N0BBB",
            replyPosition = "Operator", replyDate = "2026-12-27", replyTime = "19:05"))
        assertEquals("Seen.", sent.reply)
        assertEquals("N0BBB", sent.repliedBy)
        assertEquals("Operator", sent.replyPosition)
        assertEquals("2026-12-27", sent.replyDate)
        assertEquals("19:05", sent.replyTime)
    }

    /** Editing replaces one message; the others are untouched. */
    @Test fun editingOneMessageLeavesTheOthersAlone() {
        val store = MessageStore(tmp("edit"))
        val first = store.save(Message(to = "N0NET", subject = "One"))
        val second = store.save(Message(to = "N0NET", subject = "Two"))
        store.edit(first.id, first.copy(subject = "Changed"))
        assertEquals(listOf("Changed", "Two"), store.messages.map { it.subject })
        assertEquals("the edited message keeps its place", first.id, store.messages.first().id)
        assertEquals(second.id, store.messages.last().id)
    }

    /** Deleting removes one message and says which, so the screen can undo. */
    @Test fun deletingTakesOutOneMessage() {
        val store = MessageStore(tmp("delete"))
        val first = store.save(Message(to = "N0NET", subject = "One"))
        val second = store.save(Message(to = "N0NET", subject = "Two"))
        store.delete(first.id)
        assertEquals(listOf(second.id), store.messages.map { it.id })
        assertNull("an unknown id changes nothing", store.delete("no-such-id"))
    }
}

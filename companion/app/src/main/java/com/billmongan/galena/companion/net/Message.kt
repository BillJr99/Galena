package com.billmongan.galena.companion.net

import com.billmongan.galena.companion.log.SavedListStore
import org.json.JSONArray
import org.json.JSONObject
import java.io.File
import java.util.UUID

/**
 * One ICS-213 general message, as the public FEMA form is laid out. Every field is text: the person fills it
 * by hand, so a date or time typed wrong stays exactly as typed rather than being reformatted away.
 *
 * [reply] and its own fields are the form's reply part, used when the message comes back answered.
 */
data class Message(
    val id: String = UUID.randomUUID().toString(),
    val incident: String = "",
    val to: String = "",
    val from: String = "",
    val subject: String = "",
    val date: String = "",
    val time: String = "",
    val body: String = "",
    val approvedBy: String = "",
    val position: String = "",
    val reply: String = "",
    val repliedBy: String = "",
    val replyPosition: String = "",
    val replyDate: String = "",
    val replyTime: String = "",
) {
    /** The first line of the form's own heading, so an export says what it is. */
    val heading: String get() = "ICS-213 General Message"

    /** True when nothing on the form was filled in yet. */
    fun blank(): Boolean = listOf(incident, to, from, subject, date, time, body, approvedBy, position,
        reply, repliedBy, replyPosition, replyDate, replyTime).all { it.isBlank() }
}

/** Writes one message as JSON. */
private fun Message.toJson(): JSONObject = JSONObject().apply {
    put("id", id)
    put("incident", incident)
    put("to", to)
    put("from", from)
    put("subject", subject)
    put("date", date)
    put("time", time)
    put("body", body)
    put("approvedBy", approvedBy)
    put("position", position)
    put("reply", reply)
    put("repliedBy", repliedBy)
    put("replyPosition", replyPosition)
    put("replyDate", replyDate)
    put("replyTime", replyTime)
}

/** Reads one message from a row; a row without an id gets one, so it is never lost. */
private fun JSONObject.toMessage(): Message = Message(
    id = optString("id").ifEmpty { UUID.randomUUID().toString() },
    incident = optString("incident"),
    to = optString("to"),
    from = optString("from"),
    subject = optString("subject"),
    date = optString("date"),
    time = optString("time"),
    body = optString("body"),
    approvedBy = optString("approvedBy"),
    position = optString("position"),
    reply = optString("reply"),
    repliedBy = optString("repliedBy"),
    replyPosition = optString("replyPosition"),
    replyDate = optString("replyDate"),
    replyTime = optString("replyTime"),
)

/**
 * The messages saved on this phone, as one JSON array under [SavedListStore]'s rules: an unreadable file is
 * copied aside and saving refuses until that copy exists, every change shares one lock, and each write goes to
 * a temp file and is renamed over.
 */
class MessageStore(file: File) : SavedListStore(file) {

    override fun readRows(array: JSONArray): List<JSONObject> =
        (0 until array.length()).map { i -> array.getJSONObject(i) }

    var messages: List<Message> = loadedRows().map { it.toMessage() }
        private set

    /** Adds [message], giving it an id when it has none, and returns what was stored. */
    fun save(message: Message): Message = synchronized(writeLock) {
        val next = messages + if (message.id.isBlank() || messages.any { it.id == message.id })
            message.copy(id = UUID.randomUUID().toString()) else message
        commit(next)
        next.last()
    }

    /** Replaces the message with [id]; the order does not change. */
    fun edit(id: String, changed: Message): Message? = synchronized(writeLock) {
        val at = messages.indexOfFirst { it.id == id }
        if (at < 0) return null
        val next = messages.toMutableList()
        next[at] = changed.copy(id = id)
        commit(next)
        next[at]
    }

    /** Removes the message with [id], or null when there is no such message. */
    fun delete(id: String): Message? = synchronized(writeLock) {
        val gone = messages.firstOrNull { it.id == id } ?: return null
        commit(messages.filterNot { it.id == id })
        gone
    }

    /** True when a write could not be done; used by tests and by the screen's error path. */
    fun saveFails(): Boolean = runCatching { save(Message(to = "N0TEST")) }.isFailure

    private fun commit(next: List<Message>) {
        store(next.map { it.toJson() })
        messages = next
    }

    /** Every saved message as one plain-text sheet per message, for the system file picker. */
    fun toText(): String = synchronized(writeLock) {
        (listOf(FORM_SOURCE) + messages.flatMap { it.asLines() }).joinToString("\n")
    }

    private fun Message.asLines(): List<String> = listOf(
        heading,
        "Incident: $incident",
        "To: $to",
        "From: $from",
        "Subject: $subject",
        "Date: $date",
        "Time: $time",
        "Message: $body",
        "Approved by: $approvedBy",
        "Position: $position",
        "Reply: $reply",
        "Replied by: $repliedBy",
        "Reply position: $replyPosition",
        "Reply date: $replyDate",
        "Reply time: $replyTime",
        "",
    )

    companion object {
        /**
         * Where the form comes from, said in the export so anyone reading the text knows. The form itself is
         * public: FEMA's own page hosts the PDF of ICS-213.
         */
        const val FORM_SOURCE =
            "Form: FEMA ICS-213 General Message (public). Source: https://training.fema.gov/emiweb/is/icsresource/assets/ics%20forms/ics%20form%20213%2C%20general%20message%20%28v3%29.pdf"
    }
}

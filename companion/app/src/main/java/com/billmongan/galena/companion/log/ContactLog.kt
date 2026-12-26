package com.billmongan.galena.companion.log

import com.billmongan.galena.companion.channels.ByteFile
import com.billmongan.galena.companion.channels.writeKeepingBackup
import org.json.JSONArray
import org.json.JSONObject
import java.io.File

/**
 * One contact, entered by hand. Nothing here reads or writes a radio.
 *
 * [timeUtc] is the moment in UTC, `yyyy-MM-dd HH:mm`. [band] is a name such as `2 m` or `70 cm`, kept as
 * text because a band is not a frequency. The reports are the RST-style numbers, kept as text so a caller
 * may write what the person heard (`59`, `599`, `-12`).
 */
data class Contact(
    val id: String,
    val timeUtc: String,
    val call: String,
    val band: String,
    val mode: String,
    val sentReport: String,
    val receivedReport: String,
    val name: String = "",
    val note: String = "",
    /** Tags an ADIF file carried that this app does not read, as `tag to value`, kept for export. */
    val extra: List<Pair<String, String>> = emptyList(),
) {
    /** The same contact as another record: same call, band, mode and minute. */
    fun sameContactAs(other: Contact): Boolean =
        call.equals(other.call, ignoreCase = true) && band.equals(other.band, ignoreCase = true) &&
            mode.equals(other.mode, ignoreCase = true) && minute() == other.minute()

    /** The minute this contact belongs to, or null when the time is not a whole minute. */
    fun minute(): String? = timeUtc.takeIf { CONTACT_TIME.matches(it) }?.substring(0, 16)

    /** The duplicate key: call, band, mode and minute, each case-insensitive. */
    fun key(): String =
        listOf(call.lowercase(), band.lowercase(), mode.lowercase(), minute() ?: timeUtc).joinToString("|")
}

/** A whole minute in UTC, seconds left off: `2026-01-02 03:04`. */
internal val CONTACT_TIME = Regex("""^\d{4}-\d{2}-\d{2} \d{2}:\d{2}$""")

/** Writes one contact as JSON, with the fields the screen shows. */
internal fun Contact.toJson(): JSONObject = JSONObject().apply {
    put("id", id)
    put("timeUtc", timeUtc)
    put("call", call)
    put("band", band)
    put("mode", mode)
    put("sentReport", sentReport)
    put("receivedReport", receivedReport)
    put("name", name)
    put("note", note)
    if (extra.isNotEmpty()) put("extra", JSONArray().apply { extra.forEach { (t, v) -> put(JSONObject().put("tag", t).put("value", v)) } })
}

/**
 * Reads the contacts file. A damaged file throws rather than yielding a half-read list, so the caller can keep a
 * copy aside and tell the person; the file itself is left exactly as it is.
 */
fun readContacts(text: String): List<Contact> {
    if (text.isBlank()) return emptyList()
    val array = JSONArray(text)
    return (0 until array.length()).mapNotNull { i ->
        val o = array.optJSONObject(i) ?: return@mapNotNull null
        val call = o.optString("call").trim()
        if (call.isEmpty()) return@mapNotNull null
        Contact(
            id = o.optString("id"),
            timeUtc = o.optString("timeUtc"),
            call = call,
            band = o.optString("band"),
            mode = o.optString("mode"),
            sentReport = o.optString("sentReport"),
            receivedReport = o.optString("receivedReport"),
            name = o.optString("name"),
            note = o.optString("note"),
            extra = o.optJSONArray("extra")?.let { a ->
                (0 until a.length()).mapNotNull { i ->
                    val e = a.optJSONObject(i) ?: return@mapNotNull null
                    e.optString("tag") to e.optString("value")
                }
            } ?: emptyList(),
        )
    }
}

/** Writes [contacts] as a JSON array, ready for [readContacts]. */
fun writeContacts(contacts: List<Contact>): String =
    JSONArray().apply { contacts.forEach { put(it.toJson()) } }.toString()

/** Adds, edits and deletes, keeping the last list so a delete can be undone. */
class ContactStore(private val file: File) {

    var contacts: List<Contact> = load()
        internal set

    /** Set by [load] when the saved file could not be read: the file is damaged, and was not replaced. */
    var damaged: String? = null
        private set

    /** The list as it was before the last delete, for [undoDelete]; null when there is nothing to undo. */
    private var beforeDelete: List<Contact>? = null

    private fun load(): List<Contact> {
        if (!file.exists()) return emptyList()
        val text = runCatching { file.readText() }.getOrElse {
            damaged = "The saved log could not be read, so nothing was changed."
            return emptyList()
        }
        return try {
            readContacts(text)
        } catch (e: Exception) {
            keepDamagedAside()
            damaged = "The saved log is damaged, so nothing was changed. A copy was kept as ${asideFile().name}."
            emptyList()
        }
    }

    /** Where a damaged file's copy goes, beside the log itself. */
    private fun asideFile(): File = File(file.parentFile, file.name + ".damaged")

    /**
     * Copies the damaged file aside before anything else touches it, so the person can look at what was there.
     * A copy that cannot be made leaves the file where it is; nothing is lost either way.
     */
    private fun keepDamagedAside() {
        runCatching { file.copyTo(asideFile(), overwrite = true) }
    }

    private fun save(list: List<Contact>) {
        // The channel writer's recovery: the old bytes go back if the new ones cannot be written, so a half-written
        // log is never what the person sees.
        writeKeepingBackup(FileByteFile(file), writeContacts(list).toByteArray(Charsets.UTF_8))
        damaged = null
    }

    /** A [ByteFile] over the log file, so the channel writer's recovery pattern is reused here. */
    private class FileByteFile(private val file: File) : ByteFile {
        override fun read(): ByteArray? = runCatching { file.readBytes() }.getOrNull()

        override fun write(bytes: ByteArray) = file.writeBytes(bytes)
    }

    /**
     * Puts [contact] in the list: appended when its id is new, replacing the one with the same id otherwise.
     * Returns the stored list.
     */
    fun upsert(contact: Contact): List<Contact> {
        val next = contacts.toMutableList()
        val at = next.indexOfFirst { it.id == contact.id }
        if (at >= 0) next[at] = contact else next.add(contact)
        save(next)
        contacts = next
        return contacts
    }

    /** Removes the contact with [id], remembering the list so [undoDelete] can bring it back. */
    fun delete(id: String): List<Contact> {
        beforeDelete = contacts
        val next = contacts.filterNot { it.id == id }
        save(next)
        contacts = next
        return contacts
    }

    /** Brings back what [delete] took away, when there is anything to bring back. */
    fun undoDelete(): List<Contact> {
        val last = beforeDelete ?: return contacts
        beforeDelete = null
        save(last)
        contacts = last
        return contacts
    }

    /** True when a delete can be undone. */
    fun canUndoDelete(): Boolean = beforeDelete != null

    /**
     * Adds every contact of [read] that is not already here, by call, band, mode and minute. Returns how
     * many were kept; duplicates inside the file are counted there and skipped again.
     */
    fun importContacts(read: AdifRead): Int {
        var added = 0
        for (c in read.contacts) {
            if (contacts.any { it.sameContactAs(c) }) continue
            upsert(c)
            added++
        }
        return added
    }
}

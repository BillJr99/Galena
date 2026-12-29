package com.billmongan.galena.companion.log

import org.json.JSONArray
import org.json.JSONObject
import java.io.File

/**
 * One contact, entered by hand. Nothing here reads or writes a radio.
 *
 * [timeUtc] is the moment in UTC, `yyyy-MM-dd HH:mm` or with seconds. [band] is a name such as `2 m` or
 * `70 cm`, kept as text because a band is not a frequency. The reports are the RST-style numbers, kept as
 * text so a caller may write what the person heard (`59`, `599`, `-12`).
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
    /** The frequency in MHz, when the person knows it; null when they do not. */
    val freqMhz: String? = null,
    /** Tags an ADIF file carried that this app does not read, as `tag to value`, kept for export. */
    val extra: List<Pair<String, String>> = emptyList(),
) {
    /** The same contact as another record: same call, band, mode and minute. */
    fun sameContactAs(other: Contact): Boolean {
        val m = minute()
        return m != null && m == other.minute() &&
            call.equals(other.call, ignoreCase = true) && band.equals(other.band, ignoreCase = true) &&
            mode.equals(other.mode, ignoreCase = true)
    }

    /** The minute this contact belongs to, or null when the time is not a whole minute. */
    fun minute(): String? = timeUtc.takeIf { CONTACT_TIME.matches(it) }?.substring(0, 16)
}

/** A whole minute in UTC, seconds left off: `2026-01-02 03:04`. */
internal val CONTACT_TIME = Regex("""^\d{4}-\d{2}-\d{2} \d{2}:\d{2}(:\d{2})?$""")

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
    if (freqMhz != null && freqMhz.isNotBlank()) put("freq", freqMhz)
    if (extra.isNotEmpty()) {
        put("extra", JSONArray().apply { extra.forEach { (t, v) -> put(JSONObject().put("tag", t).put("value", v)) } })
    }
}

/** The phone's saved contact log, kept in the app's own file under [SavedListStore]'s rules. */
class ContactStore(file: File) : SavedListStore(file) {

    var contacts: List<Contact> = loadedRows().mapNotNull { it.toContact() }
        private set

    /** The id of the last deleted contact and where it was, for [undoDelete]; null when nothing was deleted. */
    internal var deleted: Pair<Contact, Int>? = null
        private set

    override fun readRows(array: JSONArray): List<JSONObject> =
        (0 until array.length()).mapNotNull { i -> array.optJSONObject(i) }

    /**
     * Puts [contact] in the list: appended when its id is new, replacing the one with the same id otherwise.
     * Returns the stored list, or throws when the phone cannot write. Runs under the shared lock, so an import
     * on its own thread cannot lose an Add made while it runs.
     */
    fun upsert(contact: Contact): List<Contact> = synchronized(writeLock) {
        val next = contacts.toMutableList()
        val at = next.indexOfFirst { it.id == contact.id }
        if (at >= 0) next[at] = contact else next.add(contact)
        store(next.map { it.toJson() })
        contacts = next
        contacts
    }

    /**
     * Removes the contact with [id], remembering it and its place so [undoDelete] puts it back where it was.
     */
    fun delete(id: String): List<Contact> = synchronized(writeLock) {
        val at = contacts.indexOfFirst { it.id == id }
        if (at < 0) return contacts
        deleted = contacts[at] to at
        val next = contacts.filterNot { it.id == id }
        store(next.map { it.toJson() })
        contacts = next
        contacts
    }

    /**
     * Brings back only what [delete] took away, at the place it had, leaving anything added since alone. The
     * whole old list is not restored, so a contact added after the delete survives the undo.
     */
    fun undoDelete(): List<Contact> = synchronized(writeLock) {
        val (lost, at) = deleted ?: return contacts
        deleted = null
        val next = contacts.toMutableList()
        val back = next.indexOfFirst { it.id == lost.id }
        if (back >= 0) next[back] = lost else next.add(at.coerceIn(0, next.size), lost)
        store(next.map { it.toJson() })
        contacts = next
        contacts
    }

    /** True when a delete can be undone. */
    fun canUndoDelete(): Boolean = deleted != null

    /**
     * Adds every contact of [read] that is not already here, by call, band, mode and minute. An id that
     * is already in the log is given a new one, so an older export cannot replace a contact edited since,
     * and the same id twice in one file cannot leave two rows with one key. Saves once.
     * Returns how many were added, and how many were already in the log.
     */
    fun importContacts(read: AdifRead): Pair<Int, Int> = synchronized(writeLock) {
        val next = contacts.toMutableList()
        var added = 0
        var already = 0
        for (c in read.contacts) {
            if (next.any { it.sameContactAs(c) }) { already++; continue }
            val fixed = if (next.any { it.id == c.id }) c.copy(id = newId()) else c
            next.add(fixed)
            added++
        }
        if (added > 0) {
            store(next.map { it.toJson() })
            contacts = next
        }
        added to already
    }
}

/** One saved row as a contact; a row without a call sign is skipped rather than shown empty. */
internal fun JSONObject.toContact(): Contact? {
    val call = optString("call").trim()
    if (call.isEmpty()) return null
    return Contact(
        id = optString("id"),
        timeUtc = optString("timeUtc"),
        call = call,
        band = optString("band"),
        mode = optString("mode"),
        sentReport = optString("sentReport"),
        receivedReport = optString("receivedReport"),
        name = optString("name"),
        note = optString("note"),
        freqMhz = optString("freq").takeIf { it.isNotBlank() },
        extra = optJSONArray("extra")?.let { a ->
            (0 until a.length()).mapNotNull { j ->
                val e = a.optJSONObject(j) ?: return@mapNotNull null
                e.optString("tag") to e.optString("value")
            }
        } ?: emptyList(),
    )
}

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
    fun sameContactAs(other: Contact): Boolean =
        call.equals(other.call, ignoreCase = true) && band.equals(other.band, ignoreCase = true) &&
            mode.equals(other.mode, ignoreCase = true) && minute() == other.minute()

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

/**
 * Reads the contacts file. A damaged file throws rather than yielding a half-read list, so the caller can
 * keep it aside and tell the person; nothing is overwritten.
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
            freqMhz = o.optString("freq").takeIf { it.isNotBlank() },
            extra = o.optJSONArray("extra")?.let { a ->
                (0 until a.length()).mapNotNull { j ->
                    val e = a.optJSONObject(j) ?: return@mapNotNull null
                    e.optString("tag") to e.optString("value")
                }
            } ?: emptyList(),
        )
    }
}

/** Writes [contacts] as a JSON array, ready for [readContacts]. */
fun writeContacts(contacts: List<Contact>): String =
    JSONArray().apply { contacts.forEach { put(it.toJson()) } }.toString()

/**
 * The phone's saved log. Every write goes through [writeKeepingBackup]-style recovery: the old bytes are read
 * first and put back if the new ones cannot be written, so a half-written file is never what the person sees.
 *
 * When the saved file cannot be read at all, it is copied aside (a fresh numbered name each time, so a second
 * damage does not overwrite the first) and [damaged] says so; [save] then refuses until that copy exists, so an
 * Add cannot quietly replace a file the person may still want.
 */
class ContactStore(internal val file: File) {

    var damaged: String? = null
        internal set

    /** The copy aside made for the damaged file, when there is one. */
    var damagedCopy: File? = null
        internal set

    var contacts: List<Contact> = load()
        private set

    /** The id of the last deleted contact and where it was, for [undoDelete]; null when nothing was deleted. */
    internal var deleted: Pair<Contact, Int>? = null
        private set

    /**
     * True while the damaged file's copy is not beside it, so [save] must refuse. A file in a folder that has
     * been removed still reports that it exists, so the folder is asked as well.
     */
    val needsDamagedCopy: Boolean
        get() {
            val copy = damagedCopy ?: return false
            return !copy.exists() || !(copy.parentFile?.isDirectory ?: false)
        }

    private fun load(): List<Contact> {
        if (!file.exists()) return emptyList()
        val text = runCatching { file.readText() }.getOrElse { markDamaged(); return emptyList() }
        return try {
            readContacts(text)
        } catch (e: Exception) {
            markDamaged()
            emptyList()
        }
    }

    /**
     * Copies the damaged file aside under a numbered name and records why. The copy is what makes [save]
     * safe again, so it happens before anything else is forgotten.
     */
    private fun markDamaged() {
        val copy = copyAside(file)
        damagedCopy = copy
        damaged = if (copy != null) {
            "The saved log could not be read, so nothing was changed. It was copied to ${copy.name}."
        } else {
            "The saved log could not be read, so nothing was changed, but a copy aside could not be made, so " +
                "saving stays refused until that is put right."
        }
    }

    /** The damaged file under `name.N.bak`, the lowest N that is free; null when the copy could not be made. */
    internal fun copyAside(target: File): File? {
        for (n in 1..99) {
            val copy = File(target.parentFile, target.name + ".$n.bak")
            if (copy.exists()) continue
            val done = runCatching {
                copy.writeBytes(target.readBytes())
            }.isSuccess
            return if (done) copy else null
        }
        return null
    }

    /**
     * Writes [list] over the file. Refuses while the damaged file's copy is missing, so an unreadable log is
     * never replaced by a fresh one.
     */
    private fun save(list: List<Contact>) {
        if (needsDamagedCopy) error("the saved log is damaged and its copy is missing, so saving is refused")
        val old = runCatching { file.readText() }.getOrNull()
        val tmp = File(file.parentFile, file.name + ".tmp")
        runCatching { tmp.writeText(writeContacts(list)) }.getOrElse { throw it }
        val moved = runCatching { tmp.renameTo(file) }.getOrElse { false }
        if (!moved) {
            // A rename over an existing file can fail where a delete does not: replace through the temp.
            if (!file.delete() || !tmp.renameTo(file)) {
                if (old != null) {
                    runCatching { file.writeText(old) }
                }
                tmp.delete()
                error("the log could not be saved")
            }
        }
        tmp.delete()
        damaged = null
        damagedCopy = null
    }

    /**
     * Puts [contact] in the list: appended when its id is new, replacing the one with the same id otherwise.
     * Returns the stored list, or throws when the phone cannot write.
     */
    fun upsert(contact: Contact): List<Contact> {
        val next = contacts.toMutableList()
        val at = next.indexOfFirst { it.id == contact.id }
        if (at >= 0) next[at] = contact else next.add(contact)
        save(next)
        contacts = next
        return contacts
    }

    /**
     * Removes the contact with [id], remembering it and its place so [undoDelete] puts it back where it was.
     */
    fun delete(id: String): List<Contact> {
        val at = contacts.indexOfFirst { it.id == id }
        if (at < 0) return contacts
        deleted = contacts[at] to at
        val next = contacts.filterNot { it.id == id }
        save(next)
        contacts = next
        return contacts
    }

    /**
     * Brings back only what [delete] took away, at the place it had, leaving anything added since alone. The
     * whole old list is not restored, so a contact added after the delete survives the undo.
     */
    fun undoDelete(): List<Contact> {
        val (lost, at) = deleted ?: return contacts
        deleted = null
        val next = contacts.toMutableList()
        val back = next.indexOfFirst { it.id == lost.id }
        if (back >= 0) next[back] = lost else next.add(at.coerceIn(0, next.size), lost)
        save(next)
        contacts = next
        return contacts
    }

    /** True when a delete can be undone. */
    fun canUndoDelete(): Boolean = deleted != null

    /** A copy with [contact] added or replaced, saved to the file. Throws when the file cannot be written. */
    fun withUpsert(contact: Contact): ContactStore {
        val next = seed()
        next.upsert(contact)
        return next
    }

    /** A copy with [id] removed, remembering it so the delete can be undone. */
    fun withDelete(id: String): ContactStore {
        val next = seed()
        next.delete(id)
        return next
    }

    /** A copy with the last delete brought back. */
    fun withUndo(): ContactStore {
        val next = seed()
        next.undoDelete()
        return next
    }

    /**
     * Adds every contact of [read] that is not already here, by call, band, mode and minute. An id that
     * is already in the log is given a new one, so an older export cannot replace a contact edited since,
     * and the same id twice in one file cannot leave two rows with one key. Saves once.
     * Returns how many were added, and how many were already in the log.
     */
    fun importContacts(read: AdifRead): Pair<Int, Int> {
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
            save(next)
            contacts = next
        }
        return added to already
    }

    private fun seed(): ContactStore {
        val next = ContactStore(file)
        next.contacts = contacts
        next.damaged = damaged
        next.damagedCopy = damagedCopy
        next.deleted = deleted
        return next
    }
}

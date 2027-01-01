package com.billmongan.galena.companion.net

import com.billmongan.galena.companion.log.SavedListStore
import org.json.JSONObject
import java.io.File
import java.util.UUID

/** Whether a net is open or closed. */
enum class NetStatus { IN, CLOSED }

/**
 * A net: a name, the frequency it meets on as text, the start time in UTC and the end once it is closed.
 *
 * [startedUtc] is `yyyy-MM-dd HH:mm` in UTC; [endedUtc] is null while the net is open.
 */
data class Net(
    val name: String = "",
    val frequency: String = "",
    val startedUtc: String = "",
    val endedUtc: String? = null,
)

/**
 * One check-in, numbered in the order it arrived. [number] never changes after a delete.
 *
 * [call] is upper case and trimmed. [traffic] says whether the station had traffic, with [note] for it.
 * [status] is one of "in", "short time" or "left".
 */
data class NetCheckIn(
    val id: String = UUID.randomUUID().toString(),
    val number: Int = 0,
    val call: String,
    val name: String = "",
    val location: String = "",
    val traffic: Boolean = false,
    val note: String = "",
    val status: String = "in",
    val timeUtc: String = "",
    /** True when the person meant to check this call in again, though it is already there. */
    val allowRepeat: Boolean = false,
) {
    /** The same check-in in the contact log's own shape: the call, the name and the time, nothing invented. */
    fun toContact(): com.billmongan.galena.companion.log.Contact =
        com.billmongan.galena.companion.log.Contact(
            id = id,
            timeUtc = timeUtc,
            call = call,
            band = "",
            mode = "",
            sentReport = "",
            receivedReport = "",
            name = name,
        )
}

/** Writes one check-in as JSON. */
private fun NetCheckIn.toJson(): JSONObject = JSONObject().apply {
    put("id", id)
    put("number", number)
    put("call", call)
    put("name", name)
    put("location", location)
    put("traffic", traffic)
    put("note", note)
    put("status", status)
    put("timeUtc", timeUtc)
}

/** Reads one check-in from a row. */
private fun JSONObject.toCheckIn(): NetCheckIn = NetCheckIn(
    id = optString("id").ifEmpty { UUID.randomUUID().toString() },
    number = optInt("number"),
    call = optString("call").trim().uppercase(),
    name = optString("name"),
    location = optString("location"),
    traffic = optBoolean("traffic"),
    note = optString("note"),
    status = optString("status").ifEmpty { "in" },
    timeUtc = optString("timeUtc"),
)

/** Reads the net's own fields from the file's first row. */
private fun JSONObject.toNet(): Net = Net(
    name = optString("name"),
    frequency = optString("frequency"),
    startedUtc = optString("startedUtc"),
    endedUtc = optString("endedUtc").takeIf { it.isNotEmpty() && it != "null" },
)

/**
 * A net and its check-ins, saved as one JSON array under [SavedListStore]'s rules: an unreadable file is
 * copied aside and saving refuses until the copy exists, every change shares one lock, and each write goes to
 * a temp file and is renamed over.
 *
 * The first row holds the net itself, the rest are check-ins.
 */
class NetStore(file: File, initial: Net = Net()) : SavedListStore(file) {

    var net: Net = initial
        private set

    /** What the last action said, for the screen; null when there is nothing to report. */
    var message: String? = null
        private set

    /** The net's own row, which the file's first row holds. */
    private fun netRow(net: Net = this.net): JSONObject = JSONObject().apply {
        put("name", net.name)
        put("frequency", net.frequency)
        put("startedUtc", net.startedUtc)
        put("endedUtc", net.endedUtc)
    }

    /** The rows as they are saved: the net's own row first, then the check-ins. */
    private fun saveRows(checkIns: List<NetCheckIn>): List<JSONObject> =
        listOf(netRow()) + checkIns.map { it.toJson() }

    var checkIns: List<NetCheckIn> = emptyList()
        private set

    init {
        // readRows has already run by the time this body does; pick the net up from the loaded rows.
        val rows = loadedRows()
        if (rows.isNotEmpty()) {
            net = rows.first().toNet()
            checkIns = rows.drop(1).map { it.toCheckIn() }
        }
    }

    /** True when the net is open. */
    val status: NetStatus get() = if (net.endedUtc == null) NetStatus.IN else NetStatus.CLOSED

    /**
     * Adds a check-in, numbered after the highest there. A call already checked in is refused and said, unless
     * [NetCheckIn.allowRepeat] is set on purpose. Returns the stored check-in, or null when it was refused.
     */
    fun checkIn(entry: NetCheckIn, timeUtc: String = ""): NetCheckIn? = synchronized(writeLock) {
        val call = entry.call.trim().uppercase()
        if (!entry.allowRepeat && checkIns.any { it.call.equals(call, ignoreCase = true) }) {
            message = "$call already checked in."
            return null
        }
        val next = checkIns + entry.copy(
            number = (checkIns.maxOfOrNull { it.number } ?: 0) + 1,
            call = call,
            timeUtc = timeUtc.ifEmpty { entry.timeUtc },
        )
        commit(next)
        message = null
        checkIns.last()
    }

    /** Replaces the check-in with [id]; the number and the order do not change. The call is upper case and
     *  trimmed, as [checkIn] makes it, so an edit cannot leave a call a new check-in would not match. */
    fun edit(id: String, changed: NetCheckIn): List<NetCheckIn> = synchronized(writeLock) {
        val at = checkIns.indexOfFirst { it.id == id }
        if (at < 0) return checkIns
        val next = checkIns.toMutableList()
        next[at] = changed.copy(number = checkIns[at].number, call = changed.call.trim().uppercase())
        commit(next)
        checkIns
    }

    /** Removes the check-in with [id], remembering it and its place so [undoDelete] can put it back. */
    fun delete(id: String): List<NetCheckIn> = synchronized(writeLock) {
        val at = checkIns.indexOfFirst { it.id == id }
        if (at < 0) return checkIns
        deleted = checkIns[at] to at
        val next = checkIns.filterNot { it.id == id }
        commit(next)
        checkIns
    }

    /** Brings back the last deleted check-in at its place, leaving later ones alone. */
    fun undoDelete(): List<NetCheckIn> = synchronized(writeLock) {
        val (lost, at) = deleted ?: return checkIns
        deleted = null
        val next = checkIns.toMutableList()
        next.add(at.coerceIn(0, next.size), lost)
        commit(next)
        checkIns
    }

    /** The last deleted check-in and where it was, for [undoDelete]. */
    internal var deleted: Pair<NetCheckIn, Int>? = null
        private set

    /** True when a delete can be undone. */
    val canUndoDelete: Boolean get() = deleted != null

    /** Closes the net, setting its end time. */
    fun close(timeUtc: String = ""): Net = synchronized(writeLock) {
        val end = timeUtc.ifEmpty { nowUtc() }
        net = net.copy(endedUtc = end)
        store(saveRows(checkIns))
        net
    }

    /** Opens the net again, clearing the end time. */
    fun reopen(): Net = synchronized(writeLock) {
        net = net.copy(endedUtc = null)
        store(saveRows(checkIns))
        net
    }

    /** Sets the net's name, frequency and start before it opens, with no check-ins carried over from a closed one. */
    fun start(name: String, frequency: String, startedUtc: String): Net = synchronized(writeLock) {
        val fresh = status == NetStatus.CLOSED
        val next = Net(name = name, frequency = frequency, startedUtc = startedUtc)
        val rows = if (fresh) emptyList() else checkIns
        store(listOf(netRow(next)) + rows.map { it.toJson() })
        net = next
        checkIns = rows
        message = null
        if (fresh) deleted = null
        net
    }

    private fun commit(next: List<NetCheckIn>) {
        store(saveRows(next))
        checkIns = next
    }

    /** True when a write could not be done; used by tests and by the screen's error path. */
    fun saveFails(): Boolean =
        runCatching { checkIn(NetCheckIn(call = "N0TEST", allowRepeat = true)) }.isFailure

    /** The whole net as readable text, one check-in per line. */
    fun toText(): String = buildString {
        append("Net: ${net.name}\n")
        append("Frequency: ${net.frequency}\n")
        append("Started: ${net.startedUtc} UTC\n")
        append("Ended: ${net.endedUtc ?: "still in session"} UTC\n")
        for (c in checkIns) {
            append("${c.number} ${c.call}")
            if (c.name.isNotEmpty()) append(" ${c.name}")
            if (c.location.isNotEmpty()) append(" ${c.location}")
            append(" ${c.timeUtc} ${c.status}")
            if (c.traffic) append(" traffic: ${c.note}")
            append("\n")
        }
    }

    /** The same as CSV rows: a header, then one row per check-in. */
    fun toCsvRows(): List<String> {
        val header = listOf("Number", "Call", "Name", "Location", "Traffic", "Note", "Status", "Time UTC")
        return listOf(csvRow(header)) + checkIns.map {
            csvRow(listOf(it.number.toString(), it.call, it.name, it.location, if (it.traffic) "yes" else "no", it.note, it.status, it.timeUtc))
        }
    }

    companion object {
        /** The current minute in UTC, `yyyy-MM-dd HH:mm`. */
        fun nowUtc(): String =
            java.text.SimpleDateFormat("yyyy-MM-dd HH:mm", java.util.Locale.US).apply {
                timeZone = java.util.TimeZone.getTimeZone("UTC")
            }.format(java.util.Date())

        internal fun csvRow(cells: List<String>): String = cells.joinToString(",") { csvCell(it) }

        /** Quotes what CSV would break and prefixes a formula-looking cell with an apostrophe. */
        internal fun csvCell(cell: String): String {
            var v = cell
            if (v.isNotEmpty() && v[0] in "=+-@") v = "'" + v
            val needsQuote = v.contains(',') || v.contains('"') || v.contains('\n') || v.contains('\r')
            return if (needsQuote) "\"" + v.replace("\"", "\"\"") + "\"" else v
        }
    }
}

package com.billmongan.galena.companion.log

/**
 * ADIF, the log interchange format. One record per contact, one `<FIELD:length>value` line each, then `EOR`.
 *
 * Lengths are **bytes**, not characters: a name with an accent is counted in UTF-8 bytes, which is what a
 * reading program checks. Every tag this app does not read is carried on the contact's [Contact.extra] and
 * written back, so an import followed by an export loses nothing.
 */
internal const val ADIF_HEADER = "Galena companion contact log\n<adif_ver:5>3.1.4\n<eoh>\n"

/** The tags [writeAdif] writes itself, so a round trip keeps everything else. */
internal val KNOWN_ADIF_TAGS = setOf(
    "call", "qso_date", "time_on", "band", "mode", "rst_sent", "rst_rcvd", "name", "notes", "galena_id",
)

/** One field of an ADIF record: its tag and value. */
private data class Field(val tag: String, val value: String)

/** What reading one ADIF file found. [skipped] names the records refused, by number; they are not contacts. */
data class AdifRead(
    val contacts: List<Contact>,
    /** Records that could not be read, as `record 3: <why>`. */
    val skipped: List<String>,
    /** Records dropped because another had the same call, band, mode and minute. */
    val duplicates: Int,
)

/** True when [text] starts like an ADIF file rather than some other text. */
fun looksLikeAdif(text: String): Boolean =
    text.startsWith(ADIF_HEADER) || Regex("(?i)<adif_ver:\\d+>").containsMatchIn(text.take(200))

/** Writes [contacts] as ADIF text, with the app's header and any extra fields each carries. */
fun writeAdif(contacts: List<Contact>): String = buildString {
    append(ADIF_HEADER)
    for (c in contacts) {
        put(c.call, "call")
        put(qsoDate(c.timeUtc), "qso_date")
        put(timeOn(c.timeUtc), "time_on")
        put(c.band, "band")
        put(c.mode, "mode")
        if (c.sentReport.isNotEmpty()) put(c.sentReport, "rst_sent")
        if (c.receivedReport.isNotEmpty()) put(c.receivedReport, "rst_rcvd")
        if (c.name.isNotEmpty()) put(c.name, "name")
        if (c.note.isNotEmpty()) put(c.note, "notes")
        put(c.id, "galena_id")
        for ((tag, value) in c.extra) put(value, tag)
        append("<eor>\n")
    }
}

private fun StringBuilder.put(value: String, tag: String) {
    if (value.isEmpty()) return
    append('<').append(tag).append(':').append(value.toByteArray(Charsets.UTF_8).size).append('>')
    append(value).append('\n')
}

/** Reads ADIF text, carrying every unknown tag through on the contact's extras. */
fun readAdif(text: String): AdifRead {
    val body = text.substringAfter("<eoh>", text)
    val contacts = ArrayList<Contact>()
    val skipped = ArrayList<String>()
    val seen = HashSet<String>()
    var duplicates = 0
    var number = 0
    for (chunk in splitRecords(body)) {
        number++
        val fields = ArrayList<Field>()
        var bad: String? = null
        val bytes = chunk.toByteArray(Charsets.UTF_8)
        var at = 0
        while (at < bytes.size) {
            if (bytes[at] != '<'.code.toByte()) { at++; continue }
            val close = indexOf(bytes, '>', at)
            if (close < 0) { bad = "a field header was never closed"; break }
            val header = String(bytes, at + 1, close - at - 1, Charsets.US_ASCII)
            val colon = header.indexOf(':')
            when {
                header.equals("eor", true) -> { at = close + 1; continue }
                header.equals("eoh", true) -> { at = close + 1; continue }
                colon <= 0 -> { bad = "a field header had no name or length"; break }
                else -> {
                    val tag = header.substring(0, colon).lowercase()
                    val len = header.substring(colon + 1).toIntOrNull()
                    if (len == null || len < 0) { bad = "the length of $tag was not a number"; break }
                    val from = close + 1
                    if (bytes.size < from + len) { bad = "$tag said $len bytes but the record ended"; break }
                    // Exactly len bytes, decoded as UTF-8, so a character is never cut in half.
                    fields.add(Field(tag, String(bytes, from, len, Charsets.UTF_8)))
                    at = from + len
                }
            }
        }
        if (bad != null) { skipped.add("record $number: $bad"); continue }
        val value = { tag: String -> fields.firstOrNull { it.tag == tag }?.value.orEmpty() }
        val call = value("call").trim()
        if (call.isEmpty()) { skipped.add("record $number: no call sign"); continue }
        val timeUtc = joinTime(value("qso_date"), value("time_on"))
        val contact = Contact(
            id = value("galena_id").ifEmpty { newId() },
            timeUtc = timeUtc,
            call = call,
            band = value("band"),
            mode = value("mode"),
            sentReport = value("rst_sent"),
            receivedReport = value("rst_rcvd"),
            name = value("name"),
            note = value("notes"),
            extra = fields.filter { it.tag !in KNOWN_ADIF_TAGS }.map { it.tag to it.value },
        )
        // A duplicate is the same call, band, mode and minute: skipped and counted, not stored twice.
        if (!seen.add(contact.key())) { duplicates++; continue }
        contacts.add(contact)
    }
    return AdifRead(contacts, skipped, duplicates)
}

/** Splits ADIF text into the chunks between `<eor>` markers. */
private fun splitRecords(body: String): List<String> {
    val out = ArrayList<String>()
    var at = 0
    while (true) {
        val end = body.indexOf("<eor>", at, ignoreCase = true)
        if (end < 0) {
            if (body.substring(at).isNotBlank()) out.add(body.substring(at))
            break
        }
        out.add(body.substring(at, end))
        at = end + 5
    }
    return out
}

private fun indexOf(bytes: ByteArray, c: Char, from: Int): Int {
    val b = c.code.toByte()
    for (i in from until bytes.size) if (bytes[i] == b) return i
    return -1
}

/** `20260102` and `0304` as `2026-01-02 03:04`; either part of the wrong shape stays blank. */
internal fun joinTime(date: String, time: String): String {
    val d = if (date.length == 8 && date.all { it.isDigit() }) {
        "${date.substring(0, 4)}-${date.substring(4, 6)}-${date.substring(6, 8)}"
    } else ""
    val t = if (time.length == 4 && time.all { it.isDigit() }) {
        "${time.substring(0, 2)}:${time.substring(2, 4)}"
    } else ""
    return listOf(d, t).filter { it.isNotEmpty() }.joinToString(" ")
}

/** `2026-01-02 03:04` as ADIF's `20260102`, or empty when it is not that shape. */
internal fun qsoDate(timeUtc: String): String =
    if (timeUtc.length >= 10 && timeUtc[4] == '-' && timeUtc[7] == '-') timeUtc.substring(0, 10).replace("-", "") else ""

/** `2026-01-02 03:04` as ADIF's `0304`, or empty when it is not that shape. */
internal fun timeOn(timeUtc: String): String =
    if (timeUtc.length == 16 && timeUtc[10] == ' ') timeUtc.substring(11).replace(":", "") else ""

private fun newId(): String = java.util.UUID.randomUUID().toString()

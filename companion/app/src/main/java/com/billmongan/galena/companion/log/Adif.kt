package com.billmongan.galena.companion.log

/**
 * ADIF, the log interchange format 3.1.4. One record per contact: `<TAG:length>value` lines, then `EOR`.
 *
 * This reader takes what other log programs actually write, not only our own export:
 * - lengths are **bytes**, so a non-ASCII name counts its UTF-8 bytes;
 * - headers are matched without regard to case, including `<EOH>` and `<EOR>`;
 * - a typed field (`<CALL:6:S>N0CALL`) carries its type after the length, which is skipped;
 * - `TIME_ON` may be 4 or 6 digits, and the seconds are kept for export;
 * - tags and values are read by length across the whole body, so a literal `<eor>` inside a note does not
 *   split a record, and CRLF line endings leave no stray carriage return on a value.
 *
 * Every tag this app does not know rides along on [Contact.extra], so an import followed by an export loses
 * nothing.
 */
internal const val ADIF_HEADER = "Galena companion contact log\n<adif_ver:3>3.1.4\n<eoh>\n"

/** The tags [writeAdif] writes itself, so a round trip keeps everything else. */
internal val KNOWN_ADIF_TAGS = setOf(
    "call", "qso_date", "time_on", "band", "mode", "submode", "rst_sent", "rst_rcvd", "name", "notes",
    "freq", "galena_id",
)

/**
 * ADIF 3.1.4 modes. The value is the SUBMODE to write under MODE:DIGITALVOICE for a digital voice
 * system, or null for a mode that is its own MODE. Anything not listed stays as it was.
 */
private val ADIF_MODES = mapOf(
    "am" to null, "arrlrtty" to null, "atv" to null, "chipper" to null, "cluay" to null,
    "contestia" to null, "cw" to null, "domino" to null, "dpmr" to null, "dxatv" to null,
    "faxes" to null, "fm" to null, "fsk31" to null, "ft4" to null, "hellschreiber" to null,
    "hfsk" to null, "iriger" to null, "ism" to null, "jt6m" to null, "jt9" to null, "jt44" to null,
    "mfsk" to null, "mt63" to null, "olivia" to null, "opera" to null, "pac" to null, "pax" to null,
    "pkt" to null, "psk" to null, "psk31" to null, "q15" to null, "qra64" to null, "ros" to null,
    "rtty" to null, "ssb" to null, "sstv" to null, "t10" to null, "thor" to null, "throb" to null,
    "tor" to null, "v4" to null, "voip" to null, "winlink" to null, "wspr" to null,
    // Digital voice systems, written as MODE:DIGITALVOICE with their SUBMODE.
    "dmr" to "DMR", "c4fm" to "C4FM", "dstar" to "DSTAR", "nxdn" to "NXDN",
    "p25" to "P25", "ysf" to "YSF", "m17" to "M17",
)

/** Bands ADIF names, and the screen form this app shows. */
private val ADIF_BANDS = mapOf(
    "2190m" to "2190 m", "630m" to "630 m", "560m" to "560 m", "160m" to "160 m", "80m" to "80 m",
    "60m" to "60 m", "40m" to "40 m", "30m" to "30 m", "20m" to "20 m", "17m" to "17 m", "15m" to "15 m",
    "12m" to "12 m", "10m" to "10 m", "6m" to "6 m", "4m" to "4 m", "2m" to "2 m", "1.25m" to "1.25 m",
    "70cm" to "70 cm", "33cm" to "33 cm", "23cm" to "23 cm", "13cm" to "13 cm", "9cm" to "9 cm",
    "6cm" to "6 cm", "3cm" to "3 cm", "1.25cm" to "1.25 cm", "6mm" to "6 mm", "4mm" to "4 mm",
    "2.5mm" to "2.5 mm", "2mm" to "2 mm", "1mm" to "1 mm",
)

/** What reading one ADIF file found. [skipped] names the records refused, by number. */
data class AdifRead(
    val contacts: List<Contact>,
    /** Records that could not be read, as `record 3: <why>`, first five only from the screen. */
    val skipped: List<String>,
    /** Records dropped because another had the same call, band, mode and minute. */
    val duplicates: Int,
    /** Contacts already in the log when imported, counted with the duplicates. */
    val alreadyThere: Int,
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
        val mhz = c.freqMhz?.trim()
        if (!mhz.isNullOrEmpty()) put(mhz, "freq")
        put(adifBand(c.band), "band")
        for ((tag, value) in adifMode(c.mode)) put(value, tag)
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

/**
 * `MODE` and `SUBMODE` for a contact's mode. A digital voice system goes out as MODE:DIGITALVOICE
 * with its SUBMODE, as ADIF 3.1.4 writes it; everything else is the name upper-case. An unknown mode
 * still goes out as it was.
 */
internal fun adifMode(mode: String): List<Pair<String, String>> {
    val key = mode.trim().lowercase()
    val sub = ADIF_MODES[key] ?: return listOf("mode" to mode.uppercase())
    return if (sub == null) listOf("mode" to key.uppercase()) else listOf("mode" to "DIGITALVOICE", "submode" to sub)
}

/** The band as ADIF spells it, so another program can read it: `2 m` becomes `2m`. */
internal fun adifBand(band: String): String {
    val key = band.trim().lowercase().replace(" ", "")
    // The stored form is what the screen shows ("2 m"); ADIF wants "2m".
    return key
}

/** A single ADIF field read from a file: the tag and its value. */
private data class Field(val tag: String, val value: String)

/** One record's outcome: a contact, or why it could not be one. */
private data class Parsed(val contact: Contact?, val skip: String?)

/**
 * Reads ADIF text, carrying every unknown tag through on the contact's extras.
 *
 * One pass over the body after `<eoh>`: a header is `<name:length>` optionally followed by `:type`, then exactly
 * that many bytes of value. `<eor>` is recognized only where a header could start, so a marker inside a value (a
 * note saying "heard <eor>") does not end its record, while a marker after a value does. CRLF endings leave no
 * carriage return on a value.
 */
fun readAdif(text: String): AdifRead {
    val bytes = dropHeader(text).toByteArray(Charsets.UTF_8)
    var at = 0
    val contacts = ArrayList<Contact>()
    val skipped = ArrayList<String>()
    val seen = HashSet<String>()
    var duplicates = 0
    var number = 0
    while (at < bytes.size) {
        val startOfRecord = at
        // Skip to the next thing that looks like a header; a bare <eor> between records is skipped too.
        if (!isHeaderStart(bytes, at)) { at++; continue }
        number++
        val fields = ArrayList<Field>()
        var bad: String? = null
        /** The end of this record's `<eor>`, when the reader reaches one. */
        var end = -1
        var steps = 0
        while (at < bytes.size) {
            // A damaged record must never spin: a bounded number of steps per record, and one byte of
            // progress each time, ends it instead of growing the lists without limit.
            if (++steps > bytes.size + 8) { bad = "record $number: the record could not be read"; break }
            val before = at
            if (!isHeaderStart(bytes, at)) {
                if (startsWithMarker(bytes, at, "<eor>")) { end = at + 5; break }
                at++
                continue
            }
            val close = headerEnd(bytes, at)
            if (close < 0) { bad = "record $number: a field header was never closed"; break }
            val header = String(bytes, at + 1, close - at - 1, Charsets.US_ASCII)
            val colon = header.indexOf(':')
            if (colon <= 0) { bad = "record $number: a field header had no name or length"; break }
            val tag = header.substring(0, colon).lowercase()
            // `<CALL:6:S>N0CALL`: what follows the length is the ADIF type, which this app does not use.
            val len = header.substring(colon + 1).substringBefore(':').toIntOrNull()
            if (len == null || len < 0) {
                bad = "record $number: the length of $tag was not a number"
                break
            }
            val start = close + 1
            // Compared against the room left, so a length near Int.MAX_VALUE cannot overflow start + len.
            if (len > bytes.size - start) {
                bad = "record $number: $tag said $len bytes but the record ended"
                break
            }
            // Exactly len bytes, decoded as UTF-8, so a character is never cut in half.
            var value = String(bytes, start, len, Charsets.UTF_8)
            if (value.endsWith("\r")) value = value.dropLast(1)
            fields.add(Field(tag, value))
            at = start + len
            if (at <= before) { bad = "record $number: a field did not advance"; break }
        }
        if (bad != null) {
            // Counted once and left behind whole: skipping to the record's own <eor> keeps its later fields
            // from being read as a fresh record, and the record after it still reads.
            skipped.add(bad)
            at = when {
                end >= 0 -> end
                else -> eorEnd(bytes, at).takeIf { it >= 0 } ?: (at + 1)
            }
            continue
        }
        if (end >= 0) at = end
        val parsed = contactOf(fields, number)
        if (parsed.skip != null) {
            skipped.add(parsed.skip!!)
            if (end >= 0) at = end
            continue
        }
        val c = parsed.contact!!
        val key = duplicateKey(c)
        if (key == null || seen.add(key)) contacts.add(c) else duplicates++
    }
    return AdifRead(contacts, skipped, duplicates, 0)
}

/** Turns the fields of one record into a contact, or says why it cannot be one. */
private fun contactOf(fields: List<Field>, number: Int): Parsed {
    val value = { tag: String -> fields.firstOrNull { it.tag == tag }?.value.orEmpty() }
    val call = value("call").trim()
    if (call.isEmpty()) return Parsed(null, "record $number: no call sign")
    return Parsed(
        Contact(
            id = value("galena_id").ifEmpty { newId() },
            timeUtc = joinTime(value("qso_date"), value("time_on")),
            call = call,
            band = screenBand(value("band")),
            mode = readMode(value("mode"), value("submode")),
            freqMhz = hertzToMhz(value("freq")),
            sentReport = value("rst_sent"),
            receivedReport = value("rst_rcvd"),
            name = value("name"),
            note = value("notes"),
            extra = fields.filter { it.tag !in KNOWN_ADIF_TAGS }.map { it.tag to it.value },
        ),
        null,
    )
}

/** True when [at] begins a `<tag:length>` header: a letter name, a colon and digits. */
private fun isHeaderStart(bytes: ByteArray, at: Int): Boolean {
    if (at >= bytes.size || bytes[at] != '<'.code.toByte()) return false
    // ADIF tag names carry letters, digits and underscores: `time_on`, `qso_date`. What follows the colon need
    // not be digits: a damaged header (`<call:six>`) still starts a record, so it can be reported by number.
    var i = at + 1
    while (i < bytes.size && bytes[i].toInt().toChar().let { it.isLetterOrDigit() || it == '_' }) i++
    if (i == at + 1 || i >= bytes.size || bytes[i] != ':'.code.toByte()) return false
    var j = i + 1
    while (j < bytes.size && bytes[j] != '>'.code.toByte()) j++
    return j < bytes.size && j > i + 1
}

private fun startsWithMarker(bytes: ByteArray, at: Int, marker: String): Boolean {
    for (k in marker.indices) {
        if (at + k >= bytes.size) return false
        if (bytes[at + k].toInt().toChar().lowercaseChar() != marker[k].lowercaseChar()) return false
    }
    return true
}

/** The next `>` at or after [from], or -1. */
private fun headerEnd(bytes: ByteArray, from: Int): Int {
    for (i in from until bytes.size) if (bytes[i] == '>'.code.toByte()) return i
    return -1
}

/** The end of the `<eor>` at or after [from], or -1; used to leave a damaged record behind whole. */
private fun eorEnd(bytes: ByteArray, from: Int): Int {
    for (i in from until bytes.size) {
        if (startsWithMarker(bytes, i, "<eor>")) return i + 5
    }
    return -1
}

/** Reads an ADIF file, reporting a damaged record by number rather than throwing. */
internal fun runAdif(text: String): AdifRead =
    try {
        readAdif(text)
    } catch (e: Exception) {
        AdifRead(emptyList(), listOf("the file could not be read as ADIF"), 0, 0)
    }

/** Everything after `<eoh>`, matched without regard to case; the whole text when there is none. */
internal fun dropHeader(text: String): String {
    val at = Regex("(?i)<eoh>").find(text)?.range?.last ?: return text
    return text.substring(at + 1)
}

/** The mode to show: an ADIF `SUBMODE` wins, otherwise the `MODE` name, otherwise what was written. */
internal fun readMode(mode: String, submode: String): String {
    if (submode.isNotBlank()) return submode.uppercase()
    val m = mode.trim()
    // MODE:DIGITALVOICE with no SUBMODE keeps its own name; anything else stays as written.
    if (m.equals("DIGITALVOICE", true)) return "DIGITALVOICE"
    return m.ifBlank { "" }
}

/** `2m` on the screen as `2 m`; anything unknown stays as it came, minus spaces. */
internal fun screenBand(band: String): String {
    val key = band.trim().lowercase().replace(" ", "")
    return ADIF_BANDS[key] ?: band.trim().replace(" ", "")
}

/** ADIF `freq` is MHz; the screen and store keep the whole number as a decimal string. */
internal fun hertzToMhz(freq: String): String? {
    val t = freq.trim()
    if (t.isEmpty()) return null
    return t.toDoubleOrNull()?.let { trimNumber(it) }
}

/** A MHz value without a trailing `.0` or zeros. */
internal fun trimNumber(v: Double): String =
    if (v == Math.floor(v)) v.toLong().toString() else String.format(java.util.Locale.US, "%s", v).trimEnd('0').trimEnd('.')

/**
 * The duplicate key: same call, band, mode and minute, all compared without case. A contact with no valid
 * minute has no key of its own, so it is never counted as a duplicate of another.
 */
internal fun duplicateKey(c: Contact): String? {
    val minute = c.minute() ?: return null
    return listOf(c.call.lowercase(), c.band.lowercase(), c.mode.lowercase(), minute).joinToString("|")
}

/** `20260102` and `0304` or `030415` as `2026-01-02 03:04`; a wrong shape leaves that part blank. */
internal fun joinTime(date: String, time: String): String {
    val d = if (date.length == 8 && date.all { it.isDigit() }) {
        "${date.substring(0, 4)}-${date.substring(4, 6)}-${date.substring(6, 8)}"
    } else ""
    val t = when (time.length) {
        4 -> if (time.all { it.isDigit() }) "${time.substring(0, 2)}:${time.substring(2, 4)}" else ""
        6 -> if (time.all { it.isDigit() }) {
            "${time.substring(0, 2)}:${time.substring(2, 4)}:${time.substring(4, 6)}"
        } else ""
        else -> ""
    }
    return listOf(d, t).filter { it.isNotEmpty() }.joinToString(" ")
}

/** `2026-01-02 03:04[:15]` as ADIF's `20260102`, or empty when it is not that shape. */
internal fun qsoDate(timeUtc: String): String =
    if (timeUtc.length >= 10 && timeUtc[4] == '-' && timeUtc[7] == '-') timeUtc.substring(0, 10).replace("-", "") else ""

/** `2026-01-02 03:04[:15]` as ADIF's `0304` or `030415`, or empty when it is not that shape. */
internal fun timeOn(timeUtc: String): String {
    val t = timeUtc.drop(11)
    return when (t.length) {
        5 -> t.replace(":", "")
        8 -> t.replace(":", "")
        else -> ""
    }
}

internal fun newId(): String = java.util.UUID.randomUUID().toString()

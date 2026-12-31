package com.billmongan.galena.companion.channels

import org.json.JSONArray
import org.json.JSONObject
import java.util.Locale

/**
 * CHIRP's CSV, read and written exactly as `shared/channels/channels.mjs` does: the same columns, the same refusals
 * and the same row numbers, so a file moved between this app, the web page and CHIRP itself comes back unchanged.
 */
object ChirpCsv {

    /** CHIRP's own column order. A reader takes any subset by name; a writer always writes all twenty one. */
    val COLUMNS = listOf(
        "Location", "Name", "Frequency", "Duplex", "Offset", "Tone", "rToneFreq", "cToneFreq",
        "DtcsCode", "DtcsPolarity", "RxDtcsCode", "CrossMode", "Mode", "TStep", "Skip", "Power",
        "Comment", "URCALL", "RPT1CALL", "RPT2CALL", "DVCODE",
    )

    private val MODES_FROM = linkedMapOf(
        "" to "FM", "FM" to "FM", "NFM" to "NFM", "AM" to "AM", "WFM" to "WFM", "USB" to "USB",
        "LSB" to "LSB", "CW" to "CW", "DMR" to "DMR", "P25" to "P25", "NXDN" to "NXDN96",
        "NXDN4800" to "NXDN48", "NXDN9600" to "NXDN96", "YSF" to "YSF", "M17" to "M17",
        "DSTAR" to "DSTAR",
    )

    private val DUPLEX = listOf("", "-", "+", "split", "off")
    private val SKIP = listOf("", "S")
    private val CROSS = listOf(
        "", "Tone->Tone", "Tone->", "->Tone", "DTCS->", "->DTCS", "Tone->DTCS", "DTCS->Tone", "DTCS->DTCS",
    )

    /** CHIRP's power text to the file's level. CHIRP writes watts for many radios; that text is kept, not guessed. */
    private val POWER_FROM = mapOf(
        "50W" to "radio", "L" to "low", "M" to "mid", "H" to "high",
        "LOW" to "low", "MID" to "mid", "HIGH" to "high",
    )

    /** The file's level to CHIRP's column text. */
    private val POWER_TO = mapOf("radio" to "50W", "low" to "L", "mid" to "M", "high" to "H")

    /** CHIRP spells these two modes differently; without this they would never round-trip. */
    private val MODES_TO = mapOf("NXDN48" to "NXDN4800", "NXDN96" to "NXDN9600")

    private const val DCS_CODE = "^[0-7]{3}$"

    /// One row's refusal, naming the row, the column and the value as `JSON.stringify` shows it. CHIRP counts rows
    /// from 1 with the header first, so a data row is 2 or more.
    private fun bad(row: Int, column: String, value: Any?, want: String): Nothing {
        val shown = if (value is String) jsonQuote(value) else "undefined"
        throw IllegalArgumentException("row $row: $column $shown is not $want")
    }

    /**
     * Reads CHIRP's CSV into a channel file. Every row becomes a channel and each one is checked, so a row that
     * reads into a bad channel is refused rather than written.
     */
    fun fromChirpCsv(text: String): JSONObject {
        val body = splitCsv(text)
        val channels = JSONArray()
        for ((i, r) in body.withIndex()) {
            val at = i + 2
            val rx = hertz(r["Frequency"])
            if (rx == null || rx <= 0) bad(at, "Frequency", r["Frequency"], "a positive frequency")
            val duplexRaw = r["Duplex"] ?: ""
            val duplex = duplexRaw.trim().lowercase()
            if (!DUPLEX.contains(duplex)) {
                bad(at, "Duplex", r["Duplex"], "one of ${DUPLEX.joinToString(", ") { it.ifEmpty { "blank" } }}")
            }
            val offset = hertz(r["Offset"])
            when {
                duplex == "-" || duplex == "+" ->
                    if (offset == null) bad(at, "Offset", r["Offset"], "a frequency for a - or + Duplex")
                duplex == "split" && offset == null ->
                    // a split's Offset IS the transmit: blank is not simplex, and reading it as one would silently
                    // make the channel receive-only.
                    bad(at, "Offset", r["Offset"], "the transmit frequency itself for a split Duplex")
                offset != null && offset <= 0 && duplex == "split" ->
                    bad(at, "Offset", r["Offset"], "a positive frequency for a split Duplex")
            }
            val tx: Long? = when (duplex) {
                "-" -> rx - (offset ?: 0L)
                "+" -> rx + (offset ?: 0L)
                "split" -> offset
                "off" -> null
                else -> rx
            }
            if (tx != null && tx <= 0) {
                bad(at, "Offset", r["Offset"], "a shift that keeps the transmit positive (receive $rx)")
            }
            val modeText = (r["Mode"] ?: "").trim().uppercase()
            val mode = MODES_FROM[modeText]
            if (mode == null) {
                bad(at, "Mode", r["Mode"], "one of ${MODES_FROM.keys.filter { it.isNotEmpty() }.joinToString(", ")}")
            }
            val skip = (r["Skip"] ?: "").trim().uppercase()
            if (!SKIP.contains(skip)) bad(at, "Skip", r["Skip"], "blank or S")
            val cross = (r["CrossMode"] ?: "").trim()
            if (!CROSS.contains(cross)) {
                bad(at, "CrossMode", r["CrossMode"], "one of ${CROSS.joinToString(", ") { it.ifEmpty { "blank" } }}")
            }
            val kind = (r["Tone"] ?: "").trim().lowercase()
            val dcs = (r["DtcsCode"] ?: "").trim()
            val rxDcs = (r["RxDtcsCode"] ?: "").trim()
            val pol = (r["DtcsPolarity"] ?: "").trim().uppercase()
            if (pol.isNotEmpty() && !Regex("^[NR]{2}$").matches(pol)) {
                bad(at, "DtcsPolarity", r["DtcsPolarity"], "two letters, N or R")
            }
            val txInv = pol.isNotEmpty() && pol[0] == 'R'
            val rxInv = pol.length > 1 && pol[1] == 'R'
            fun code(v: String?): String? = if (v != null && Regex(DCS_CODE).matches(v)) v else null

            var rxTone: JSONObject? = null
            var txTone: JSONObject? = null
            when (kind) {
                "tone" -> {
                    val t = tenths(r["rToneFreq"])
                    if (t == null) bad(at, "rToneFreq", r["rToneFreq"], "a tone in tenths of Hz")
                    txTone = JSONObject().put("type", "ctcss").put("tenthsHz", t)
                }
                "tsql" -> {
                    val c = tenths(r["cToneFreq"])
                    if (c == null) bad(at, "cToneFreq", r["cToneFreq"], "a tone in tenths of Hz")
                    // CHIRP's TSQL row uses cToneFreq both ways and ignores rToneFreq.
                    rxTone = JSONObject().put("type", "ctcss").put("tenthsHz", c)
                    txTone = JSONObject().put("type", "ctcss").put("tenthsHz", c)
                }
                "dtcs" -> {
                    val c = code(dcs)
                    if (c == null) bad(at, "DtcsCode", r["DtcsCode"], "three octal digits")
                    txTone = JSONObject().put("type", "dcs").put("code", c).put("inverted", txInv)
                    rxTone = JSONObject().put("type", "dcs").put("code", c).put("inverted", rxInv)
                }
                "cross" -> {
                    // The arrow's two words name each side's kind, so `Tone->DTCS` sends CTCSS and squelches on DCS.
                    val txKind = if (cross.startsWith("DTCS")) "dcs" else "ctcss"
                    val rxKind = if (cross.endsWith("DTCS")) "dcs" else "ctcss"
                    val txCode = if (txKind == "dcs") code(dcs) else null
                    val rxCode = if (rxKind == "dcs") (code(rxDcs) ?: code(dcs)) else null
                    if (txKind == "dcs" && txCode == null) bad(at, "DtcsCode", r["DtcsCode"], "three octal digits")
                    if (rxKind == "dcs" && rxCode == null) bad(at, "RxDtcsCode", r["RxDtcsCode"], "three octal digits")
                    if (cross.startsWith("Tone")) {
                        val t = tenths(r["rToneFreq"])
                        if (t == null) bad(at, "rToneFreq", r["rToneFreq"], "a tone in tenths of Hz")
                        txTone = JSONObject().put("type", "ctcss").put("tenthsHz", t)
                    } else if (txKind == "dcs") {
                        txTone = JSONObject().put("type", "dcs").put("code", txCode).put("inverted", txInv)
                    }
                    if (cross.endsWith("Tone")) {
                        val c2 = tenths(r["cToneFreq"])
                        if (c2 == null) bad(at, "cToneFreq", r["cToneFreq"], "a tone in tenths of Hz")
                        rxTone = JSONObject().put("type", "ctcss").put("tenthsHz", c2)
                    } else if (rxKind == "dcs") {
                        rxTone = JSONObject().put("type", "dcs").put("code", rxCode).put("inverted", rxInv)
                    }
                }
                "" -> Unit
                else -> bad(at, "Tone", r["Tone"], "blank, Tone, TSQL, DTCS or Cross")
            }
            val power = (r["Power"] ?: "").trim()
            val upper = power.uppercase()
            val chirpPower = POWER_FROM[upper]
            val channel = JSONObject()
                .put("id", "c${i + 1}")
                .put("name", (r["Name"] ?: "Channel ${i + 1}").trim())
                .put("rxHz", rx)
                .put("txHz", tx ?: JSONObject.NULL)
                .put("mode", mode)
                .put("rxTone", rxTone ?: JSONObject.NULL)
                .put("txTone", txTone ?: JSONObject.NULL)
                .put("power", chirpPower ?: "radio")
                .put("scan", skip != "S")
                .put("squelch", 1)
                .put("digital", JSONObject.NULL)
                .put(
                    "extra",
                    if (power.isEmpty() || chirpPower != null) JSONObject.NULL
                    else JSONObject().put("chirpPower", power),
                )
            val problems = ChannelFile.check(
                JSONObject().put("format", Limits.DEFAULT.format).put("version", Limits.DEFAULT.version)
                    .put("zones", JSONArray()).put("channels", JSONArray().put(channel)),
            )
            if (problems.isNotEmpty()) {
                throw IllegalArgumentException("row $at: " + problems.joinToString("; ") { "${it.field}: ${it.message}" })
            }
            channels.put(channel)
        }
        return JSONObject()
            .put("format", Limits.DEFAULT.format)
            .put("version", Limits.DEFAULT.version)
            .put("zones", JSONArray())
            .put("channels", channels)
    }

    /**
     * Writes a channel file as CHIRP's CSV: its columns, Windows line ends and a trailing one. A receive-only
     * channel is `off`, simplex is blank, a small shift is `-` or `+`, and a transmit more than 70 MHz away is
     * `split` with the transmit itself in Offset.
     */
    fun toChirpCsv(file: JSONObject): String {
        val rows = mutableListOf(COLUMNS.joinToString(","))
        val channels = if (file.opt("channels") is JSONArray) file.getJSONArray("channels") else JSONArray()
        for (i in 0 until channels.length()) {
            val c = channels.optJSONObject(i) ?: continue
            val tones = tonesToChirp(c.opt("txTone"), c.opt("rxTone"))
            val rxHz = (c.opt("rxHz") as? Number)?.toLong() ?: 0L
            val tx = c.opt("txHz")
            val txHz = if (isJsonNull(tx)) null else (tx as? Number)?.toLong()
            val shiftMHz = if (txHz == null) 0.0 else (txHz - rxHz) / 1e6
            val split = txHz != null && Math.abs(shiftMHz) > 70.0
            val duplex = when {
                txHz == null -> "off"
                split -> "split"
                shiftMHz < 0.0 -> "-"
                shiftMHz > 0.0 -> "+"
                else -> ""
            }
            val offsetMHz = when {
                txHz == null -> 0.0
                split -> txHz / 1e6
                else -> Math.abs(shiftMHz)
            }
            val powerText = c.opt("power")?.toString() ?: "radio"
            val extra = c.opt("extra")
            val chirpPower = if (extra is JSONObject) extra.opt("chirpPower") else null
            val powerCell = if (powerText == "radio" && chirpPower is String) chirpPower
            else POWER_TO[powerText] ?: "50W"
            rows.add(
                listOf(
                    (i + 1).toString(),
                    c.opt("name")?.toString() ?: "",
                    String.format(Locale.US, "%.6f", rxHz / 1e6),
                    duplex,
                    String.format(Locale.US, "%.6f", offsetMHz),
                    tones["Tone"].orEmpty(),
                    tones["rToneFreq"].orEmpty(),
                    tones["cToneFreq"].orEmpty(),
                    tones["DtcsCode"].orEmpty(),
                    tones["DtcsPolarity"].orEmpty(),
                    tones["RxDtcsCode"].orEmpty(),
                    tones["CrossMode"].orEmpty(),
                    MODES_TO[c.opt("mode")?.toString()] ?: c.opt("mode")?.toString().orEmpty(),
                    "5.00",
                    if (c.opt("scan") == true) "" else "S",
                    powerCell,
                    "", "", "", "", "",
                ).joinToString(",") { escape(it) },
            )
        }
        return rows.joinToString("\r\n") + "\r\n"
    }

    /// CHIRP's tone columns from a file's two tones. A column with no tone keeps CHIRP's own `88.5` default, because
    /// CHIRP writes that value for every row and its reader takes a blank as a missing number.
    private fun tonesToChirp(txAny: Any?, rxAny: Any?): Map<String, String> {
        val base = mapOf(
            "Tone" to "", "rToneFreq" to "88.5", "cToneFreq" to "88.5", "DtcsCode" to "023",
            "DtcsPolarity" to "NN", "RxDtcsCode" to "", "CrossMode" to "",
        )
        val tx = txAny as? JSONObject
        val rx = rxAny as? JSONObject
        fun ctcss(t: JSONObject?): String =
            String.format(Locale.US, "%.1f", ((t?.opt("tenthsHz") as? Number)?.toLong() ?: 0L) / 10.0)
        if (tx == null && rx == null) return base
        if (tx?.opt("type") == "dcs" || rx?.opt("type") == "dcs") {
            val tInv = tx?.opt("type") == "dcs" && tx.optBoolean("inverted", false)
            val rInv = rx?.opt("type") == "dcs" && rx.optBoolean("inverted", false)
            if (tx?.opt("type") == "dcs" && rx?.opt("type") == "dcs" && tx.opt("code") == rx.opt("code")) {
                return base + mapOf(
                    "Tone" to "DTCS", "DtcsCode" to (tx.opt("code")?.toString() ?: ""),
                    "DtcsPolarity" to "${if (tInv) "R" else "N"}${if (rInv) "R" else "N"}",
                )
            }
            // a transmit-only DCS is a Cross row whose mode says the code is sent only: a `DTCS` row would claim the
            // radio squelches on it too, which it does not.
            if (tx?.opt("type") == "dcs" && rx == null) {
                return base + mapOf(
                    "Tone" to "Cross", "CrossMode" to "DTCS->",
                    "DtcsCode" to (tx.opt("code")?.toString() ?: ""),
                    "DtcsPolarity" to "${if (tInv) "R" else "N"}N",
                )
            }
            if (rx?.opt("type") == "dcs" && tx == null) {
                return base + mapOf(
                    "Tone" to "Cross", "CrossMode" to "->DTCS",
                    "RxDtcsCode" to (rx.opt("code")?.toString() ?: ""),
                    "DtcsPolarity" to "N${if (rInv) "R" else "N"}",
                )
            }
            return base + mapOf(
                "Tone" to "Cross",
                "CrossMode" to "${if (tx?.opt("type") == "dcs") "DTCS" else "Tone"}->" +
                    if (rx?.opt("type") == "dcs") "DTCS" else "Tone",
                "rToneFreq" to if (tx?.opt("type") == "ctcss") ctcss(tx) else "88.5",
                "cToneFreq" to if (rx?.opt("type") == "ctcss") ctcss(rx) else "88.5",
                // both codes are written when they differ: a blank RxDtcsCode makes a reader take the transmit code
                // for the receive too.
                "DtcsCode" to if (tx?.opt("type") == "dcs") (tx.opt("code")?.toString() ?: "") else "023",
                "RxDtcsCode" to if (rx?.opt("type") == "dcs") (rx.opt("code")?.toString() ?: "") else "",
                "DtcsPolarity" to "${if (tInv) "R" else "N"}${if (rInv) "R" else "N"}",
            )
        }
        val same = tx != null && rx != null &&
            (tx.opt("tenthsHz") as? Number)?.toLong() == (rx.opt("tenthsHz") as? Number)?.toLong()
        if (same) {
            return base + mapOf("Tone" to "TSQL", "rToneFreq" to ctcss(tx), "cToneFreq" to ctcss(rx))
        }
        // a tone on one side only is a Cross row whose mode names that side; `Tone` alone would mean transmit only,
        // which for a receive-only channel would be read back as a transmitted tone.
        if (tx != null && rx == null) {
            return base + mapOf("Tone" to "Cross", "CrossMode" to "Tone->", "rToneFreq" to ctcss(tx), "cToneFreq" to "88.5")
        }
        if (tx == null && rx != null) {
            return base + mapOf("Tone" to "Cross", "CrossMode" to "->Tone", "rToneFreq" to "88.5", "cToneFreq" to ctcss(rx))
        }
        return base + mapOf(
            "Tone" to "Cross", "CrossMode" to "Tone->Tone",
            "rToneFreq" to ctcss(tx), "cToneFreq" to ctcss(rx),
        )
    }

    private fun escape(v: String): String =
        if (v.contains(',') || v.contains('"') || v.contains('\n')) "\"" + v.replace("\"", "\"\"") + "\"" else v

    /**
     * The CSV rows by header name, for a reader that also needs the columns the channel file drops (a
     * repeater's position, for example). It shares [splitCsv], so there is one CSV reader.
     */
    internal fun rows(text: String): List<Map<String, String>> = splitCsv(text)

    /**
     * Splits CSV by its header names, taking any subset in any order. A BOM is dropped, quoted commas and doubled
     * quotes are read as CHIRP writes them, and a row with no non-blank cell is skipped.
     */
    private fun splitCsv(text: String): List<Map<String, String>> {
        val rows = csvRows(text)
        val kept = rows.filter { r -> r.any { it.trim().isNotEmpty() } }
        if (kept.isEmpty()) return emptyList()
        val head = kept[0].map { it.trim() }
        return kept.drop(1).map { r -> head.withIndex().associate { (i, h) -> h to (r.getOrElse(i) { "" }) } }
    }

    private fun csvRows(text: String): List<List<String>> {
        val s = text.removePrefix("\uFEFF")
        val rows = mutableListOf<List<String>>()
        var row = mutableListOf<String>()
        val field = StringBuilder()
        var quoted = false
        var i = 0
        while (i < s.length) {
            val c = s[i]
            if (quoted) {
                if (c == '"') {
                    if (i + 1 < s.length && s[i + 1] == '"') { field.append('"'); i++ } else quoted = false
                } else field.append(c)
                i++
                continue
            }
            when (c) {
                '"' -> quoted = true
                ',' -> { row.add(field.toString()); field.setLength(0) }
                '\r' -> Unit
                '\n' -> {
                    row.add(field.toString()); rows.add(row); row = mutableListOf(); field.setLength(0)
                }
                else -> field.append(c)
            }
            i++
        }
        if (field.isNotEmpty() || row.isNotEmpty()) { row.add(field.toString()); rows.add(row) }
        return rows
    }
}

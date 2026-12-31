package com.billmongan.galena.companion.repeaters

import com.billmongan.galena.companion.channels.ChirpCsv
import com.billmongan.galena.companion.channels.Limits
import com.billmongan.galena.companion.log.SavedListStore
import org.json.JSONObject
import java.io.File
import kotlin.math.asin
import kotlin.math.cos
import kotlin.math.sin
import kotlin.math.sqrt

/**
 * One repeater from a CHIRP or RepeaterBook CSV, kept on the phone. Nothing here reads a radio and nothing is
 * sent: the list is a reference the person reads, and a position is typed or read once from the radio's own
 * status answer.
 */
data class Repeater(
    val name: String,
    val rxHz: Long,
    val txHz: Long?,
    val mode: String,
    val tone: String,
    /** The repeater's position, when the file has it; a CHIRP export usually does not. */
    val latitude: Double?,
    val longitude: Double?,
    val comment: String,
)

/** What an import kept, and each row it skipped with the reason. A bad file keeps every row it cannot use. */
data class RepeaterImport(val kept: List<Repeater>, val skipped: List<String>) {
    val keptCount: Int get() = kept.size
    val skippedCount: Int get() = skipped.size
}

/**
 * Reads a CHIRP or RepeaterBook CSV into repeaters. The CHIRP path reuses the app's own reader
 * ([ChirpCsv.fromChirpCsv]) so the channel fields and their checks are not a second copy; the RepeaterBook
 * path reads its own columns. A row whose receive or transmit is outside US 2 m or 70 cm is skipped and
 * counted, never rounded into the band.
 */
object RepeaterCsv {

    /**
     * The RepeaterBook column names, normalized, exactly as tools/repeaters.html reads them. One shared list per
     * field, used for both detection and lookup, so a header in any letter case and with any of the page's aliases
     * is read the same way. CHIRP's own columns stay with [ChirpCsv].
     */
    private val RX_COLUMNS = listOf(
        "frequency", "outputfreq", "output", "receivefrequency", "rxfrequency", "rxfreq", "rx", "downlink",
    )
    private val TX_COLUMNS = listOf(
        "inputfreq", "input", "transmitfrequency", "txfrequency", "txfreq", "tx", "uplink",
    )
    private val LAT_COLUMNS = listOf("lat", "latitude")
    private val LON_COLUMNS = listOf("long", "lon", "lng", "longitude")
    private val NAME_COLUMNS = listOf("callsign", "call", "name", "channelname", "location")
    private val RX_TONE_COLUMNS = listOf(
        "tsq", "downlinktone", "ctcssdcsdecode", "decode", "rxtone", "tonedecode", "ctcssdecode",
    )
    private val TX_TONE_COLUMNS = listOf(
        "pl", "uplinktone", "ctcss", "ctcssdcsencode", "encode", "txtone", "toneencode", "ctcssencode",
    )
    private val COMMENT_COLUMNS = listOf("nearestcity", "city", "landmark", "comment")
    private val MODE_COLUMNS = listOf("mode")

    /** A header name as tools/repeaters.html reads it: lower case, letters and digits only. */
    private fun normalize(name: String): String = name.lowercase().filter { it.isLetterOrDigit() }

    /** The header names, normalized, of a CSV's first row. */
    private fun header(rows: List<Map<String, String>>): Set<String> =
        rows.firstOrNull()?.keys?.map { normalize(it) }?.toSet() ?: emptySet()

    /** The first non-empty value among [names], the column aliases tools/repeaters.html reads. */
    private fun pick(row: Map<String, String>, names: List<String>): String? =
        names.firstNotNullOfOrNull { row[it]?.trim()?.takeIf(String::isNotEmpty) }

    fun parse(text: String): RepeaterImport {
        val rows = ChirpCsv.rows(text)
        if (rows.isEmpty()) throw IllegalArgumentException("the file has no header row")
        val head = header(rows)
        val result = when {
            RX_COLUMNS.any { it in head } && "duplex" in head -> fromChirp(text, rows)
            RX_COLUMNS.any { it in head } -> fromRepeaterBook(rows.map { it.mapKeys { (name, _) -> normalize(name) } })
            else -> throw IllegalArgumentException(
                "this is not a CHIRP or RepeaterBook CSV: the header needs Frequency and Duplex, or Frequency"
            )
        }
        // A file that keeps nothing is refused, so a bad import never replaces the saved list with an empty one.
        if (result.kept.isEmpty()) throw IllegalArgumentException("the file has no usable repeater rows")
        return result
    }

    /** CHIRP's own columns, through [ChirpCsv.fromChirpCsv], with the position CHIRP's channel file drops. */
    private fun fromChirp(text: String, rows: List<Map<String, String>>): RepeaterImport {
        // The reader refuses a bad row itself, so a file that cannot be read changes nothing.
        val file = ChirpCsv.fromChirpCsv(text)
        val channels = file.getJSONArray("channels")
        val kept = mutableListOf<Repeater>()
        val skipped = mutableListOf<String>()
        for (i in 0 until channels.length()) {
            val c = channels.getJSONObject(i)
            val row = rows.getOrNull(i) ?: continue
            val rx = (c.opt("rxHz") as? Number)?.toLong() ?: 0L
            val tx = (c.opt("txHz") as? Number)?.toLong()
            val name = c.optString("name")
            val reason = bandProblem(rx, tx)
            if (reason != null) {
                skipped += "$name ${mhzText(rx)}: $reason"
            } else {
                val position = positionOf(row["Latitude"], row["Longitude"])
                kept += Repeater(
                    name = name,
                    rxHz = rx,
                    txHz = tx,
                    mode = c.optString("mode"),
                    tone = chirpTone(row),
                    latitude = position?.first,
                    longitude = position?.second,
                    comment = row["Comment"]?.trim().orEmpty(),
                )
            }
        }
        return RepeaterImport(kept, skipped)
    }

    /** RepeaterBook's own columns: an output frequency, an input frequency and a position. */
    private fun fromRepeaterBook(rows: List<Map<String, String>>): RepeaterImport {
        val kept = mutableListOf<Repeater>()
        val skipped = mutableListOf<String>()
        for ((i, row) in rows.withIndex()) {
            val at = i + 2
            val rx = mhz(pick(row, RX_COLUMNS))
            if (rx == null) {
                skipped += "row $at: Frequency is missing or not a number"
                continue
            }
            val tx = mhz(pick(row, TX_COLUMNS)) ?: rx
            val name = pick(row, NAME_COLUMNS) ?: "Repeater ${i + 1}"
            val reason = bandProblem(rx, tx)
            if (reason != null) {
                skipped += "$name ${mhzText(rx)}: $reason"
            } else {
                val position = positionOf(pick(row, LAT_COLUMNS), pick(row, LON_COLUMNS))
                kept += Repeater(
                    name = name,
                    rxHz = rx,
                    txHz = tx,
                    mode = pick(row, MODE_COLUMNS) ?: "FM",
                    tone = listOfNotNull(
                        pick(row, RX_TONE_COLUMNS)?.takeIf { !it.equals("none", ignoreCase = true) },
                        pick(row, TX_TONE_COLUMNS)?.takeIf { !it.equals("none", ignoreCase = true) },
                    ).joinToString("/"),
                    latitude = position?.first,
                    longitude = position?.second,
                    comment = pick(row, COMMENT_COLUMNS).orEmpty(),
                )
            }
        }
        return RepeaterImport(kept, skipped)
    }

    /** CHIRP's tone word and the frequency that goes with it, as one short line for the list. */
    private fun chirpTone(row: Map<String, String>): String = when (row["Tone"]?.trim()?.lowercase()) {
        "tone" -> row["rToneFreq"]?.trim().orEmpty()
        "tsql" -> row["cToneFreq"]?.trim().orEmpty()
        "dtcs" -> "DCS " + row["DtcsCode"]?.trim().orEmpty()
        "cross" -> crossTone(row)
        else -> ""
    }

    /** A cross row's transmit tone, or its receive tone when the row sends none. */
    private fun crossTone(row: Map<String, String>): String {
        val cross = row["CrossMode"]?.trim().orEmpty()
        val tx = when {
            cross.startsWith("Tone") -> row["rToneFreq"]?.trim().orEmpty()
            cross.startsWith("DTCS") -> "DCS " + row["DtcsCode"]?.trim().orEmpty()
            else -> ""
        }
        if (tx.isNotEmpty()) return tx
        return when {
            cross.endsWith("Tone") -> row["cToneFreq"]?.trim().orEmpty()
            cross.endsWith("DTCS") ->
                "DCS " + (row["RxDtcsCode"]?.trim()?.ifEmpty { null } ?: row["DtcsCode"]?.trim().orEmpty())
            else -> ""
        }
    }

    /** Why a row is outside US 2 m and 70 cm, or null when both ends are inside. */
    private fun bandProblem(rx: Long, tx: Long?): String? = when {
        !inUsBand(rx) -> "receive ${mhzText(rx)} is outside US 2 m and 70 cm"
        tx != null && !inUsBand(tx) -> "transmit ${mhzText(tx)} is outside US 2 m and 70 cm"
        else -> null
    }

    private fun inUsBand(hz: Long): Boolean = Limits.US_2M_70CM.any { hz >= it.lowHz && hz <= it.highHz }

    private fun mhz(text: String?): Long? {
        val value = text?.trim()?.toDoubleOrNull() ?: return null
        return Math.round(value * 1_000_000.0)
    }

    private fun mhzText(hz: Long): String = String.format(java.util.Locale.US, "%.6f", hz / 1_000_000.0)
}

/** The phone's saved repeater list, under [SavedListStore]'s rules. An import replaces the whole list. */
class RepeaterStore(file: File) : SavedListStore(file) {

    /** The saved repeaters, in the order the file holds them. */
    val repeaters: List<Repeater> get() = loadedRows().map { it.toRepeater() }

    /**
     * Reads [text] and replaces the saved list with what it kept. A file that cannot be read throws and
     * leaves the saved list as it was, so a bad import changes nothing.
     */
    fun import(text: String): RepeaterImport {
        val result = RepeaterCsv.parse(text)
        synchronized(writeLock) { store(result.kept.map { it.toJson() }) }
        return result
    }
}

/** Writes one repeater as JSON, with the fields the list shows. */
internal fun Repeater.toJson(): JSONObject = JSONObject().apply {
    put("name", name)
    put("rxHz", rxHz)
    put("txHz", txHz ?: JSONObject.NULL)
    put("mode", mode)
    put("tone", tone)
    if (latitude != null) put("lat", latitude)
    if (longitude != null) put("lon", longitude)
    put("comment", comment)
}

/** Reads one repeater back; a missing position stays null. */
internal fun JSONObject.toRepeater(): Repeater = Repeater(
    name = optString("name"),
    rxHz = optLong("rxHz"),
    txHz = if (isNull("txHz")) null else optLong("txHz"),
    mode = optString("mode"),
    tone = optString("tone"),
    latitude = if (has("lat")) optDouble("lat") else null,
    longitude = if (has("lon")) optDouble("lon") else null,
    comment = optString("comment"),
)

/**
 * A position from two coordinate texts, or null when either is missing, non-finite or outside its range
 * (latitude -90 to 90, longitude -180 to 180). A row or a typed position with a bad half has no position.
 */
internal fun positionOf(latitude: String?, longitude: String?): Pair<Double, Double>? {
    val lat = coordinate(latitude, 90.0) ?: return null
    val lon = coordinate(longitude, 180.0) ?: return null
    return lat to lon
}

private fun coordinate(text: String?, limit: Double): Double? {
    val value = text?.trim()?.toDoubleOrNull() ?: return null
    if (!value.isFinite() || value < -limit || value > limit) return null
    return value
}

/** The great-circle distance in kilometres between two positions. */
fun distanceKm(lat1: Double, lon1: Double, lat2: Double, lon2: Double): Double {
    val radius = 6371.0
    val dLat = Math.toRadians(lat2 - lat1)
    val dLon = Math.toRadians(lon2 - lon1)
    val a = sin(dLat / 2) * sin(dLat / 2) +
        cos(Math.toRadians(lat1)) * cos(Math.toRadians(lat2)) * sin(dLon / 2) * sin(dLon / 2)
    return 2 * radius * asin(sqrt(a))
}

/**
 * The list nearest first from [lat], [lon]. A row with no position follows every positioned row. The name and
 * then the receive frequency break a tie; two rows identical in every field keep the file's order.
 */
fun List<Repeater>.nearest(lat: Double, lon: Double): List<Repeater> = sortedWith(
    compareBy(
        { it.latitude == null || it.longitude == null },
        { distanceKm(lat, lon, it.latitude ?: 0.0, it.longitude ?: 0.0) },
        { it.name },
        { it.rxHz },
    )
)

package com.billmongan.galena.companion

import java.util.Locale

/**
 * The read-only PC-link answers, parsed into typed records (`src/port.c`, `src/pcread.c`, `src/chans.h`).
 *
 * Every parser checks the length before it reads a field, so a short answer is named by its screen rather than
 * read past the end. Nothing here writes to the radio, and the settings block masks the bytes that hold keys,
 * IDs or a PIN before they can reach a screen or a log line.
 */

/** Reads a little-endian u16 out of [b] at [at]; [need] has already checked the length. */
private fun u16(b: ByteArray, at: Int): Int = (b[at].toInt() and 0xFF) or ((b[at + 1].toInt() and 0xFF) shl 8)

/** Reads a little-endian u32 out of [b] at [at], as a non-negative Long. */
private fun u32(b: ByteArray, at: Int): Long =
    (b[at].toLong() and 0xFF) or ((b[at + 1].toLong() and 0xFF) shl 8) or
        ((b[at + 2].toLong() and 0xFF) shl 16) or ((b[at + 3].toLong() and 0xFF) shl 24)

/** Reads a little-endian i32 out of [b] at [at]. */
private fun i32(b: ByteArray, at: Int): Int =
    (b[at].toInt() and 0xFF) or ((b[at + 1].toInt() and 0xFF) shl 8) or
        ((b[at + 2].toInt() and 0xFF) shl 16) or (b[at + 3].toInt() shl 24)

/** Reads a little-endian signed i16 out of [b] at [at]. */
private fun i16(b: ByteArray, at: Int): Int =
    ((b[at].toInt() and 0xFF) or (b[at + 1].toInt() shl 8)).toShort().toInt()

/** ASCII up to the first NUL, with anything outside printable replaced, as `chans.c` shows names. */
private fun ascii(b: ByteArray, at: Int, n: Int): String {
    val sb = StringBuilder()
    for (i in at until at + n) {
        val c = b[i].toInt() and 0xFF
        if (c == 0) break
        sb.append(if (c in 32..126) c.toChar() else '?')
    }
    return sb.toString()
}

/** Two upper-case hex digits for one byte. */
private fun hex(b: Int): String = String.format(Locale.US, "%02X", b and 0xFF)

/** Fails [screen] when the payload is shorter than the record needs. */
private fun need(screen: String, b: ByteArray, n: Int) {
    if (b.size < n) throw RadioReadException(screen, "$screen answer was ${b.size} bytes, expected $n")
}

// ---- 'I': who we are (src/port.c) ----

/** The `I` answer: the label the radio gives itself, its version, and what it holds. */
data class Identity(
    /** The whole label, `"WAVEX DM-32 1.6"`. */
    val who: String,
    val settingsBytes: Int,
    val layout: Int,
    val flashId: Long,
    val portMode: Int,
) {
    /** The part after the model name; empty when the label does not start with it. */
    val version: String get() = who.removePrefix("WAVEX DM-32").trim()
}

/** Parses the 40-byte `I` payload. */
internal fun parseIdentity(b: ByteArray): Identity {
    need("Identity", b, IDENTITY_BYTES)
    return Identity(
        who = ascii(b, 0, 24),
        settingsBytes = u16(b, 24),
        layout = b[26].toInt() and 0xFF,
        flashId = u32(b, 28),
        portMode = b[32].toInt() and 0xFF,
    )
}

// ---- 'S': status (src/port.c) ----

/** The `S` answer: the live state the radio's own status line shows. */
data class Status(
    val hz: Long,
    val mode: Int,
    val rx: Boolean,
    val tx: Boolean,
    val scan: Boolean,
    val am: Boolean,
    val monitoring: Boolean,
    val level: Int,
    val dbm: Int,
    val sourceId: Long,
    val talkGroup: Long,
    val name: String,
    val call: String,
    val batteryMv: Int,
    val batteryPct: Int,
    val gpsFix: Int,
    val gpsUsed: Int,
    val lat: Double?,
    val lon: Double?,
    val squelch: Int,
    val wide: Boolean,
    val txHz: Long,
    val newTexts: Int,
)

/** Parses the 64-byte `S` payload. */
internal fun parseStatus(b: ByteArray): Status {
    need("Status", b, STATUS_BYTES)
    val flags = b[5].toInt() and 0xFF
    val lat = i32(b, 45)
    val lon = i32(b, 49)
    // No fix yet: `gps.lat_e5` is still zero (`src/gps.h`), and the firmware's own no-position word is
    // 0x7FFFFFFF (`src/settings.h`). Either way the screen shows a dash, never 0.00000.
    val noFix = (b[43].toInt() and 0xFF) == 0
    return Status(
        hz = u32(b, 0),
        mode = b[4].toInt() and 0xFF,
        rx = flags and 1 != 0,
        tx = flags and 2 != 0,
        scan = flags and 4 != 0,
        am = flags and 8 != 0,
        monitoring = flags and 16 != 0,
        level = b[6].toInt() and 0xFF,
        dbm = i16(b, 7),
        sourceId = u32(b, 9),
        talkGroup = u32(b, 13),
        name = ascii(b, 17, 16),
        call = ascii(b, 33, 7),
        batteryMv = u16(b, 40),
        batteryPct = b[42].toInt() and 0xFF,
        gpsFix = b[43].toInt() and 0xFF,
        gpsUsed = b[44].toInt() and 0xFF,
        lat = if (noFix || lat == 0x7FFFFFFF) null else lat / 100_000.0,
        lon = if (noFix || lon == 0x7FFFFFFF) null else lon / 100_000.0,
        squelch = b[53].toInt() and 0xFF,
        wide = b[54].toInt() and 0xFF != 0,
        txHz = u32(b, 55),
        newTexts = b[59].toInt() and 0xFF,
    )
}

// ---- 'N': what the radio holds (src/port.c) ----

/** The `N` answer: how many records the radio holds, and which read commands it knows. */
data class Holds(
    val idRecords: Long,
    val repeaters: Long,
    val satellites: Int,
    val satellitesFromWeb: Int,
    val bootPicture: Boolean,
    val channelZones: Int,
    val knowsHly: Int,
    val bitmask: Int,
) {
    /** Bit 0: it answers `r` (read back). */
    val readsAreas: Boolean get() = bitmask and 1 != 0

    /** Bit 1: it answers `k` and `c` (every zone). */
    val readsZones: Boolean get() = bitmask and 2 != 0

    /** Bit 2: it answers `h` (sector checksums). */
    val readsCrcs: Boolean get() = bitmask and 4 != 0
}

/** Parses the 16-byte `N` payload. */
internal fun parseHolds(b: ByteArray): Holds {
    need("What the radio holds", b, HOLDS_BYTES)
    return Holds(
        idRecords = u32(b, 0),
        repeaters = u32(b, 4),
        satellites = b[8].toInt() and 0xFF,
        satellitesFromWeb = b[9].toInt() and 0xFF,
        bootPicture = b[10].toInt() and 0xFF != 0,
        channelZones = b[11].toInt() and 0xFF,
        knowsHly = b[12].toInt() and 0xFF,
        bitmask = b[13].toInt() and 0xFF,
    )
}

// ---- 'k' and 'c': zones and their channels (src/pcread.c, src/chans.h) ----

/** One zone from the `k` answer. */
data class Zone(
    val number: Int,
    val kind: Int,
    val shown: Boolean,
    val ticked: Boolean,
    val channelCount: Int,
    val name: String,
) {
    /** The kind word `pcread.h` gives. */
    val kindName: String
        get() = when (kind) {
            0 -> "WaveX"
            1 -> "Memories"
            2 -> "repeaters"
            3 -> "yours"
            4 -> "old firmware"
            5 -> "personal list"
            else -> "kind $kind"
        }
}

/** A `k` page: the radio's zone count, the page's first zone, and the records it sent. */
data class ZonePage(val total: Int, val first: Int, val zones: List<Zone>)

/** Parses a `k` answer: total, first, count, then 22-byte records. */
internal fun parseZones(b: ByteArray): ZonePage {
    need("Zones", b, 3)
    val total = b[0].toInt() and 0xFF
    val first = b[1].toInt() and 0xFF
    val n = b[2].toInt() and 0xFF
    if (b.size != 3 + 22 * n) {
        throw RadioReadException("Zones", "Zones answer was ${b.size} bytes, expected ${3 + 22 * n}")
    }
    return ZonePage(total, first, (0 until n).map { k ->
        val e = 3 + 22 * k
        val flags = b[e + 1].toInt() and 0xFF
        Zone(
            number = first + k,
            kind = b[e].toInt() and 0xFF,
            shown = flags and 1 != 0,
            ticked = flags and 2 != 0,
            channelCount = u16(b, e + 2),
            name = ascii(b, e + 4, 18),
        )
    })
}

/** One channel from a `c` answer, laid out as `chans_encode` writes it (`src/chans.h`). */
data class RadioChannel(
    /** Its position in the zone, not its record number: the radio sends positions. */
    val index: Int,
    val name: String,
    val rxHz: Long,
    /** Null for receive only, which `chans_decode` treats as 0 or all ones. */
    val txHz: Long?,
    val digital: Int,
    val rxTone: Int,
    val txTone: Int,
    val colorCode: Int,
    val timeslot: Int,
    val squelch: Int,
    /** Null when the record carries no talk group (all ones). */
    val talkGroup: Long?,
    val receiveGroup: Int,
    val wide: Boolean,
    val groupCall: Boolean,
    val am: Int,
    val power: Int,
    val skipped: Boolean,
) {
    /** The digital mode name from `chans.h`; an FM channel has none. */
    val digitalName: String?
        get() = when (digital) {
            0 -> null
            1 -> "DMR"
            2 -> "NXDN"
            3 -> "P25"
            4 -> "NXDN 9600"
            5 -> "dPMR"
            6 -> "YSF"
            7 -> "M17"
            8 -> "D-STAR"
            else -> "digital $digital"
        }

    /** The mode to show: the digital name, or AM/SSB from the flags, or FM. */
    val mode: String
        get() = digitalName ?: if (am == 2) "SSB" else if (am == 1) "AM" else "FM"

    /** CTCSS in 0.1 Hz, or DCS with the inverted flag, as text. */
    private fun tone(t: Int): String? = when {
        t == 0 -> null
        t and 0x8000 != 0 -> "DCS " + Integer.toOctalString(t and 0x3FFF) +
            if (t and 0x4000 != 0) " inv" else ""
        else -> String.format(Locale.US, "%.1f", t / 10.0)
    }

    val rxToneText: String? get() = tone(rxTone)
    val txToneText: String? get() = tone(txTone)
}

/** A `c` page: the zone, the first position, and the 40-byte records it sent. */
data class ChannelPage(val zone: Int, val first: Int, val channels: List<RadioChannel>)

/** Parses a `c` answer: zone, first (u16), count, then 40-byte records. */
internal fun parseChannels(b: ByteArray): ChannelPage {
    need("Zone channels", b, 4)
    val zone = b[0].toInt() and 0xFF
    val first = u16(b, 1)
    val n = b[3].toInt() and 0xFF
    if (b.size != 4 + 40 * n) {
        throw RadioReadException("Zone channels", "Zone channels answer was ${b.size} bytes, expected ${4 + 40 * n}")
    }
    return ChannelPage(zone, first, (0 until n).map { k ->
        val r = 4 + 40 * k
        val flags = b[r + 26].toInt() and 0xFF
        val tx = u32(b, r + 18)
        val tg = u32(b, r + 30)
        val digital = b[r + 27].toInt() and 0xFF
        val b28 = b[r + 28].toInt() and 0xFF
        // 1.7: byte 28 bit 7 (x28 bit 2) says bytes 22-25 are the mode's own settings, not analog
        // tones. A byte of FF is an old record's filler, not a marker. The cable answer's 35-36
        // name tail is read either way (src/pcread.c writes it there for this answer only).
        val settings = digital in 1..8 && b28 != 0xFF && (b28 and 0x80) != 0
        // The old radio's 16-character names do not fit the 14-byte field; this answer puts the last two in 35..36.
        val tail = if (b[r + 35].toInt() != 0) ascii(b, r + 35, 2) else ""
        RadioChannel(
            index = first + k,
            name = ascii(b, r, 14) + tail,
            rxHz = u32(b, r + 14),
            txHz = if (tx == 0L || tx == 0xFFFFFFFFL) null else tx,
            digital = digital,
            rxTone = if (settings) 0 else u16(b, r + 22),
            txTone = if (settings) 0 else u16(b, r + 24),
            colorCode = b[r + 28].toInt() and 0x0F,
            timeslot = if (b[r + 28].toInt() and 0x10 != 0) 2 else 1,
            squelch = b[r + 29].toInt() and 0xFF,
            talkGroup = if (tg == 0xFFFFFFFFL) null else tg,
            receiveGroup = b[r + 34].toInt() and 0xFF,
            wide = flags and 1 != 0,
            groupCall = flags and 2 != 0,
            am = (flags shr 2) and 3,
            power = (flags shr 4) and 3,
            skipped = flags and 0x40 != 0,
        )
    })
}

// ---- 'L' and 'r': raw 1024-byte parts ----

/** One 1024-byte part the radio sent, kept as bytes; the screens show a hex preview. */
data class ReadPart(val label: String, val sector: Int, val part: Int, val bytes: ByteArray) {
    override fun equals(other: Any?): Boolean = other is ReadPart && label == other.label &&
        sector == other.sector && part == other.part && bytes.contentEquals(other.bytes)
    override fun hashCode(): Int = 31 * (31 * (31 * label.hashCode() + sector) + part) + bytes.contentHashCode()
}

/** Checks and keeps a 1024-byte `L` or `r` payload. */
internal fun parsePart(screen: String, label: String, sector: Int, part: Int, b: ByteArray): ReadPart {
    need(screen, b, PART_BYTES)
    return ReadPart(label, sector, part, b.copyOf())
}

// ---- 'h': channel-area sector CRCs (src/pcread.c) ----

/** The `h` answer: a zero byte, the sector count, then a CRC-32 per 4 KB sector. */
data class SectorCrcs(val area: Int, val count: Int, val crcs: List<Long>)

/** Parses an `h` answer, checking the count against the bytes before reading any CRC. */
internal fun parseSectorCrcs(area: Int, b: ByteArray): SectorCrcs {
    need("Sector CRCs", b, 2)
    val n = b[1].toInt() and 0xFF
    if (n < 1 || n > CH_SECTORS) {
        throw RadioReadException("Sector CRCs", "Sector CRCs said $n sectors, expected 1..$CH_SECTORS")
    }
    if (b.size != 2 + 4 * n) {
        throw RadioReadException("Sector CRCs", "Sector CRCs answer was ${b.size} bytes, expected ${2 + 4 * n}")
    }
    return SectorCrcs(area, n, (0 until n).map { u32(b, 2 + 4 * it) })
}

// ---- 'R': the settings block, with the sensitive bytes masked ----

/** A saved_t byte range that holds a key, an ID or a PIN. Never shown or logged. */
internal val SENSITIVE_SETTINGS_RANGES: List<Pair<IntRange, String>> = listOf(
    1832..1841 to "callsign",
    1842..1842 to "APRS SSID",
    1844..1847 to "DMR ID",
    1856..1859 to "NXDN ID and talk group",
    1925..1962 to "privacy keys",
    2061..2065 to "power-on PIN",
)

/** True when [offset] into `saved_t` falls in a sensitive range. */
internal fun isSensitiveSetting(offset: Int): Boolean =
    SENSITIVE_SETTINGS_RANGES.any { offset in it.first }

/**
 * A slice of the settings block. The bytes themselves stay in [raw] and are never logged; [lines] is what a
 * screen may show, with the sensitive offsets printed as `--`, and [withheld] says which ranges those were.
 */
class SettingsBlock internal constructor(val base: Int, internal val raw: ByteArray) {
    val size: Int = raw.size

    /** The sensitive ranges this slice touches, as `"1832..1841 (callsign)"`. */
    val withheld: List<String>

    /** Hex rows, 16 bytes each, at their absolute offsets; masked bytes are `--`. */
    val lines: List<String>

    init {
        val hit = SENSITIVE_SETTINGS_RANGES.mapNotNull { (range, label) ->
            val lo = maxOf(range.first, base)
            val hi = minOf(range.last, base + raw.size - 1)
            if (lo <= hi) "$lo..$hi ($label)" else null
        }
        withheld = hit
        lines = raw.toList().chunked(16).mapIndexed { row, chunk ->
            val at = base + row * 16
            String.format(
                Locale.US,
                "%04X: %s",
                at,
                chunk.mapIndexed { i, b -> if (isSensitiveSetting(at + i)) "--" else hex(b.toInt()) }.joinToString(" "),
            )
        }
    }
}

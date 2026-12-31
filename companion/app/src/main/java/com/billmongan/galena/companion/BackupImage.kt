package com.billmongan.galena.companion

/** One channel decoded from a backup's Galena channel area (src/chans.h). */
data class BackupChannel(
    /** The 0-based record number in the 40-byte record area. */
    val recordNumber: Int,
    val name: String,
    /** Receive frequency in Hz, or null when the record is free or the field is absent. */
    val rxHz: Long?,
    /** Transmit frequency in Hz, or null for receive only. */
    val txHz: Long?,
    val mode: String,
    val rxTone: String?,
    val txTone: String?,
    val power: String,
    /** False when flags bit 6 leaves the channel out of scans. */
    val inScan: Boolean,
    /** True when flags bit 1 marks a group call; meaningful on digital channels. */
    val groupCall: Boolean,
    /** The digital mode name from the record's mode byte, or null for analog. */
    val digitalName: String?,
)

/** A zone and the channels that belong to it, in zone order. */
data class BackupZone(val name: String, val channels: List<BackupChannel>)

/**
 * What a saved backup holds, read only. Only the Galena channel area is parsed: the area this repository documents
 * at `0xF80000` ([src/chans.h], tools/chirp/galena_dm32.py, tools/galena/guide-shots.py). The DMR ID database at
 * `0x800000` is deliberately not read, so a viewer says the contacts are not in the backup rather than reading
 * hundreds of megabytes. Everything else, including a Baofeng codeplug page, is reported as absent, never guessed.
 */
data class BackupImage(
    val zones: List<BackupZone>,
    val hasChannels: Boolean,
) {
    companion object {
        /**
         * [base] is the backup's first `0x140000` bytes (a whole-chip web backup is cut down by the caller);
         * [channels] is the channel area `0xF80000..0xFB0000`, or null when the backup does not carry it.
         */
        fun parse(base: ByteArray, channels: ByteArray? = null): BackupImage =
            BackupImage(zones(channels), hasChannels(channels))

        const val CH_BASE = 0xF80000
        const val CH_END = 0xFB0000
        private const val ZONE_TABLE = 16
        private const val ZONE_COUNT = 128
        private const val ZONE_ENTRY = 24
        private const val MEMBER_AT = 0x1000
        private const val MEMBER_COUNT = 4096
        private const val RECORD_AT = 3 * 0x1000
        private const val RECORD_SIZE = 40
        private const val RECORD_COUNT = 4000
        private const val FREE_RX = 0xFFFFFFFFL

        private fun hasChannels(area: ByteArray?): Boolean =
            area != null && area.size >= CH_END - CH_BASE && magic(area, 0, "WXC1")

        private fun magic(bytes: ByteArray, at: Int, text: String): Boolean {
            if (at + text.length > bytes.size) return false
            return text.indices.all { bytes[at + it] == text[it].code.toByte() }
        }

        private fun u16(bytes: ByteArray, at: Int): Int =
            (bytes[at].toInt() and 0xFF) or ((bytes[at + 1].toInt() and 0xFF) shl 8)

        private fun u32(bytes: ByteArray, at: Int): Long =
            (bytes[at].toInt() and 0xFF).toLong() or
                ((bytes[at + 1].toInt() and 0xFF).toLong() shl 8) or
                ((bytes[at + 2].toInt() and 0xFF).toLong() shl 16) or
                ((bytes[at + 3].toInt() and 0xFF).toLong() shl 24)

        private fun text(raw: ByteArray, from: Int, len: Int): String {
            val sb = StringBuilder()
            for (i in 0 until len) {
                val c = raw[from + i].toInt() and 0xFF
                if (c == 0 || c == 0xFF) break
                sb.append(if (c in 32..126) c.toChar() else '?')
            }
            return sb.toString()
        }

        private fun zones(area: ByteArray?): List<BackupZone> {
            if (!hasChannels(area)) return emptyList()
            val img = area!!
            val count = minOf(u16(img, CH_BASE_rel + 4), ZONE_COUNT)
            val records = (0 until RECORD_COUNT).map { it to record(img, it) }
            return (0 until count).mapNotNull { z ->
                val at = CH_BASE_rel + ZONE_TABLE + z * ZONE_ENTRY
                if (at + ZONE_ENTRY > img.size) return@mapNotNull null
                val first = u16(img, at + 16)
                val n = minOf(u16(img, at + 18), MEMBER_COUNT)
                val members = (0 until n).mapNotNull { i ->
                    // A damaged file must not read past the member table as channel records.
                    val atM = CH_BASE_rel + MEMBER_AT + (first + i) * 2
                    if (first + i >= MEMBER_COUNT || atM + 2 > img.size) return@mapNotNull null
                    val rec = u16(img, atM)
                    if (rec == 0xFFFF || rec >= RECORD_COUNT) null else rec
                }
                val channels = members.mapNotNull { rec ->
                    records[rec].second?.copy(recordNumber = rec)
                }
                BackupZone(text(img, at, 16), channels)
            }
        }

        // The area is passed on its own, so its offsets start here.
        private const val CH_BASE_rel = 0

        /** The record at [index], or null when it is free (rx Hz FFFFFFFF). */
        private fun record(img: ByteArray, index: Int): BackupChannel? {
            val at = CH_BASE_rel + RECORD_AT + index * RECORD_SIZE
            if (at + RECORD_SIZE > img.size) return null
            val rx = u32(img, at + 14)
            if (rx == FREE_RX) return null
            val tx = u32(img, at + 18)
            val flags = img[at + 26].toInt() and 0xFF
            val digital = img[at + 27].toInt() and 0xFF
            val b28 = img[at + 28].toInt() and 0xFF
            // 1.7: byte 28 bit 7 (x28 bit 2) says bytes 22-25 are the mode's own settings, not
            // analog tones. A byte of FF is an old record's filler, not a marker.
            val settings = digital in 1..8 && b28 != 0xFF && (b28 and 0x80) != 0
            return BackupChannel(
                recordNumber = index,
                name = text(img, at, 14),
                rxHz = rx,
                txHz = if (tx == 0L) null else tx,
                mode = mode(digital, flags),
                rxTone = if (settings) null else tone(u16(img, at + 22)),
                txTone = if (settings) null else tone(u16(img, at + 24)),
                power = when ((flags shr 4) and 0x03) {
                    1 -> "Low"
                    2 -> "Mid"
                    3 -> "High"
                    else -> "Radio"
                },
                inScan = flags and 0x40 == 0,
                groupCall = flags and 0x02 != 0,
                digitalName = digitalName(digital),
            )
        }

        private fun digitalName(digital: Int): String? = when (digital) {
            0 -> null
            1 -> "DMR"
            2 -> "NXDN"
            3 -> "P25"
            4 -> "NXDN96"
            5 -> "dPMR"
            6 -> "YSF"
            7 -> "M17"
            8 -> "D-STAR"
            else -> "Unknown"
        }

        private fun mode(digital: Int, flags: Int): String = digitalName(digital) ?: when ((flags shr 2) and 0x03) {
            1 -> "AM"
            2 -> "SSB"
            else -> if (flags and 0x01 != 0) "FM" else "NFM"
        }

        /** A tone word as CHIRP writes it: "100.0", "D023N"/"D023I", or null when none. */
        private fun tone(word: Int): String? = when {
            word == 0 || word == 0xFFFF -> null
            word and 0x8000 != 0 -> {
                val digits = "%03o".format(word and 0x1FF)
                "D$digits${if (word and 0x4000 != 0) "I" else "N"}"
            }
            else -> java.lang.String.format(java.util.Locale.US, "%.1f Hz", word / 10.0)
        }
    }
}

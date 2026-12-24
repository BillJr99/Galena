package com.billmongan.galena.companion

/** One channel decoded from a backup's Galena channel area (src/chans.h). */
data class BackupChannel(
    /** The 0-based record number in the 40-byte record area; -1 when the member slot is unused. */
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
)

/** A zone and the channels that belong to it, in zone order. */
data class BackupZone(val name: String, val channels: List<BackupChannel>)

/** One entry of the DMR ID database (src/iddb.c): callsign and name by ID. */
data class BackupContact(val id: Long, val call: String, val name: String)

/**
 * What a saved backup holds, read only. Only the two areas this repository documents are parsed:
 * the Galena channel area at 0xF80000 ([src/chans.h], tools/chirp/galena_dm32.py,
 * tools/galena/guide-shots.py) and the DMR ID database at 0x800000 ([src/iddb.c]). Everything
 * else, including a Baofeng codeplug page, is reported as absent rather than guessed at.
 */
data class BackupImage(
    val zones: List<BackupZone>,
    val contacts: List<BackupContact>,
    val hasChannels: Boolean,
    val hasContacts: Boolean,
) {
    companion object {
        fun parse(bytes: ByteArray): BackupImage =
            BackupImage(zones(bytes), contacts(bytes), hasChannels(bytes), hasContacts(bytes))

        private const val CH_BASE = 0xF80000
        private const val CH_END = 0xFB0000
        private const val ZONE_TABLE = 16
        private const val ZONE_COUNT = 128
        private const val ZONE_ENTRY = 24
        private const val MEMBER_AT = 0x1000
        private const val RECORD_AT = 3 * 0x1000
        private const val RECORD_SIZE = 40
        private const val RECORD_COUNT = 4000
        private const val FREE_RX = 0xFFFFFFFFL

        private const val IDDB_BASE = 0x800000
        private const val IDDB_RECORDS = 0x1000
        private const val IDDB_REC = 24

        private fun hasChannels(bytes: ByteArray): Boolean =
            bytes.size >= CH_END && magic(bytes, CH_BASE, "WXC1")

        private fun hasContacts(bytes: ByteArray): Boolean =
            bytes.size >= IDDB_BASE + IDDB_RECORDS && magic(bytes, IDDB_BASE, "WXID") &&
                bytes[IDDB_BASE + 8] == IDDB_REC.toByte()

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

        private fun zones(bytes: ByteArray): List<BackupZone> {
            if (!hasChannels(bytes)) return emptyList()
            val count = minOf(u16(bytes, CH_BASE + 4), ZONE_COUNT)
            val records = (0 until RECORD_COUNT).map { it to record(bytes, it) }
            return (0 until count).mapNotNull { z ->
                val at = CH_BASE + ZONE_TABLE + z * ZONE_ENTRY
                if (at + ZONE_ENTRY > bytes.size) return@mapNotNull null
                val first = u16(bytes, at + 16)
                val n = u16(bytes, at + 18)
                val members = (0 until n).mapNotNull { i ->
                    val atM = CH_BASE + MEMBER_AT + (first + i) * 2
                    if (atM + 2 > bytes.size) return@mapNotNull null
                    val rec = u16(bytes, atM)
                    if (rec == 0xFFFF || rec >= RECORD_COUNT) null else rec
                }
                val channels = members.mapNotNull { rec ->
                    val r = records[rec].second
                    if (r == null) null else r.copy(recordNumber = rec)
                }
                BackupZone(text(bytes, at, 16), channels)
            }
        }

        /** The record at [index], or null when it is free (rx Hz FFFFFFFF). */
        private fun record(bytes: ByteArray, index: Int): BackupChannel? {
            val at = CH_BASE + RECORD_AT + index * RECORD_SIZE
            if (at + RECORD_SIZE > bytes.size) return null
            val rx = u32(bytes, at + 14)
            if (rx == FREE_RX) return null
            val tx = u32(bytes, at + 18)
            val flags = bytes[at + 26].toInt() and 0xFF
            val digital = bytes[at + 27].toInt() and 0xFF
            val mode = mode(digital, flags)
            return BackupChannel(
                recordNumber = index,
                name = text(bytes, at, 14),
                rxHz = rx,
                txHz = if (tx == 0L) null else tx,
                mode = mode,
                rxTone = tone(u16(bytes, at + 22)),
                txTone = tone(u16(bytes, at + 24)),
                power = when ((flags shr 4) and 0x03) {
                    1 -> "Low"
                    2 -> "Mid"
                    3 -> "High"
                    else -> "Radio"
                },
                inScan = flags and 0x40 == 0,
            )
        }

        private fun mode(digital: Int, flags: Int): String = when (digital) {
            0 -> when ((flags shr 2) and 0x03) {
                1 -> "AM"
                2 -> "SSB"
                else -> if (flags and 0x01 != 0) "FM" else "NFM"
            }
            1 -> "DMR"
            2 -> "NXDN"
            3 -> "P25"
            4 -> "NXDN96"
            6 -> "YSF"
            7 -> "M17"
            8 -> "D-STAR"
            else -> "Unknown"
        }

        /** A tone word as CHIRP writes it: "100.0", "D023N"/"D023I", or null when none. */
        private fun tone(word: Int): String? = when {
            word == 0 || word == 0xFFFF -> null
            word and 0x8000 != 0 -> {
                val code = word and 0x1FF
                val digits = "%03o".format(code)
                val sense = if (word and 0x4000 != 0) "I" else "N"
                "D$digits$sense"
            }
            else -> java.lang.String.format(java.util.Locale.US, "%.1f Hz", word / 10.0)
        }

        private fun contacts(bytes: ByteArray): List<BackupContact> {
            if (!hasContacts(bytes)) return emptyList()
            val declared = u32(bytes, IDDB_BASE + 4)
            val room = (bytes.size - IDDB_BASE - IDDB_RECORDS) / IDDB_REC
            val count = minOf(declared, room.toLong()).toInt()
            return (0 until count).map { i ->
                val at = IDDB_BASE + IDDB_RECORDS + i * IDDB_REC
                val id = (bytes[at].toInt() and 0xFF).toLong() or
                    ((bytes[at + 1].toInt() and 0xFF).toLong() shl 8) or
                    ((bytes[at + 2].toInt() and 0xFF).toLong() shl 16)
                BackupContact(id, text(bytes, at + 3, 7), text(bytes, at + 10, 14))
            }
        }
    }
}

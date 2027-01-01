package com.billmongan.galena.companion.bench

import java.util.Locale

/**
 * The bench telemetry record (docs/BENCH-TELEMETRY.md, `src/bench.h`): one fixed 16-byte little-endian
 * record of what a session did. [parse] returns null when the record is short or its magic is not `GBT1`.
 * A field is null when it is not known, so a missing value is never read as zero.
 */
data class BenchTelemetry(
    val uptimeS: Int?,
    val stackFree: Int?,
    val resets: Int?,
    val cause: Int?,
    val vec: Int?,
    val crashes: Int?,
    val battMv: Int?,
    val satfix: Int?,
    val crcBad: Int?,
) {
    /** One short line for the screen, in the document's field order. */
    fun describe(): String = String.format(
        Locale.US,
        "uptime=%s s stack=%s B resets=%s cause=%s vec=%s crashes=%s batt=%s mV satfix=%s crc_bad=%s",
        uptimeS ?: "unknown",
        stackFree ?: "unknown",
        resets ?: "unknown",
        cause ?: "unknown",
        vec ?: "unknown",
        crashes ?: "unknown",
        battMv ?: "unknown",
        satfix?.let { String.format(Locale.US, "0x%02X", it) } ?: "unknown",
        crcBad ?: "unknown",
    )

    companion object {
        private const val MAGIC = 0x47425431

        /** Parses the 16-byte record; null when it is short or the magic is wrong. */
        fun parse(b: ByteArray): BenchTelemetry? {
            if (b.size < 16) return null
            if (le32(b, 0) != MAGIC) return null
            return BenchTelemetry(
                uptimeS = le16(b, 4),
                stackFree = le16(b, 6),
                resets = b[8].toInt() and 0xFF,
                cause = b[9].toInt() and 0xFF,
                vec = b[10].toInt() and 0xFF,
                crashes = b[11].toInt() and 0xFF,
                battMv = le16(b, 12),
                satfix = b[14].toInt() and 0xFF,
                crcBad = b[15].toInt() and 0xFF,
            )
        }

        private fun le16(b: ByteArray, at: Int): Int =
            (b[at].toInt() and 0xFF) or ((b[at + 1].toInt() and 0xFF) shl 8)

        private fun le32(b: ByteArray, at: Int): Int =
            (b[at].toInt() and 0xFF) or ((b[at + 1].toInt() and 0xFF) shl 8) or
                ((b[at + 2].toInt() and 0xFF) shl 16) or ((b[at + 3].toInt() and 0xFF) shl 24)
    }
}

/**
 * The difference between two records in plain words, naming only the fields that changed. Uptime wraps
 * at 65535 s as the document says, so its difference is taken across one wrap. A field that is unknown
 * on either side is left out: there is no difference to name.
 */
fun telemetryDiff(before: BenchTelemetry, after: BenchTelemetry): List<String> {
    val out = ArrayList<String>()
    if (before.uptimeS != null && after.uptimeS != null) {
        val up = after.uptimeS - before.uptimeS
        if (up != 0) out += "Uptime +${if (up < 0) up + 65536 else up} s."
    }
    if (before.stackFree != null && after.stackFree != null && after.stackFree != before.stackFree) {
        out += "Stack low water ${signed(after.stackFree - before.stackFree)} B."
    }
    if (before.resets != null && after.resets != null && after.resets != before.resets) {
        out += "Power-ons ${signed(after.resets - before.resets)}."
    }
    if (before.crashes != null && after.crashes != null && after.crashes != before.crashes) {
        out += "Crashes ${signed(after.crashes - before.crashes)}."
    }
    if (before.crcBad != null && after.crcBad != null && after.crcBad != before.crcBad) {
        out += "Bad-CRC digital frames ${signed(after.crcBad - before.crcBad)}."
    }
    if (before.battMv != null && after.battMv != null && after.battMv != before.battMv) {
        out += "Battery ${signed(after.battMv - before.battMv)} mV."
    }
    if (before.cause != null && after.cause != null && after.cause != before.cause) {
        out += "Last start cause ${after.cause} (was ${before.cause})."
    }
    if (before.vec != null && after.vec != null && after.vec != before.vec) {
        out += "Crash vector ${after.vec} (was ${before.vec})."
    }
    if (before.satfix != null && after.satfix != null && after.satfix != before.satfix) {
        out += String.format(Locale.US, "GPS fix byte 0x%02X (was 0x%02X).", after.satfix, before.satfix)
    }
    if (out.isEmpty()) out += "No change."
    return out
}

private fun signed(d: Int): String = if (d >= 0) "+$d" else "$d"

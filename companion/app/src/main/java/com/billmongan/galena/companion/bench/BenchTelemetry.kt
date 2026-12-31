package com.billmongan.galena.companion.bench

import java.util.Locale

/**
 * The bench telemetry record (docs/BENCH-TELEMETRY.md, `src/bench.h`): one fixed 16-byte little-endian
 * record of what a session did. [parse] returns null when the record is short or its magic is not `GBT1`.
 */
data class BenchTelemetry(
    val uptimeS: Int,
    val stackFree: Int,
    val resets: Int,
    val cause: Int,
    val vec: Int,
    val crashes: Int,
    val battMv: Int,
    val satfix: Int,
    val crcBad: Int,
) {
    /** One short line for the screen, in the document's field order. */
    fun describe(): String = String.format(
        Locale.US,
        "uptime=%d s stack=%d B resets=%d cause=%d vec=%d crashes=%d batt=%d mV satfix=0x%02X crc_bad=%d",
        uptimeS, stackFree, resets, cause, vec, crashes, battMv, satfix, crcBad,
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
 * at 65535 s as the document says, so its difference is taken across one wrap.
 */
fun telemetryDiff(before: BenchTelemetry, after: BenchTelemetry): List<String> {
    val out = ArrayList<String>()
    val up = after.uptimeS - before.uptimeS
    if (up != 0) out += "Uptime +${if (up < 0) up + 65536 else up} s."
    if (after.stackFree != before.stackFree) out += "Stack low water ${signed(after.stackFree - before.stackFree)} B."
    if (after.resets != before.resets) out += "Power-ons ${signed(after.resets - before.resets)}."
    if (after.crashes != before.crashes) out += "Crashes ${signed(after.crashes - before.crashes)}."
    if (after.crcBad != before.crcBad) out += "Bad-CRC digital frames ${signed(after.crcBad - before.crcBad)}."
    if (after.battMv != before.battMv) out += "Battery ${signed(after.battMv - before.battMv)} mV."
    if (after.cause != before.cause) out += "Last start cause ${after.cause} (was ${before.cause})."
    if (after.vec != before.vec) out += "Crash vector ${after.vec} (was ${before.vec})."
    if (after.satfix != before.satfix) {
        out += String.format(Locale.US, "GPS fix byte 0x%02X (was 0x%02X).", after.satfix, before.satfix)
    }
    if (out.isEmpty()) out += "No change."
    return out
}

private fun signed(d: Int): String = if (d >= 0) "+$d" else "$d"

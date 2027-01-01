package com.billmongan.galena.companion.bench

import android.content.Context
import com.billmongan.galena.companion.log.SavedListStore
import org.json.JSONObject
import java.io.File

/** Where the bench marks, notes and telemetry live on the phone, beside the app's other saved files. */
internal fun benchFile(context: Context): File = File(context.filesDir, "galena-bench.json")

/** One check's saved bench state: its mark, its note and its telemetry pair. The check's own text is static. */
data class BenchRow(
    val id: String,
    val mark: BenchMark,
    val note: String,
    val before: BenchTelemetry?,
    val after: BenchTelemetry?,
    val firmware: String = "unknown",
)

/**
 * The bench marks, notes and telemetry, kept in the app's own file under [SavedListStore]'s rules: an
 * unreadable file is copied aside and saving refuses until that copy exists, one lock guards every
 * change, and each write goes to a temp file and is renamed over. Nothing here touches a radio.
 */
class BenchStore(file: File) : SavedListStore(file) {

    /** The saved rows keyed by check id. A check with no saved row is simply absent. */
    fun rows(): Map<String, BenchRow> = loadedRows().map { it.toRow() }.associateBy { it.id }

    /**
     * The last radio version read, kept beside the rows so Save and Share agree after a restart. Blank
     * when no version was ever read, which the report writes as `unknown`.
     */
    fun firmware(): String =
        loadedRows().mapNotNull { it.optString("firmware").takeIf(String::isNotBlank) }.firstOrNull()
            ?: "unknown"

    /** Replaces the saved rows. */
    fun save(rows: List<BenchRow>) {
        synchronized(writeLock) { store(rows.map { it.toJson() }) }
    }

    private fun JSONObject.toRow(): BenchRow = BenchRow(
        id = optString("id"),
        mark = runCatching { BenchMark.valueOf(optString("mark")) }.getOrDefault(BenchMark.UNRUN),
        note = optString("note"),
        before = optJSONObject("before")?.toTelemetry(),
        after = optJSONObject("after")?.toTelemetry(),
        firmware = optString("firmware").ifBlank { "unknown" },
    )

    private fun BenchRow.toJson(): JSONObject = JSONObject()
        .put("id", id)
        .put("mark", mark.name)
        .put("note", note)
        .put("firmware", firmware.ifBlank { "unknown" })
        .put("before", before?.toJson() ?: JSONObject.NULL)
        .put("after", after?.toJson() ?: JSONObject.NULL)

    private fun JSONObject.toTelemetry(): BenchTelemetry = BenchTelemetry(
        uptimeS = optIntOrNull("uptimeS"),
        stackFree = optIntOrNull("stackFree"),
        resets = optIntOrNull("resets"),
        cause = optIntOrNull("cause"),
        vec = optIntOrNull("vec"),
        crashes = optIntOrNull("crashes"),
        battMv = optIntOrNull("battMv"),
        satfix = optIntOrNull("satfix"),
        crcBad = optIntOrNull("crcBad"),
    )

    /** A field that is absent or JSON null is unknown, not zero. */
    private fun JSONObject.optIntOrNull(key: String): Int? =
        if (has(key) && !isNull(key)) optInt(key) else null

    private fun BenchTelemetry.toJson(): JSONObject = JSONObject()
        .put("uptimeS", uptimeS ?: JSONObject.NULL)
        .put("stackFree", stackFree ?: JSONObject.NULL)
        .put("resets", resets ?: JSONObject.NULL)
        .put("cause", cause ?: JSONObject.NULL)
        .put("vec", vec ?: JSONObject.NULL)
        .put("crashes", crashes ?: JSONObject.NULL)
        .put("battMv", battMv ?: JSONObject.NULL)
        .put("satfix", satfix ?: JSONObject.NULL)
        .put("crcBad", crcBad ?: JSONObject.NULL)
}

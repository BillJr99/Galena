package com.billmongan.galena.companion.bench

import org.json.JSONArray
import org.json.JSONObject

/** One check's row in the report: the check, its mark, its note and its telemetry pair. */
data class BenchReportRow(
    val check: BenchCheck,
    val mark: BenchMark,
    val note: String,
    val before: BenchTelemetry?,
    val after: BenchTelemetry?,
    val diff: List<String>,
)

/** The whole report as plain text, the form the user reads before saving or sharing. */
fun benchReportText(firmware: String, rows: List<BenchReportRow>): String = buildString {
    val counts = BenchMark.values().associateWith { m -> rows.count { it.mark == m } }
    appendLine("GALENA BENCH REPORT")
    appendLine("firmware=$firmware")
    appendLine(
        "pass=${counts[BenchMark.PASS] ?: 0} fail=${counts[BenchMark.FAIL] ?: 0} " +
            "skip=${counts[BenchMark.SKIP] ?: 0} unrun=${counts[BenchMark.UNRUN] ?: 0}",
    )
    for (r in rows) {
        appendLine()
        appendLine("${r.check.id} ${r.mark.word}${if (r.check.needsTx) " TX" else ""}: ${r.check.title}")
        appendLine("  ${r.check.steps}")
        appendLine("  pass: ${r.check.pass}")
        r.before?.let { appendLine("  before: ${it.describe()}") }
        r.after?.let { appendLine("  after: ${it.describe()}") }
        r.diff.forEach { appendLine("  $it") }
        if (r.note.isNotBlank()) appendLine("  note: ${r.note}")
    }
    appendLine()
}

/** The same report as JSON, so the web page and a workbench can read it. */
fun benchReportJson(firmware: String, rows: List<BenchReportRow>): String {
    val o = JSONObject()
    o.put("firmware", firmware)
    o.put("pass", rows.count { it.mark == BenchMark.PASS })
    o.put("fail", rows.count { it.mark == BenchMark.FAIL })
    o.put("skip", rows.count { it.mark == BenchMark.SKIP })
    o.put("unrun", rows.count { it.mark == BenchMark.UNRUN })
    val arr = JSONArray()
    for (r in rows) {
        val c = JSONObject()
        c.put("id", r.check.id)
        c.put("title", r.check.title)
        c.put("needsTx", r.check.needsTx)
        c.put("mark", r.mark.word)
        c.put("steps", r.check.steps)
        c.put("pass", r.check.pass)
        c.put("note", r.note)
        r.before?.let { c.put("before", telemetryJson(it)) }
        r.after?.let { c.put("after", telemetryJson(it)) }
        if (r.diff.isNotEmpty()) c.put("diff", JSONArray(r.diff))
        arr.put(c)
    }
    o.put("checks", arr)
    return o.toString(2)
}

private fun telemetryJson(t: BenchTelemetry): JSONObject = JSONObject()
    .put("uptimeS", t.uptimeS)
    .put("stackFree", t.stackFree)
    .put("resets", t.resets)
    .put("cause", t.cause)
    .put("vec", t.vec)
    .put("crashes", t.crashes)
    .put("battMv", t.battMv)
    .put("satfix", t.satfix)
    .put("crcBad", t.crcBad)

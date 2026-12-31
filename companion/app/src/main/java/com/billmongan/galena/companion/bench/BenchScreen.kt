package com.billmongan.galena.companion.bench

import android.content.Context
import android.net.Uri
import android.os.Handler
import android.os.Looper
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import com.billmongan.galena.companion.BackupController
import com.billmongan.galena.companion.Dm32Session
import com.billmongan.galena.companion.SerialPort
import com.billmongan.galena.companion.parseIdentity
import com.billmongan.galena.companion.readoutFailure
import kotlin.concurrent.thread
import kotlinx.coroutines.delay

/**
 * The bench: one card per check in [allChecks], the three backup checks first. Every card carries its
 * steps, what counts as a pass, a mark (Unrun, Pass, Fail, Skip), a note, a TX mark and, once the three
 * backup checks are Pass, a telemetry before/after pair. Nothing here keys the radio and nothing leaves
 * the phone: the marks, notes and telemetry are kept in the app's own saved file (BenchStore) and in
 * this composition, and the only cable commands are the read-only `v` and `I` of docs/BENCH-TELEMETRY.md.
 * A check from docs/BENCH-TESTS.md stays disabled with a note until the full backup, backup verified
 * and restore steps checks are all Pass.
 */
@Composable
fun BenchSection(port: () -> SerialPort? = { null }, onDisconnected: () -> Unit = {}) {
    val ctx = LocalContext.current
    val store = remember { BenchStore(benchFile(ctx)) }
    val saved = remember { store.rows() }
    val marks = remember {
        mutableStateMapOf<String, BenchMark>().apply {
            allChecks.forEach { put(it.id, BenchMark.UNRUN) }
            saved.forEach { (id, row) -> put(id, row.mark) }
        }
    }
    val notes = remember {
        mutableStateMapOf<String, String>().apply { saved.forEach { (id, row) -> put(id, row.note) } }
    }
    val before = remember {
        mutableStateMapOf<String, BenchTelemetry>().apply {
            saved.forEach { (id, row) -> row.before?.let { put(id, it) } }
        }
    }
    val after = remember {
        mutableStateMapOf<String, BenchTelemetry>().apply {
            saved.forEach { (id, row) -> row.after?.let { put(id, it) } }
        }
    }
    val diffs = remember { mutableStateMapOf<String, List<String>>() }
    val note = remember { mutableStateOf("") }
    val busy = remember { mutableStateOf(false) }
    var reportOpen by remember { mutableStateOf(false) }
    var reportText by remember { mutableStateOf("") }
    var reportJson by remember { mutableStateOf("") }
    var noteSaveTick by remember { mutableStateOf(0) }
    val backupDone = backupChecks.all { marks[it.id] == BenchMark.PASS }

    /** Writes the current marks, notes and telemetry to the app's own file under SavedListStore's rules. */
    fun persist() {
        store.save(
            allChecks.map { c ->
                BenchRow(c.id, marks[c.id] ?: BenchMark.UNRUN, notes[c.id].orEmpty(), before[c.id], after[c.id])
            },
        )
    }

    // A note is typed a character at a time, so it is written a beat after the last keystroke; a mark or
    // a telemetry read is written at once.
    LaunchedEffect(noteSaveTick) {
        if (noteSaveTick == 0) return@LaunchedEffect
        delay(400)
        persist()
    }

    // A note typed in the last beat before the screen closes is written at once, so a rotation or
    // leaving inside the debounce cannot lose it.
    DisposableEffect(Unit) { onDispose { persist() } }
    val counts = BenchMark.values().associateWith { m -> allChecks.count { marks[it.id] == m } }

    /** Fills both report forms from the current marks, notes and telemetry. */
    fun fillReport(firmware: String) {
        val rows = allChecks.map { c ->
            BenchReportRow(
                check = c,
                mark = marks[c.id] ?: BenchMark.UNRUN,
                note = notes[c.id].orEmpty(),
                before = before[c.id],
                after = after[c.id],
                diff = diffs[c.id].orEmpty(),
            )
        }
        reportText = benchReportText(firmware, rows)
        reportJson = benchReportJson(firmware, rows)
        reportOpen = true
    }

    /** Reads the 16-byte record once and stores it as the before or after side of one check. */
    fun readTelemetry(checkId: String, isBefore: Boolean) {
        if (busy.value) return
        val p = port() ?: run { note.value = "Connect the radio first."; return }
        busy.value = true
        note.value = if (isBefore) "Reading telemetry before..." else "Reading telemetry after..."
        thread {
            val r = runCatching { Dm32Session(p).benchTelemetry() }
            Handler(Looper.getMainLooper()).post {
                busy.value = false
                r.fold(
                    onSuccess = { bytes ->
                        val t = bytes?.let { BenchTelemetry.parse(it) }
                        if (t == null) {
                            note.value = "This firmware has no bench record."
                        } else {
                            if (isBefore) before[checkId] = t else after[checkId] = t
                            val b = before[checkId]; val a = after[checkId]
                            if (b != null && a != null) diffs[checkId] = telemetryDiff(b, a)
                            persist()
                            note.value = if (isBefore) "Telemetry before read." else "Telemetry after read."
                        }
                    },
                    onFailure = {
                        note.value = readoutFailure("Bench telemetry", it)
                        if (it.message == BackupController.CABLE_UNPLUGGED ||
                            it.message == BackupController.UNEXPECTED_ANSWER
                        ) {
                            onDisconnected()
                        }
                    },
                )
            }
        }
    }

    /** Reads the radio's own version for the report header, then shows the whole report. */
    fun openReport() {
        if (busy.value) return
        val p = port()
        if (p == null) { fillReport("unknown"); return }
        busy.value = true
        note.value = "Reading the radio's version..."
        thread {
            val r = runCatching { parseIdentity(Dm32Session(p).identity()).version }
            Handler(Looper.getMainLooper()).post {
                busy.value = false
                note.value = "Report ready."
                fillReport(r.getOrElse { "unknown" })
            }
        }
    }

    val saveText = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("text/plain")) { uri ->
        note.value = when {
            uri == null -> "Report not saved."
            writeReport(ctx, uri, reportText) -> "Report saved."
            else -> "The report could not be written."
        }
    }
    val saveJson = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("application/json")) { uri ->
        note.value = when {
            uri == null -> "Report not saved."
            writeReport(ctx, uri, reportJson) -> "Report saved."
            else -> "The report could not be written."
        }
    }

    Text("Bench tests", style = MaterialTheme.typography.titleMedium)
    Text(
        "Pass ${counts[BenchMark.PASS] ?: 0}, Fail ${counts[BenchMark.FAIL] ?: 0}, " +
            "Skip ${counts[BenchMark.SKIP] ?: 0}, Unrun ${counts[BenchMark.UNRUN] ?: 0}.",
        style = MaterialTheme.typography.bodySmall,
    )
    Text(
        "Nothing here keys the radio and nothing is sent. A TX check is done by hand into a dummy load on an amateur band.",
        style = MaterialTheme.typography.bodySmall,
    )
    if (note.value.isNotEmpty()) Text(note.value, style = MaterialTheme.typography.bodySmall)
    OutlinedButton(onClick = { openReport() }, enabled = !busy.value, modifier = Modifier.fillMaxWidth()) {
        Text("Report")
    }
    allChecks.forEach { check ->
        val isBackup = check.section == null
        val enabled = isBackup || backupDone
        BenchCard(
            check = check,
            mark = marks[check.id] ?: BenchMark.UNRUN,
            noteText = notes[check.id].orEmpty(),
            enabled = enabled,
            blocked = !isBackup && !backupDone,
            busy = busy.value,
            before = before[check.id],
            after = after[check.id],
            diff = diffs[check.id].orEmpty(),
            onMark = { marks[check.id] = it; persist() },
            onNote = { notes[check.id] = it; noteSaveTick++ },
            onReadTelemetry = { readTelemetry(check.id, it) },
        )
    }

    if (reportOpen) {
        AlertDialog(
            onDismissRequest = { reportOpen = false },
            title = { Text("Bench report") },
            text = {
                Column(Modifier.heightIn(max = 420.dp).verticalScroll(rememberScrollState())) {
                    Text(reportText)
                }
            },
            confirmButton = {
                TextButton(onClick = { saveText.launch("galena-bench.txt") }) { Text("Save text") }
            },
            dismissButton = {
                TextButton(onClick = { saveJson.launch("galena-bench.json") }) { Text("Save JSON") }
            },
        )
    }
}

/** Writes [text] to the user's chosen [uri]; the report leaves the phone only through this picker. */
private fun writeReport(ctx: Context, uri: Uri, text: String): Boolean = runCatching {
    ctx.contentResolver.openOutputStream(uri)?.use { it.write(text.toByteArray(Charsets.UTF_8)) }
        ?: error("Could not open the file for writing.")
}.isSuccess

@Composable
private fun BenchCard(
    check: BenchCheck,
    mark: BenchMark,
    noteText: String,
    enabled: Boolean,
    blocked: Boolean,
    busy: Boolean,
    before: BenchTelemetry?,
    after: BenchTelemetry?,
    diff: List<String>,
    onMark: (BenchMark) -> Unit,
    onNote: (String) -> Unit,
    onReadTelemetry: (Boolean) -> Unit,
) {
    Column(Modifier.fillMaxWidth()) {
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
            Text(check.title, style = MaterialTheme.typography.titleSmall)
            if (check.needsTx) {
                Text("TX", color = MaterialTheme.colorScheme.error, style = MaterialTheme.typography.labelLarge)
            }
        }
        Text(check.steps, style = MaterialTheme.typography.bodySmall)
        Text("Pass: ${check.pass}", style = MaterialTheme.typography.bodySmall)
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            BenchMark.values().forEach { m ->
                OutlinedButton(onClick = { onMark(m) }, enabled = enabled) { Text(m.word) }
            }
        }
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            OutlinedButton(onClick = { onReadTelemetry(true) }, enabled = enabled && !busy) { Text("Read before") }
            OutlinedButton(onClick = { onReadTelemetry(false) }, enabled = enabled && !busy) { Text("Read after") }
        }
        before?.let { Text("Before: ${it.describe()}", style = MaterialTheme.typography.bodySmall) }
        after?.let { Text("After: ${it.describe()}", style = MaterialTheme.typography.bodySmall) }
        diff.forEach { Text(it, style = MaterialTheme.typography.bodySmall) }
        OutlinedTextField(
            value = noteText,
            onValueChange = onNote,
            label = { Text("Note") },
            singleLine = true,
            enabled = enabled,
            modifier = Modifier.fillMaxWidth(),
        )
        if (blocked) {
            Text(
                "Finish the full backup, backup verified and restore steps checks first.",
                style = MaterialTheme.typography.bodySmall,
                color = MaterialTheme.colorScheme.error,
            )
        }
        if (mark != BenchMark.UNRUN) {
            Text("Marked ${mark.word}.", style = MaterialTheme.typography.bodySmall)
        }
    }
}

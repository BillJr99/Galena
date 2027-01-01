package com.billmongan.galena.companion.bench

import android.content.Context
import android.content.Intent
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
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import androidx.core.content.FileProvider
import com.billmongan.galena.companion.BackupController
import com.billmongan.galena.companion.BuildConfig
import com.billmongan.galena.companion.Dm32Session
import com.billmongan.galena.companion.SerialPort
import com.billmongan.galena.companion.parseIdentity
import com.billmongan.galena.companion.readoutFailure
import java.io.File
import java.time.Instant
import kotlin.concurrent.thread

/**
 * The bench: one card per check in [allChecks], the three backup checks first. Every card carries its
 * steps, what counts as a pass, a mark (Unrun, Pass, Fail, Skip), a note, a TX mark and, once the three
 * backup checks are Pass, a telemetry before/after pair. Nothing here keys the radio and nothing leaves
 * the phone: the marks, notes and telemetry are kept in the app's own saved file (BenchStore) and in
 * this composition, and the only cable commands are the read-only `v` and `I` of docs/BENCH-TELEMETRY.md.
 * A check from docs/BENCH-TESTS.md stays disabled with a note until the full backup, backup verified
 * and restore steps checks are all Pass.
 *
 * A mark, a note or a telemetry read is written to the saved file as soon as it happens, so an app kill
 * at any moment leaves the file whole. **Save results** and **Share** are on this screen, not only in
 * the report, and both send the same `galena-bench` JSON.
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
    var firmware by remember { mutableStateOf("unknown") }
    val appVersion = remember { runCatching { BuildConfig.VERSION_NAME }.getOrDefault("unknown") }
    val backupDone = backupChecks.all { marks[it.id] == BenchMark.PASS }

    /** Writes the current marks, notes and telemetry to the app's own file under SavedListStore's rules. */
    fun persist() {
        store.save(
            allChecks.map { c ->
                BenchRow(c.id, marks[c.id] ?: BenchMark.UNRUN, notes[c.id].orEmpty(), before[c.id], after[c.id])
            },
        )
    }

    // A mark, a note or a telemetry read is written at once, so a kill inside the screen cannot lose it.
    DisposableEffect(Unit) { onDispose { persist() } }
    val counts = BenchMark.values().associateWith { m -> allChecks.count { marks[it.id] == m } }

    /** The report rows from the current marks, notes and telemetry, with the diff recomputed. */
    fun reportRows(): List<BenchReportRow> = allChecks.map { c ->
        val b = before[c.id]
        val a = after[c.id]
        BenchReportRow(
            check = c,
            mark = marks[c.id] ?: BenchMark.UNRUN,
            note = notes[c.id].orEmpty(),
            before = b,
            after = a,
            diff = if (b != null && a != null) telemetryDiff(b, a) else diffs[c.id].orEmpty(),
        )
    }

    /** Fills both report forms from the current marks, notes and telemetry. */
    fun fillReport(fw: String) {
        val rows = reportRows()
        reportText = benchReportText(fw, rows)
        reportJson = benchReportJson(
            BenchReportHeader(fw, appVersion, Instant.now().toString()),
            rows,
        )
    }

    /** Reads the radio's own version for the report header, then runs [then] with it. */
    fun readFirmwareThen(then: (String) -> Unit) {
        if (busy.value) return
        val p = port()
        if (p == null) { then("unknown"); return }
        busy.value = true
        note.value = "Reading the radio's version..."
        thread {
            val r = runCatching { parseIdentity(Dm32Session(p).identity()).version }
            Handler(Looper.getMainLooper()).post {
                busy.value = false
                val fw = r.getOrElse { "unknown" }
                firmware = fw
                then(fw)
            }
        }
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

    fun openReport() {
        readFirmwareThen { fw ->
            fillReport(fw)
            note.value = "Report ready."
            reportOpen = true
        }
    }

    /** Writes the same JSON the report holds into the app's cache and opens the share sheet. */
    fun shareJson() {
        fillReport(firmware)
        val dir = File(ctx.cacheDir, "bench").apply { mkdirs() }
        val file = File(dir, benchReportFileName("json"))
        if (!runCatching { file.writeText(reportJson) }.isSuccess) {
            note.value = "The report could not be written."
            return
        }
        val uri = runCatching {
            FileProvider.getUriForFile(ctx, "${ctx.packageName}.fileprovider", file)
        }.getOrElse {
            note.value = "The report could not be shared."
            return
        }
        val send = Intent(Intent.ACTION_SEND).apply {
            type = "application/json"
            putExtra(Intent.EXTRA_STREAM, uri)
            addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_ACTIVITY_NEW_TASK)
        }
        val ok = runCatching { ctx.startActivity(Intent.createChooser(send, "Share bench results")) }.isSuccess
        note.value = if (ok) "Sharing the bench results." else "The report could not be shared."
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
    Row(horizontalArrangement = Arrangement.spacedBy(8.dp), modifier = Modifier.fillMaxWidth()) {
        OutlinedButton(
            onClick = { readFirmwareThen { fw -> fillReport(fw); saveJson.launch(benchReportFileName("json")) } },
            enabled = !busy.value,
            modifier = Modifier.weight(1f),
        ) { Text("Save results") }
        OutlinedButton(
            onClick = { readFirmwareThen { shareJson() } },
            enabled = !busy.value,
            modifier = Modifier.weight(1f),
        ) { Text("Share") }
    }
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
            diff = before[check.id]?.let { b -> after[check.id]?.let { a -> telemetryDiff(b, a) } }
                ?: diffs[check.id].orEmpty(),
            onMark = { marks[check.id] = it; persist() },
            onNote = { notes[check.id] = it; persist() },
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
                TextButton(onClick = { saveText.launch(benchReportFileName("txt")) }) { Text("Save text") }
            },
            dismissButton = {
                TextButton(onClick = { saveJson.launch(benchReportFileName("json")) }) { Text("Save JSON") }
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

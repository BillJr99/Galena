package com.billmongan.galena.companion.bench

import android.os.Handler
import android.os.Looper
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import com.billmongan.galena.companion.BackupController
import com.billmongan.galena.companion.Dm32Session
import com.billmongan.galena.companion.SerialPort
import com.billmongan.galena.companion.readoutFailure
import kotlin.concurrent.thread

/**
 * The bench: one card per check in [allChecks], the three backup checks first. Every card carries its
 * steps, what counts as a pass, a mark (Unrun, Pass, Fail, Skip), a note, a TX mark and, once the three
 * backup checks are Pass, a telemetry before/after pair. Nothing here keys the radio and nothing leaves
 * the phone: the marks, notes and telemetry live in this composition only, and the only cable command is
 * the read-only `v` of docs/BENCH-TELEMETRY.md. A check from docs/BENCH-TESTS.md stays disabled with a
 * note until the full backup, backup verified and restore steps checks are all Pass.
 */
@Composable
fun BenchSection(port: () -> SerialPort? = { null }, onDisconnected: () -> Unit = {}) {
    val marks = remember {
        mutableStateMapOf<String, BenchMark>().apply { allChecks.forEach { put(it.id, BenchMark.UNRUN) } }
    }
    val notes = remember { mutableStateMapOf<String, String>() }
    val before = remember { mutableStateMapOf<String, BenchTelemetry>() }
    val after = remember { mutableStateMapOf<String, BenchTelemetry>() }
    val diffs = remember { mutableStateMapOf<String, List<String>>() }
    val note = remember { mutableStateOf("") }
    val busy = remember { mutableStateOf(false) }
    val backupDone = backupChecks.all { marks[it.id] == BenchMark.PASS }
    val counts = BenchMark.values().associateWith { m -> allChecks.count { marks[it.id] == m } }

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
                        val t = BenchTelemetry.parse(bytes)
                        if (t == null) {
                            note.value = "The radio's bench telemetry record was not recognized."
                        } else {
                            if (isBefore) before[checkId] = t else after[checkId] = t
                            val b = before[checkId]; val a = after[checkId]
                            if (b != null && a != null) diffs[checkId] = telemetryDiff(b, a)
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
            onMark = { marks[check.id] = it },
            onNote = { notes[check.id] = it },
            onReadTelemetry = { readTelemetry(check.id, it) },
        )
    }
}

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

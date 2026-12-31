package com.billmongan.galena.companion.bench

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
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp

/**
 * The bench: one card per check in [allChecks], the three backup checks first. Every card carries its
 * steps, what counts as a pass, a mark (Unrun, Pass, Fail, Skip), a note and, for a check that keys the
 * transmitter, a TX mark. Nothing here keys the radio and nothing leaves the phone: the marks and notes
 * live in this composition only. A check that comes from docs/BENCH-TESTS.md stays disabled with a note
 * until the full backup, backup verified and restore steps checks are all Pass.
 */
@Composable
fun BenchSection() {
    val marks = remember {
        mutableStateMapOf<String, BenchMark>().apply { allChecks.forEach { put(it.id, BenchMark.UNRUN) } }
    }
    val notes = remember { mutableStateMapOf<String, String>() }
    val backupDone = backupChecks.all { marks[it.id] == BenchMark.PASS }
    val counts = BenchMark.values().associateWith { m -> allChecks.count { marks[it.id] == m } }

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
    allChecks.forEach { check ->
        val isBackup = check.section == null
        BenchCard(
            check = check,
            mark = marks[check.id] ?: BenchMark.UNRUN,
            note = notes[check.id].orEmpty(),
            enabled = isBackup || backupDone,
            blocked = !isBackup && !backupDone,
            onMark = { marks[check.id] = it },
            onNote = { notes[check.id] = it },
        )
    }
}

@Composable
private fun BenchCard(
    check: BenchCheck,
    mark: BenchMark,
    note: String,
    enabled: Boolean,
    blocked: Boolean,
    onMark: (BenchMark) -> Unit,
    onNote: (String) -> Unit,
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
        OutlinedTextField(
            value = note,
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

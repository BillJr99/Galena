package com.billmongan.galena.companion.net

import android.content.Context
import android.net.Uri
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Checkbox
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import com.billmongan.galena.companion.log.ContactStore
import com.billmongan.galena.companion.channels.FileFormat
import com.billmongan.galena.companion.channels.mimeFor
import androidx.compose.runtime.rememberCoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.File

/** Where the open net lives on the phone, beside the contact log. */
internal fun netFile(context: Context): File = File(context.filesDir, "galena-net.json")

/**
 * Net control: start a net, check stations in as they arrive, edit or delete one with an undo, close the net,
 * and export the sheet as text or CSV through the system file picker. Nothing here reads a radio.
 */
@Composable
fun NetSection(contactStore: ContactStore, onImported: () -> Unit) {
    val ctx = LocalContext.current
    val scope = rememberCoroutineScope()
    val store = remember { NetStore(netFile(ctx)) }
    var displayedNet by remember { mutableStateOf(store.net) }
    var canUndo by remember { mutableStateOf(store.canUndoDelete) }
    var checkIns by remember { mutableStateOf(store.checkIns) }
    var damaged by remember { mutableStateOf(store.damaged) }
    var message by remember { mutableStateOf<String?>(null) }
    var adding by remember { mutableStateOf(false) }
    var editing by remember { mutableStateOf<NetCheckIn?>(null) }
    var choosing by remember { mutableStateOf(false) }
    var starting by remember { mutableStateOf(store.net.name.isEmpty()) }
    var logPick by remember { mutableStateOf(false) }
    var picked by remember { mutableStateOf(setOf<String>()) }

    /** Puts the store's own state back on screen after a change. */
    fun changed(text: String? = null) {
        displayedNet = store.net
        canUndo = store.canUndoDelete
        checkIns = store.checkIns
        damaged = store.damaged
        message = text ?: store.message
    }

    var busy by remember { mutableStateOf(false) }
    fun perform(afterSave: () -> Unit = {}, action: () -> String?) {
        if (busy) return
        busy = true
        scope.launch {
            try {
                val result = withContext(Dispatchers.IO) { action() }
                afterSave()
                changed(result)
            } catch (e: kotlinx.coroutines.CancellationException) {
                throw e
            } catch (e: Exception) {
                changed(e.message ?: "Could not save the net.")
            } finally {
                busy = false
            }
        }
    }

    fun export(uri: Uri?, csv: Boolean) {
        if (uri == null) return
        perform {
            val text = if (csv) store.toCsvRows().joinToString("\n") else store.toText()
            write(ctx, uri, text.toByteArray())
            "Exported ${store.checkIns.size} check-in(s)."
        }
    }

    val saveText = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("text/plain")) { export(it, false) }
    val saveCsv = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument(mimeFor(FileFormat.CHIRP))) { export(it, true) }

    Column(Modifier.fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(8.dp)) {
        Text("Net control", style = MaterialTheme.typography.titleMedium)
        Text(message ?: "")
        damaged?.let { Text(it, color = MaterialTheme.colorScheme.error) }

        Text(
            if (displayedNet.endedUtc != null) {
                "Closed: ${displayedNet.name} on ${displayedNet.frequency}, started ${displayedNet.startedUtc}, ended ${displayedNet.endedUtc}"
            } else {
                "In session: ${displayedNet.name} on ${displayedNet.frequency}, started ${displayedNet.startedUtc}"
            },
        )

        Row(Modifier.horizontalScroll(rememberScrollState()), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            OutlinedButton(enabled = !busy, onClick = { starting = true }) {
                Text(if (displayedNet.endedUtc == null && displayedNet.name.isNotBlank()) "Rename net" else "Start a net")
            }
            if (displayedNet.endedUtc == null) {
                OutlinedButton(enabled = !busy, onClick = { perform {
                    store.close()
                    "Net closed."
                } }) { Text("Close net") }
                OutlinedButton(enabled = !busy, onClick = { adding = true }) { Text("Check in") }
            } else {
                OutlinedButton(enabled = !busy, onClick = { perform {
                    store.reopen()
                    "Net reopened."
                } }) { Text("Open again") }
            }
            OutlinedButton(enabled = !busy, onClick = { choosing = true }) { Text("Export") }
        }

        if (canUndo) {
            OutlinedButton(
                enabled = !busy,
                onClick = { perform {
                    store.undoDelete()
                    "Delete undone."
                } },
                modifier = Modifier.fillMaxWidth(),
            ) { Text("Undo delete") }
        }

        LazyColumn(Modifier.fillMaxWidth().heightIn(max = 240.dp)) {
            itemsIndexed(checkIns) { _, c ->
                Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
                    Text("${c.number} ${c.call} ${c.name} ${c.location} ${c.timeUtc} ${c.status}${if (c.traffic) " traffic: ${c.note}" else ""}")
                    TextButton(enabled = !busy, onClick = { editing = c }) { Text("Edit") }
                    TextButton(enabled = !busy, onClick = { perform {
                        store.delete(c.id)
                        "Deleted."
                    } }) { Text("Delete") }
                }
            }
        }
    }

    if (starting) {
        StartNetDialog(
            initial = displayedNet,
            onDismiss = { starting = false },
            onSave = { name, freq, at ->
                perform({ starting = false }) {
                    store.start(name, freq, at)
                    "Net saved."
                }
            },
        )
    }

    if (adding) {
        CheckInDialog(
            onDismiss = { adding = false },
            onSave = { entry ->
                perform({ adding = false }) {
                    store.checkIn(entry)?.let { "${it.call} is number ${it.number}." }
                }
            },
        )
    }

    editing?.let { current ->
        CheckInDialog(
            initial = current,
            onDismiss = { editing = null },
            onSave = { entry ->
                perform({ editing = null }) {
                    store.edit(current.id, entry)
                    "Check-in saved."
                }
            },
        )
    }

    if (choosing) {
        AlertDialog(
            onDismissRequest = { choosing = false },
            title = { Text("Export the net") },
            text = {
                Column {
                    TextButton(onClick = { choosing = false; saveText.launch("galena-net.txt") }) { Text("As text") }
                    TextButton(onClick = { choosing = false; saveCsv.launch("galena-net.csv") }) { Text("As CSV") }
                    TextButton(onClick = { choosing = false; picked = checkIns.map { it.id }.toSet(); logPick = true }) {
                        Text("Add chosen to contact log")
                    }
                }
            },
            confirmButton = { TextButton(onClick = { choosing = false }) { Text("Close") } },
        )
    }

    if (logPick) {
        AlertDialog(
            onDismissRequest = { logPick = false },
            title = { Text("Add to contact log") },
            text = {
                Column(Modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                    if (checkIns.isEmpty()) Text("No check-ins yet.")
                    checkIns.forEach { c ->
                        Row {
                            Checkbox(
                                checked = c.id in picked,
                                onCheckedChange = { on -> picked = if (on) picked + c.id else picked - c.id },
                            )
                            Text("${c.number} ${c.call}")
                        }
                    }
                }
            },
            confirmButton = {
                TextButton(onClick = {
                    logPick = false
                    val chosen = checkIns.filter { it.id in picked }
                    perform(onImported) { addToLog(contactStore, chosen) }
                }) { Text("Add chosen") }
            },
            dismissButton = { TextButton(onClick = { logPick = false }) { Text("Cancel") } },
        )
    }
}

/** Writes [bytes] to the picked place, or throws so the screen can say why not. */
private fun write(ctx: Context, uri: Uri, bytes: ByteArray) {
    ctx.contentResolver.openOutputStream(uri)?.use { it.write(bytes) } ?: error("Could not open the file for writing.")
}

/**
 * Puts the chosen check-ins into the contact log through its importer, so the shared store does the saving. The
 * importer's own duplicate rules apply, which is what the person expects from "add to contact log". Returns
 * what the screen should say about it.
 */
internal fun addToLog(store: ContactStore, chosen: List<NetCheckIn>): String {
    val read = com.billmongan.galena.companion.log.AdifRead(chosen.map { it.toContact() }, emptyList(), 0, 0)
    val (added, already) = store.importContacts(read)
    return addToLogMessage(added, already)
}

/** What the screen says after adding: nothing when there was nothing to add, and the counts otherwise. */
internal fun addToLogMessage(added: Int, already: Int): String = when {
    added == 0 && already == 0 -> "No check-ins to add."
    added == 0 -> "Already in the contact log ($already)."
    already == 0 -> "Added $added to the contact log."
    else -> "Added $added to the contact log; $already were already there."
}

@Composable
private fun StartNetDialog(initial: Net, onDismiss: () -> Unit, onSave: (String, String, String) -> Unit) {
    val replacing = initial.endedUtc != null
    val renaming = !replacing && initial.name.isNotBlank()
    var name by remember { mutableStateOf(if (replacing) "" else initial.name) }
    var frequency by remember { mutableStateOf(initial.frequency) }
    var at by remember { mutableStateOf(if (renaming) initial.startedUtc else NetStore.nowUtc()) }
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text(if (renaming) "Rename net" else "Start a net") },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                if (replacing) Text("Starting a new net clears the previous check-ins. Cancel and export them first if you need a copy.")
                OutlinedTextField(value = name, onValueChange = { name = it }, label = { Text("Name") }, singleLine = true)
                OutlinedTextField(value = frequency, onValueChange = { frequency = it }, label = { Text("Frequency") }, singleLine = true)
                OutlinedTextField(value = at, onValueChange = { at = it }, label = { Text("Start time UTC (YYYY-MM-DD HH:MM)") }, singleLine = true)
            }
        },
        confirmButton = {
            TextButton(onClick = { if (name.isNotBlank() && at.isNotBlank()) onSave(name.trim(), frequency.trim(), at.trim()) }) {
                Text(if (renaming) "Save" else "Start")
            }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Cancel") } },
    )
}

@Composable
private fun CheckInDialog(
    initial: NetCheckIn? = null,
    onDismiss: () -> Unit,
    onSave: (NetCheckIn) -> Unit,
) {
    var call by remember { mutableStateOf(initial?.call ?: "") }
    var name by remember { mutableStateOf(initial?.name ?: "") }
    var location by remember { mutableStateOf(initial?.location ?: "") }
    var note by remember { mutableStateOf(initial?.note ?: "") }
    var traffic by remember { mutableStateOf(initial?.traffic ?: false) }
    var status by remember { mutableStateOf(initial?.status ?: "in") }
    var again by remember { mutableStateOf(false) }
    var error by remember { mutableStateOf<String?>(null) }
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text(if (initial == null) "Check in" else "Edit ${initial.call}") },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                OutlinedTextField(value = call, onValueChange = { call = it }, label = { Text("Call sign") }, singleLine = true)
                OutlinedTextField(value = name, onValueChange = { name = it }, label = { Text("Name") }, singleLine = true)
                OutlinedTextField(value = location, onValueChange = { location = it }, label = { Text("Location") }, singleLine = true)
                OutlinedTextField(value = note, onValueChange = { note = it }, label = { Text("Traffic note") }, singleLine = true)
                OutlinedButton(onClick = { status = if (status == "in") "short time" else if (status == "short time") "left" else "in" }) {
                    Text("Status: $status")
                }
                Row {
                    Checkbox(checked = traffic, onCheckedChange = { traffic = it })
                    Text("Has traffic")
                }
                if (initial == null) {
                    Row {
                        Checkbox(checked = again, onCheckedChange = { again = it })
                        Text("Check in again though the call is already there")
                    }
                }
                error?.let { Text(it, color = MaterialTheme.colorScheme.error) }
            }
        },
        confirmButton = {
            TextButton(onClick = {
                val c = call.trim()
                when {
                    c.isEmpty() -> error = "A call sign is required."
                    else -> onSave(
                        NetCheckIn(
                            id = initial?.id ?: java.util.UUID.randomUUID().toString(),
                            number = initial?.number ?: 0,
                            call = c,
                            name = name.trim(),
                            location = location.trim(),
                            traffic = traffic,
                            note = note.trim(),
                            status = status,
                            timeUtc = initial?.timeUtc ?: NetStore.nowUtc(),
                            allowRepeat = again,
                        ),
                    )
                }
            }) { Text(if (initial == null) "Check in" else "Apply") }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Cancel") } },
    )
}

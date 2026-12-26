package com.billmongan.galena.companion.log

import android.content.Context
import android.net.Uri
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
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
import com.billmongan.galena.companion.channels.FileFormat
import com.billmongan.galena.companion.channels.displayName
import com.billmongan.galena.companion.channels.mimeFor
import com.billmongan.galena.companion.channels.readText
import java.io.File
import java.util.UUID

/** Where the log lives on the phone, beside the app's other saved files. */
internal fun contactLogFile(context: Context): File =
    File(context.filesDir, "galena-contacts.json")

/** The bands the form offers, as the radio names them. */
private val BANDS = listOf("2 m", "70 cm", "6 m", "10 m", "15 m", "20 m")

/** The modes the form offers, as the radio names them. */
private val MODES = listOf("FM", "AM", "SSB", "CW", "DMR", "NXDN", "YSF", "D-STAR")

/**
 * The contact log: a list of contacts entered by hand, with add, edit, delete and undo, and ADIF import
 * and export through the system file picker. Nothing here reads a radio.
 */
@Composable
fun ContactLogSection() {
    val ctx = LocalContext.current
    val store = remember { ContactStore(contactLogFile(ctx)) }
    // The store is the file's own state; these are what the screen shows, refreshed after each change.
    var contacts by remember { mutableStateOf(store.contacts) }
    var damaged by remember { mutableStateOf(store.damaged) }
    var canUndo by remember { mutableStateOf(store.canUndoDelete()) }
    var status by remember { mutableStateOf("") }
    var editing by remember { mutableStateOf<Contact?>(null) }
    var adding by remember { mutableStateOf(false) }

    /** Puts the store's current list back on screen after a change. */
    fun changed() {
        contacts = store.contacts
        damaged = store.damaged
        canUndo = store.canUndoDelete()
    }

    /** Reads an ADIF file the person picked, adding what it holds to the log. */
    fun import(uri: Uri) {
        val name = displayName(ctx, uri) ?: "file"
        runCatching { readText(ctx, uri) }.fold(
            onSuccess = { text ->
                if (!looksLikeAdif(text)) {
                    status = "$name is not an ADIF file."
                    return
                }
                val read = readAdif(text)
                val kept = store.importContacts(read)
                changed()
                val parts = mutableListOf("$kept added from $name.")
                if (read.duplicates > 0) parts.add("${read.duplicates} duplicate(s) skipped.")
                if (read.skipped.isNotEmpty()) parts.add("${read.skipped.size} damaged record(s) skipped.")
                status = parts.joinToString(" ")
            },
            onFailure = { status = "Could not read $name." },
        )
    }

    val openAdif = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) import(uri)
    }
    val saveAdif = rememberLauncherForActivityResult(
        ActivityResultContracts.CreateDocument(mimeFor(FileFormat.ADIF)),
    ) { uri ->
        if (uri == null) return@rememberLauncherForActivityResult
        runCatching {
            ctx.contentResolver.openOutputStream(uri)?.use { out ->
                out.write(writeAdif(store.contacts).toByteArray(Charsets.UTF_8))
            } ?: error("Could not open the file for writing.")
        }.fold(
            onSuccess = { status = "Exported ${store.contacts.size} contact(s)." },
            onFailure = { status = it.message ?: "Could not export." },
        )
    }

    Column(Modifier.fillMaxWidth()) {
        Text("Contact log", style = MaterialTheme.typography.titleMedium)
        Text(status)
        damaged?.let { Text(it, color = MaterialTheme.colorScheme.error) }
        OutlinedButton(onClick = { adding = true }, modifier = Modifier.fillMaxWidth()) { Text("Add contact") }
        OutlinedButton(onClick = { openAdif.launch(arrayOf("*/*")) }, modifier = Modifier.fillMaxWidth()) { Text("Import ADIF") }
        OutlinedButton(
            onClick = { saveAdif.launch("galena-log.adif") },
            enabled = contacts.isNotEmpty(),
            modifier = Modifier.fillMaxWidth(),
        ) { Text("Export ADIF") }
        if (canUndo) {
            OutlinedButton(
                onClick = { store.undoDelete(); changed(); status = "Delete undone." },
                modifier = Modifier.fillMaxWidth(),
            ) { Text("Undo delete") }
        }

        if (adding) {
            ContactForm(
                initial = null,
                onDismiss = { adding = false },
                onSave = { entered ->
                    store.upsert(entered)
                    changed()
                    adding = false
                    status = "Saved ${entered.call}."
                },
            )
        }
        editing?.let { current ->
            ContactForm(
                initial = current,
                onDismiss = { editing = null },
                onSave = { entered ->
                    store.upsert(entered)
                    changed()
                    editing = null
                    status = "Saved ${entered.call}."
                },
            )
        }

        LazyColumn(modifier = Modifier.fillMaxWidth().heightIn(max = 260.dp)) {
            itemsIndexed(contacts, key = { _, c -> c.id }) { _, c ->
                Column(Modifier.fillMaxWidth()) {
                    Text("${c.timeUtc}  ${c.call}", style = MaterialTheme.typography.bodyLarge)
                    Text(
                        "${c.band} ${c.mode}  sent ${c.sentReport}  rcvd ${c.receivedReport}" +
                            (if (c.name.isNotEmpty()) "  ${c.name}" else ""),
                        style = MaterialTheme.typography.bodySmall,
                    )
                    OutlinedButton(onClick = { editing = c }) { Text("Edit") }
                    OutlinedButton(onClick = { store.delete(c.id); changed(); status = "Deleted ${c.call}." }) { Text("Delete") }
                }
            }
        }
    }
}

/** The add/edit dialog. A call sign is required; the time is UTC, seconds left off. */
@Composable
private fun ContactForm(
    initial: Contact?,
    onDismiss: () -> Unit,
    onSave: (Contact) -> Unit,
) {
    var timeUtc by remember { mutableStateOf(initial?.timeUtc ?: nowMinuteUtc()) }
    var call by remember { mutableStateOf(initial?.call ?: "") }
    var band by remember { mutableStateOf(initial?.band ?: "2 m") }
    var mode by remember { mutableStateOf(initial?.mode ?: "FM") }
    var sent by remember { mutableStateOf(initial?.sentReport ?: "") }
    var received by remember { mutableStateOf(initial?.receivedReport ?: "") }
    var name by remember { mutableStateOf(initial?.name ?: "") }
    var note by remember { mutableStateOf(initial?.note ?: "") }
    var error by remember { mutableStateOf<String?>(null) }

    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text(if (initial == null) "Add contact" else "Edit ${initial.call}") },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Field(timeUtc, { timeUtc = it }, "UTC time (YYYY-MM-DD HH:MM)")
                Field(call, { call = it }, "Call sign")
                ChoiceField("Band", BANDS, band) { band = it }
                ChoiceField("Mode", MODES, mode) { mode = it }
                Field(sent, { sent = it }, "Sent report")
                Field(received, { received = it }, "Received report")
                Field(name, { name = it }, "Name")
                Field(note, { note = it }, "Note")
                error?.let { Text(it, color = MaterialTheme.colorScheme.error) }
            }
        },
        confirmButton = {
            TextButton(onClick = {
                val c = call.trim()
                val t = timeUtc.trim()
                when {
                    c.isEmpty() -> error = "A call sign is required."
                    !CONTACT_TIME.matches(t) -> error = "Use the time as YYYY-MM-DD HH:MM in UTC."
                    else -> onSave(
                        Contact(
                            id = initial?.id ?: UUID.randomUUID().toString(),
                            timeUtc = t,
                            call = c,
                            band = band,
                            mode = mode,
                            sentReport = sent.trim(),
                            receivedReport = received.trim(),
                            name = name.trim(),
                            note = note.trim(),
                            extra = initial?.extra ?: emptyList(),
                        ),
                    )
                }
            }) { Text(if (initial == null) "Add" else "Apply") }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Cancel") } },
    )
}

@Composable
private fun Field(value: String, onChange: (String) -> Unit, label: String) {
    OutlinedTextField(value = value, onValueChange = onChange, label = { Text(label) }, singleLine = true)
}

/** A choice shown as the current value; tapping it lists every option, so a band or mode cannot be mistyped. */
@Composable
private fun ChoiceField(label: String, options: List<String>, value: String, onChange: (String) -> Unit) {
    var open by remember { mutableStateOf(false) }
    OutlinedButton(onClick = { open = true }, modifier = Modifier.fillMaxWidth()) { Text("$label: $value") }
    if (open) {
        AlertDialog(
            onDismissRequest = { open = false },
            title = { Text(label) },
            text = {
                Column(Modifier.verticalScroll(rememberScrollState())) {
                    options.forEach { option ->
                        TextButton(onClick = { onChange(option); open = false }, modifier = Modifier.fillMaxWidth()) {
                            Text(option)
                        }
                    }
                }
            },
            confirmButton = { TextButton(onClick = { open = false }) { Text("Close") } },
        )
    }
}

/** The current minute in UTC, as the form's starting time. */
private fun nowMinuteUtc(): String =
    java.text.SimpleDateFormat("yyyy-MM-dd HH:mm", java.util.Locale.US).apply {
        timeZone = java.util.TimeZone.getTimeZone("UTC")
    }.format(java.util.Date())

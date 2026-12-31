package com.billmongan.galena.companion.net

import android.content.Context
import android.net.Uri
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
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
import androidx.compose.runtime.rememberCoroutineScope
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.File

/** Where the saved messages live on the phone, beside the net and the contact log. */
internal fun messageFile(context: Context): File = File(context.filesDir, "galena-messages.json")

/**
 * ICS-213 general messages: fill in the public FEMA form, keep it on the phone under the same saved-file rules
 * as the contact log and the net, edit or delete one, and export every saved message as plain text through the
 * system file picker. Nothing here reads a radio.
 */
@Composable
fun MessageSection() {
    val ctx = LocalContext.current
    val scope = rememberCoroutineScope()
    var busy by remember { mutableStateOf(false) }
    val store = remember { MessageStore(messageFile(ctx)) }
    var messages by remember { mutableStateOf(store.messages) }
    var damaged by remember { mutableStateOf(store.damaged) }
    var error by remember { mutableStateOf<String?>(null) }
    var writing by remember { mutableStateOf<Message?>(null) }

    /** Puts the store's own state back on screen after a change. */
    fun changed(text: String? = null) {
        messages = store.messages
        damaged = store.damaged
        error = text
    }

    fun perform(success: String, closeEditor: Boolean = false, action: () -> Unit) {
        if (busy) return
        busy = true
        scope.launch {
            try {
                withContext(Dispatchers.IO) { action() }
                if (closeEditor) writing = null
                changed(success)
            } catch (e: CancellationException) {
                throw e
            } catch (e: Exception) {
                changed(e.message ?: "Could not update messages.")
            } finally {
                busy = false
            }
        }
    }

    val export = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("text/plain")) { uri ->
        if (uri == null) return@rememberLauncherForActivityResult
        perform("Exported ${messages.size} message(s).") { write(ctx, uri, store.toText().toByteArray()) }
    }

    Column(Modifier.fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(8.dp)) {
        Text("ICS-213 messages", style = MaterialTheme.typography.titleMedium)
        Text(
            "FEMA ICS-213 General Message. Messages stay on this phone until you export them.",
            style = MaterialTheme.typography.bodySmall,
        )
        error?.let { Text(it, color = MaterialTheme.colorScheme.error) }
        damaged?.let { Text(it, color = MaterialTheme.colorScheme.error) }

        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            OutlinedButton(enabled = !busy, onClick = { writing = Message() }) { Text("New message") }
            OutlinedButton(
                onClick = { export.launch("galena-ics-213.txt") },
                enabled = !busy && messages.isNotEmpty(),
            ) { Text("Export all") }
        }

        LazyColumn(Modifier.fillMaxWidth().heightIn(max = 240.dp)) {
            items(messages, key = { it.id }) { m ->
                Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceBetween) {
                    Text("${m.subject.ifBlank { "(no subject)" }} · ${m.to.ifBlank { "no addressee" }}")
                    TextButton(enabled = !busy, onClick = { writing = m }) { Text("Edit") }
                    TextButton(enabled = !busy, onClick = {
                        perform("Deleted.") { store.delete(m.id) }
                    }) { Text("Delete") }
                }
            }
        }
    }

    writing?.let { current ->
        MessageDialog(
            initial = current,
            onDismiss = { if (!busy) writing = null },
            busy = busy,
            onSave = { m ->
                perform("Saved.", closeEditor = true) {
                    if (store.messages.any { it.id == m.id }) store.edit(m.id, m) else store.save(m)
                }
            },
        )
    }
}

/** Writes [bytes] to the picked place, or throws so the screen can say why not. */
private fun write(ctx: Context, uri: Uri, bytes: ByteArray) {
    ctx.contentResolver.openOutputStream(uri)?.use { it.write(bytes) } ?: error("Could not open the file for writing.")
}

@Composable
private fun MessageDialog(initial: Message, busy: Boolean, onDismiss: () -> Unit, onSave: (Message) -> Unit) {
    var incident by remember { mutableStateOf(initial.incident) }
    var to by remember { mutableStateOf(initial.to) }
    var from by remember { mutableStateOf(initial.from) }
    var subject by remember { mutableStateOf(initial.subject) }
    val now = remember { NetStore.nowUtc() }
    var date by remember { mutableStateOf(initial.date.ifEmpty { now.substring(0, 10) }) }
    var time by remember { mutableStateOf(initial.time.ifEmpty { now.substring(11) }) }
    var body by remember { mutableStateOf(initial.body) }
    var approvedBy by remember { mutableStateOf(initial.approvedBy) }
    var position by remember { mutableStateOf(initial.position) }
    var reply by remember { mutableStateOf(initial.reply) }
    var repliedBy by remember { mutableStateOf(initial.repliedBy) }
    var replyPosition by remember { mutableStateOf(initial.replyPosition) }
    var replyDate by remember { mutableStateOf(initial.replyDate) }
    var replyTime by remember { mutableStateOf(initial.replyTime) }
    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text(if (initial.blank()) "New ICS-213 message" else "Edit ICS-213 message") },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                OutlinedTextField(value = incident, onValueChange = { incident = it }, label = { Text("Incident") }, singleLine = true)
                OutlinedTextField(value = to, onValueChange = { to = it }, label = { Text("To") }, singleLine = true)
                OutlinedTextField(value = from, onValueChange = { from = it }, label = { Text("From") }, singleLine = true)
                OutlinedTextField(value = subject, onValueChange = { subject = it }, label = { Text("Subject") }, singleLine = true)
                OutlinedTextField(value = date, onValueChange = { date = it }, label = { Text("Date") }, singleLine = true)
                OutlinedTextField(value = time, onValueChange = { time = it }, label = { Text("Time") }, singleLine = true)
                OutlinedTextField(value = body, onValueChange = { body = it }, label = { Text("Message") })
                OutlinedTextField(value = approvedBy, onValueChange = { approvedBy = it }, label = { Text("Approved by") }, singleLine = true)
                OutlinedTextField(value = position, onValueChange = { position = it }, label = { Text("Position") }, singleLine = true)
                OutlinedTextField(value = reply, onValueChange = { reply = it }, label = { Text("Reply") })
                OutlinedTextField(value = repliedBy, onValueChange = { repliedBy = it }, label = { Text("Replied by") }, singleLine = true)
                OutlinedTextField(value = replyPosition, onValueChange = { replyPosition = it }, label = { Text("Reply position") }, singleLine = true)
                OutlinedTextField(value = replyDate, onValueChange = { replyDate = it }, label = { Text("Reply date") }, singleLine = true)
                OutlinedTextField(value = replyTime, onValueChange = { replyTime = it }, label = { Text("Reply time") }, singleLine = true)
            }
        },
        confirmButton = { TextButton(enabled = !busy, onClick = { onSave(initial.copy(incident = incident.trim(), to = to.trim(), from = from.trim(), subject = subject.trim(), date = date.trim(), time = time.trim(), body = body.trim(), approvedBy = approvedBy.trim(), position = position.trim(), reply = reply.trim(), repliedBy = repliedBy.trim(), replyPosition = replyPosition.trim(), replyDate = replyDate.trim(), replyTime = replyTime.trim())) }) { Text("Save") } },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Cancel") } },
    )
}

package com.billmongan.galena.companion.channels

import android.content.Intent
import android.net.Uri
import androidx.activity.compose.BackHandler
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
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
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import org.json.JSONObject
import kotlin.concurrent.thread

/**
 * The codeplug editor on files: open a channel file or CHIRP CSV, check it, edit the channels, and save a clean
 * file. It never opens a serial port and never writes to a radio.
 *
 * The editor survives a configuration change, an edit is applied all at once or not at all, and a save goes either
 * to the file that was opened or to a new one the person picks. Nothing is written until the file is clean.
 */
@Composable
fun ChannelEditorSection() {
    val ctx = LocalContext.current
    // The editor survives a rotation: these four values are what the view model is rebuilt from, and they are put
    // back whenever the file changes.
    var savedFile by rememberSaveable { mutableStateOf("") }
    var savedFormat by rememberSaveable { mutableStateOf(FileFormat.CHANNELS.name) }
    var savedModified by rememberSaveable { mutableStateOf(0L) }
    var savedDirty by rememberSaveable { mutableStateOf(false) }
    var savedName by rememberSaveable { mutableStateOf<String?>(null) }
    var savedUri by rememberSaveable { mutableStateOf<String?>(null) }
    val vm = remember {
        ChannelEditViewModel(Limits.DM32).apply {
            if (savedFile.isNotEmpty()) restore(savedFile, savedFormat, savedModified, savedDirty)
        }
    }
    var openedName by remember { mutableStateOf(savedName) }
    var openedUri by remember { mutableStateOf(savedUri?.let(Uri::parse)) }
    var status by remember { mutableStateOf("Open a channel file or a CHIRP CSV to edit it.") }
    // These start from the restored view model, so a rotation shows the same list rather than an empty one.
    var problems by remember { mutableStateOf(vm.problems) }
    var channels by remember { mutableStateOf(vm.channels()) }
    var notices by remember { mutableStateOf(vm.txNotices()) }
    var dirty by remember { mutableStateOf(vm.dirty) }
    var editId by remember { mutableStateOf<String?>(null) }
    var addOpen by remember { mutableStateOf(false) }
    var busy by remember { mutableStateOf(false) }
    var confirmRemove by remember { mutableStateOf<String?>(null) }
    var pendingOpen by remember { mutableStateOf<Uri?>(null) }
    var confirmOpen by remember { mutableStateOf(false) }
    var confirmLeave by remember { mutableStateOf(false) }
    var chirpLosses by remember { mutableStateOf<List<String>>(emptyList()) }

    fun refresh() {
        problems = vm.problems
        channels = vm.channels()
        notices = vm.txNotices()
        dirty = vm.dirty
        val saved = vm.snapshot()
        savedFile = saved[0] as String
        savedFormat = saved[1] as String
        savedModified = saved[2] as Long
        savedDirty = saved[3] as Boolean
        savedName = openedName
        savedUri = openedUri?.toString()
    }

    fun takeWritePermission(uri: Uri) {
        runCatching {
            ctx.contentResolver.takePersistableUriPermission(
                uri,
                Intent.FLAG_GRANT_READ_URI_PERMISSION or Intent.FLAG_GRANT_WRITE_URI_PERMISSION,
            )
        }
    }

    /** Saves off the main thread, so a failed write is a message rather than a crash. */
    fun runSave(uri: Uri, saveAs: Boolean) {
        busy = true
        val target = SafTarget(ctx, uri)
        thread {
            val result = runCatching { if (saveAs) vm.saveAs(target) else vm.save(target) }
            android.os.Handler(ctx.mainLooper).post {
                busy = false
                result.fold(
                    onSuccess = { r ->
                        when (r) {
                            is SaveResult.Saved -> {
                                openedUri = uri
                                openedName = displayName(ctx, uri)
                                takeWritePermission(uri)
                                refresh()
                                status = "Saved ${openedName ?: "the file"}."
                            }
                            is SaveResult.Refused -> status = r.reason
                        }
                    },
                    onFailure = {
                        val reason = it.message ?: "Could not save."
                        status = if (reason.contains("Could not open the file for writing")) {
                            "$reason Use Save as."
                        } else {
                            reason
                        }
                    },
                )
            }
        }
    }

    fun open(uri: Uri) {
        busy = true
        val name = displayName(ctx, uri) ?: "file"
        status = "Reading $name."
        thread {
            val read = runCatching { readText(ctx, uri) }
            android.os.Handler(ctx.mainLooper).post {
                busy = false
                read.fold(
                    onSuccess = { body ->
                        runCatching { vm.open(body, lastModified(ctx, uri)) }.fold(
                            onSuccess = {
                                openedUri = uri
                                openedName = displayName(ctx, uri)
                                takeWritePermission(uri)
                                refresh()
                                status = if (problems.isEmpty()) "Opened $name." else "Opened $name, with problems."
                            },
                            onFailure = {
                                // A file that cannot be read leaves the previous one on the screen.
                                status = it.message ?: "That file is not a channel file."
                            },
                        )
                    },
                    onFailure = { status = it.message ?: "Could not read the file." },
                )
            }
        }
    }

    val openFile = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri == null) return@rememberLauncherForActivityResult
        if (vm.dirty) {
            pendingOpen = uri
            confirmOpen = true
        } else {
            open(uri)
        }
    }
    val saveJson = rememberLauncherForActivityResult(
        ActivityResultContracts.CreateDocument(mimeFor(FileFormat.CHANNELS)),
    ) { uri ->
        if (uri != null) runSave(uri, saveAs = true)
    }
    val saveCsv = rememberLauncherForActivityResult(
        ActivityResultContracts.CreateDocument(mimeFor(FileFormat.CHIRP)),
    ) { uri ->
        if (uri != null) runSave(uri, saveAs = true)
    }

    fun launchSaveAs() {
        val name = suggestedName(openedName, vm.format)
        if (vm.format == FileFormat.CHIRP) saveCsv.launch(name) else saveJson.launch(name)
    }

    /** Saves in place, or as a new file. Problems and CHIRP losses are settled before any picker opens. */
    fun saveToFile(saveAs: Boolean) {
        if (vm.problems.isNotEmpty()) {
            status = "Fix the problems before saving."
            return
        }
        if (vm.format == FileFormat.CHIRP) {
            val losses = vm.chirpLosses()
            if (losses.isNotEmpty()) {
                chirpLosses = losses
                return
            }
        }
        if (saveAs) {
            launchSaveAs()
            return
        }
        val uri = openedUri
        if (uri == null) {
            status = "Open a file first."
            return
        }
        runSave(uri, saveAs = false)
    }

    BackHandler(enabled = dirty) { confirmLeave = true }

    Text("Codeplug editor (files only)", style = MaterialTheme.typography.titleMedium)
    Text(status)
    OutlinedButton(
        onClick = { openFile.launch(arrayOf("*/*")) },
        enabled = !busy,
        modifier = Modifier.fillMaxWidth(),
    ) { Text("Open channel file") }

    if (problems.isNotEmpty()) {
        Text("Problems", style = MaterialTheme.typography.titleSmall, color = MaterialTheme.colorScheme.error)
        problems.take(20).forEach { Text("${it.channel}.${it.field}: ${it.message}", style = MaterialTheme.typography.bodySmall) }
        if (problems.size > 20) Text("and ${problems.size - 20} more", style = MaterialTheme.typography.bodySmall)
    }

    if (channels.isNotEmpty()) {
        LazyColumn(modifier = Modifier.heightIn(max = 260.dp)) {
            itemsIndexed(channels, key = { i, c -> "$i:${c.optString("id")}" }) { _, c ->
                val id = c.optString("id")
                Column {
                    Text(
                        "$id ${c.optString("name")} ${ChannelFile.mhz(c.optLong("rxHz"))} MHz ${c.optString("mode")}",
                        style = MaterialTheme.typography.bodySmall,
                    )
                    notices.firstOrNull { it.first == id }?.let {
                        Text(it.second, style = MaterialTheme.typography.bodySmall, color = MaterialTheme.colorScheme.error)
                    }
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        OutlinedButton(onClick = { editId = id }) { Text("Edit $id") }
                        OutlinedButton(onClick = { confirmRemove = id }) { Text("Remove $id") }
                    }
                }
            }
        }
    }

    OutlinedButton(
        onClick = { addOpen = true },
        enabled = openedName != null && !busy,
        modifier = Modifier.fillMaxWidth(),
    ) { Text("Add channel") }
    OutlinedButton(
        onClick = { saveToFile(saveAs = false) },
        enabled = openedName != null && !busy,
        modifier = Modifier.fillMaxWidth(),
    ) { Text("Save") }
    OutlinedButton(
        onClick = { saveToFile(saveAs = true) },
        enabled = openedName != null && !busy,
        modifier = Modifier.fillMaxWidth(),
    ) { Text("Save as") }

    editId?.let { id ->
        channels.firstOrNull { it.optString("id") == id }?.let { c ->
            EditChannelDialog(
                channel = c,
                onDismiss = { editId = null },
                onApply = { name, rx, tx, mode, power, scan, group ->
                    val message = runCatching {
                        vm.edit(id) { ch ->
                            ch.put("name", name)
                            ch.put("rxHz", hertz(rx) ?: throw IllegalArgumentException(vm.receiveMessage(rx)))
                            if (tx.isBlank()) ch.put("txHz", JSONObject.NULL)
                            else ch.put("txHz", hertz(tx) ?: throw IllegalArgumentException(vm.transmitMessage(tx)))
                            ch.put("mode", mode)
                            ch.put("power", power)
                            ch.put("scan", scan)
                        }
                        if (mode == "DMR") vm.setDigitalGroup(id, group)
                    }.exceptionOrNull()?.message
                    if (message == null) refresh()
                    message
                },
            )
        }
    }

    if (addOpen) {
        AddChannelDialog(
            onDismiss = { addOpen = false },
            onApply = { name, rx, mode ->
                val message = runCatching { vm.addChannel(name, rx, mode) }.exceptionOrNull()?.message
                if (message == null) {
                    refresh()
                    addOpen = false
                }
                message
            },
        )
    }

    confirmRemove?.let { id ->
        AlertDialog(
            onDismissRequest = { confirmRemove = null },
            title = { Text("Remove $id?") },
            text = { Text("The channel leaves the file in the editor. Save to keep the change.") },
            confirmButton = {
                TextButton(onClick = { vm.removeChannel(id); refresh(); confirmRemove = null }) { Text("Remove") }
            },
            dismissButton = { TextButton(onClick = { confirmRemove = null }) { Text("Cancel") } },
        )
    }

    if (confirmOpen) {
        AlertDialog(
            onDismissRequest = { confirmOpen = false },
            title = { Text("Discard unsaved edits?") },
            text = { Text("The editor has changes that are not saved. Opening another file loses them.") },
            confirmButton = {
                TextButton(onClick = {
                    confirmOpen = false
                    val uri = pendingOpen
                    pendingOpen = null
                    if (uri != null) open(uri)
                }) { Text("Discard and open") }
            },
            dismissButton = {
                TextButton(onClick = { confirmOpen = false; pendingOpen = null }) { Text("Cancel") }
            },
        )
    }

    if (confirmLeave) {
        AlertDialog(
            onDismissRequest = { confirmLeave = false },
            title = { Text("Leave without saving?") },
            text = { Text("The editor has changes that are not saved.") },
            confirmButton = {
                TextButton(onClick = { confirmLeave = false; (ctx as? android.app.Activity)?.finish() }) { Text("Leave") }
            },
            dismissButton = { TextButton(onClick = { confirmLeave = false }) { Text("Stay") } },
        )
    }

    if (chirpLosses.isNotEmpty()) {
        AlertDialog(
            onDismissRequest = { chirpLosses = emptyList() },
            title = { Text("CHIRP cannot hold everything") },
            text = { Text("Saving as CHIRP drops: ${chirpLosses.joinToString(", ")}. Save anyway?") },
            confirmButton = {
                TextButton(onClick = { chirpLosses = emptyList(); launchSaveAs() }) { Text("Save anyway") }
            },
            dismissButton = { TextButton(onClick = { chirpLosses = emptyList() }) { Text("Cancel") } },
        )
    }
}

@Composable
internal fun EditChannelDialog(
    channel: JSONObject,
    onDismiss: () -> Unit,
    onApply: (name: String, rx: String, tx: String, mode: String, power: String, scan: Boolean, group: Boolean) -> String?,
) {
    var name by remember { mutableStateOf(channel.optString("name")) }
    var rx by remember { mutableStateOf(ChannelFile.mhz(channel.optLong("rxHz"))) }
    var tx by remember {
        mutableStateOf(if (channel.isNull("txHz")) "" else ChannelFile.mhz((channel.get("txHz") as Number).toLong()))
    }
    var mode by remember { mutableStateOf(channel.optString("mode")) }
    var power by remember { mutableStateOf(channel.optString("power")) }
    var scan by remember { mutableStateOf(channel.optBoolean("scan")) }
    var group by remember { mutableStateOf(digitalGroupOf(channel)) }
    var error by remember { mutableStateOf<String?>(null) }

    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("Edit ${channel.optString("id")}") },
        text = {
            Column(modifier = Modifier.verticalScroll(rememberScrollState()), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Field(name, { name = it }, "Name")
                Field(rx, { rx = it }, "Receive MHz")
                Field(tx, { tx = it }, "Transmit MHz (blank for none)")
                ChoiceField("Mode", MODES, mode) { mode = it }
                ChoiceField("Power", POWER, power) { power = it }
                OutlinedButton(onClick = { scan = !scan }, modifier = Modifier.fillMaxWidth()) { Text("Scan: $scan") }
                if (mode == "DMR") {
                    OutlinedButton(onClick = { group = !group }, modifier = Modifier.fillMaxWidth()) { Text("Group call: $group") }
                }
                error?.let { Text(it, color = MaterialTheme.colorScheme.error) }
            }
        },
        confirmButton = {
            TextButton(onClick = {
                val message = onApply(name, rx, tx, mode, power, scan, group)
                if (message == null) onDismiss() else error = message
            }) { Text("Apply") }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Cancel") } },
    )
}

@Composable
private fun AddChannelDialog(
    onDismiss: () -> Unit,
    onApply: (name: String, rx: String, mode: String) -> String?,
) {
    var name by remember { mutableStateOf("") }
    var rx by remember { mutableStateOf("") }
    var mode by remember { mutableStateOf("FM") }
    var error by remember { mutableStateOf<String?>(null) }

    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("Add channel") },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Field(name, { name = it }, "Name")
                Field(rx, { rx = it }, "Receive MHz")
                ChoiceField("Mode", MODES, mode) { mode = it }
                error?.let { Text(it, color = MaterialTheme.colorScheme.error) }
            }
        },
        confirmButton = {
            TextButton(onClick = {
                val message = onApply(name, rx, mode)
                if (message == null) onDismiss() else error = message
            }) { Text("Add") }
        },
        dismissButton = { TextButton(onClick = onDismiss) { Text("Cancel") } },
    )
}

@Composable
private fun Field(value: String, onChange: (String) -> Unit, label: String) {
    OutlinedTextField(value = value, onValueChange = onChange, label = { Text(label) }, singleLine = true)
}

/** A choice shown as the current value; tapping it lists every option, so a mode or power cannot be mistyped. */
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

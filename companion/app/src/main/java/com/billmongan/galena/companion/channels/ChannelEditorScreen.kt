package com.billmongan.galena.companion.channels

import android.net.Uri
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import org.json.JSONObject
import kotlin.concurrent.thread

/** MHz with five decimals, as the channel page writes them. */
private fun mhz(hz: Long): String = String.format(java.util.Locale.US, "%.5f", hz / 1_000_000.0)

/**
 * The codeplug editor on files: open a channel file or CHIRP CSV, check it, edit the channels, and save a clean
 * file to a place the person picks. It never opens a serial port and never writes to a radio.
 */
@Composable
fun ChannelEditorSection() {
    val ctx = LocalContext.current
    val vm = remember { ChannelEditViewModel(Limits.DM32) }
    var openedName by remember { mutableStateOf<String?>(null) }
    var status by remember { mutableStateOf("Open a channel file or a CHIRP CSV to edit it.") }
    var problems by remember { mutableStateOf<List<Problem>>(emptyList()) }
    var channels by remember { mutableStateOf<List<JSONObject>>(emptyList()) }
    var editId by remember { mutableStateOf<String?>(null) }
    var addOpen by remember { mutableStateOf(false) }
    var busy by remember { mutableStateOf(false) }

    fun refresh() {
        problems = vm.problems
        channels = vm.channels()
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
                                openedName = displayName(ctx, uri)
                                refresh()
                                status = if (problems.isEmpty()) "Opened $name." else "Opened $name, with problems."
                            },
                            onFailure = {
                                openedName = null
                                channels = emptyList()
                                problems = emptyList()
                                status = it.message ?: "That file is not a channel file."
                            },
                        )
                    },
                    onFailure = {
                        openedName = null
                        status = it.message ?: "Could not read the file."
                    },
                )
            }
        }
    }

    val openFile = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) open(uri)
    }
    val saveFile = rememberLauncherForActivityResult(ActivityResultContracts.CreateDocument("text/plain")) { uri ->
        if (uri == null) return@rememberLauncherForActivityResult
        val target = SafTarget(ctx, uri)
        when (val r = vm.save(target)) {
            is SaveResult.Saved -> status = "Saved ${displayName(ctx, uri) ?: "the file"}."
            is SaveResult.Refused -> status = r.reason
        }
    }

    Text("Codeplug editor (files only)", style = MaterialTheme.typography.titleMedium)
    Text(status)
    OutlinedButton(
        onClick = { openFile.launch(arrayOf("*/*")) },
        enabled = !busy,
        modifier = Modifier.fillMaxWidth(),
    ) { Text("Open channel file") }

    if (problems.isNotEmpty()) {
        Text("Problems", style = MaterialTheme.typography.titleSmall, color = MaterialTheme.colorScheme.error)
        problems.forEach { Text("${it.channel}.${it.field}: ${it.message}", style = MaterialTheme.typography.bodySmall) }
    }

    channels.forEach { c ->
        val id = c.optString("id")
        Text(
            "$id ${c.optString("name")} ${mhz(c.optLong("rxHz"))} MHz ${c.optString("mode")}",
            style = MaterialTheme.typography.bodySmall,
        )
        OutlinedButton(onClick = { editId = id }) { Text("Edit $id") }
        OutlinedButton(onClick = { vm.removeChannel(id); refresh() }) { Text("Remove $id") }
    }

    OutlinedButton(
        onClick = { addOpen = true },
        enabled = openedName != null,
        modifier = Modifier.fillMaxWidth(),
    ) { Text("Add channel") }
    Button(
        onClick = { saveFile.launch(openedName ?: "channels.json") },
        enabled = openedName != null,
        modifier = Modifier.fillMaxWidth(),
    ) { Text("Save to file") }

    editId?.let { id ->
        channels.firstOrNull { it.optString("id") == id }?.let { c ->
            EditChannelDialog(
                channel = c,
                onDismiss = { editId = null },
                onApply = { name, rx, tx, mode, power, scan ->
                    val message = runCatching {
                        vm.rename(id, name)
                        vm.setFrequency(id, rx, tx.ifBlank { null })
                        vm.setMode(id, mode)
                        vm.setPower(id, power)
                        vm.setScan(id, scan)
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
}

@Composable
private fun EditChannelDialog(
    channel: JSONObject,
    onDismiss: () -> Unit,
    onApply: (name: String, rx: String, tx: String, mode: String, power: String, scan: Boolean) -> String?,
) {
    var name by remember { mutableStateOf(channel.optString("name")) }
    var rx by remember { mutableStateOf(mhz(channel.optLong("rxHz"))) }
    var tx by remember { mutableStateOf(channel.optLong("txHz").takeIf { it > 0 }?.let { mhz(it) } ?: "") }
    var mode by remember { mutableStateOf(channel.optString("mode")) }
    var power by remember { mutableStateOf(channel.optString("power")) }
    var scan by remember { mutableStateOf(channel.optBoolean("scan")) }
    var error by remember { mutableStateOf<String?>(null) }

    AlertDialog(
        onDismissRequest = onDismiss,
        title = { Text("Edit ${channel.optString("id")}") },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Field(name, { name = it }, "Name")
                Field(rx, { rx = it }, "Receive MHz")
                Field(tx, { tx = it }, "Transmit MHz (blank for none)")
                Field(mode, { mode = it }, "Mode")
                Field(power, { power = it }, "Power")
                OutlinedButton(onClick = { scan = !scan }, modifier = Modifier.fillMaxWidth()) { Text("Scan: $scan") }
                error?.let { Text(it, color = MaterialTheme.colorScheme.error) }
            }
        },
        confirmButton = {
            Button(onClick = {
                val message = onApply(name, rx, tx, mode, power, scan)
                if (message == null) onDismiss() else error = message
            }) { Text("Apply") }
        },
        dismissButton = { OutlinedButton(onClick = onDismiss) { Text("Cancel") } },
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
                Field(mode, { mode = it }, "Mode")
                error?.let { Text(it, color = MaterialTheme.colorScheme.error) }
            }
        },
        confirmButton = {
            Button(onClick = {
                val message = onApply(name, rx, mode)
                if (message == null) onDismiss() else error = message
            }) { Text("Add") }
        },
        dismissButton = { OutlinedButton(onClick = onDismiss) { Text("Cancel") } },
    )
}

@Composable
private fun Field(value: String, onChange: (String) -> Unit, label: String) {
    OutlinedTextField(value = value, onValueChange = onChange, label = { Text(label) }, singleLine = true)
}

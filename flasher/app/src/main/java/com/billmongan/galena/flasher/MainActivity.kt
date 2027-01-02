package com.billmongan.galena.flasher

import android.app.PendingIntent
import android.content.Context
import android.content.Intent
import android.hardware.usb.UsbManager
import android.net.Uri
import android.os.Build
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.horizontalScroll
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.Checkbox
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp
import kotlin.concurrent.thread

/** The warning the README carries too; tools/ci/check_warning.py fails CI if either loses it. */
private const val UNTESTED_WARNING =
    "UNTESTED: Galena has never been tested on a real radio. Do not use it on a real radio. If you do, it is at your own risk: there is no warranty, and the author accepts no liability for damage, injury, license violations or legal trouble. Transmit only with a license for the band."

/**
 * Galena Flasher entry point: mandatory backup before firmware flash, plus restore.
 * Scope is strictly firmware flash and radio backup/restore; no RF or TX settings.
 */
class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContent { MaterialTheme { FlasherScreen() } }
    }
}

private const val USB_PERMISSION = "com.billmongan.galena.flasher.USB_PERMISSION"

@Composable
fun FlasherScreen() {
    val ctx = LocalContext.current
    val usb = remember { ctx.getSystemService(Context.USB_SERVICE) as UsbManager }
    val restoreConsent = remember { mutableStateOf(false) }
    var port by remember { mutableStateOf<SerialPort?>(null) }
    // The open port and the generation that decides whether a late open still belongs to this
    // composition. PortConnector owns both; the state above only mirrors it for the buttons.
    val connector = remember {
        PortConnector().also { it.listener = { p -> port = p } }
    }
    DisposableEffect(Unit) { onDispose { connector.cancel() } }
    val controller = remember {
        val wf = FlashWorkflowState()
        FlasherController(
            wf,
            { Dm32Session(port ?: error("Connect the radio first"), wf) },
            { bytes -> persistBackup(ctx.filesDir, bytes) },
            { BootRomStub(port ?: error("Connect the radio first")) },
        )
    }
    var status by remember { mutableStateOf(controller.status) }
    var digest by remember { mutableStateOf("") }
    var imageName by remember { mutableStateOf("galena-dm32.bin") }
    var busy by remember { mutableStateOf(false) }
    var flashable by remember { mutableStateOf(controller.canFlash) }
    var benchLines by remember { mutableStateOf(emptyList<String>()) }
    var benchMarks by remember { mutableStateOf(mapOf<String, ManualMark>()) }
    val simulatedInput = remember { mutableStateOf("") }
    var codecStatus by remember { mutableStateOf("") }
    var codecCanWrite by remember { mutableStateOf(false) }
    var codecCanRemove by remember { mutableStateOf(false) }
    var codecBusy by remember { mutableStateOf(false) }
    val codecPicker = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri: Uri? ->
        if (uri == null) return@rememberLauncherForActivityResult
        val bytes = ctx.contentResolver.openInputStream(uri)?.use { it.readBytes() } ?: return@rememberLauncherForActivityResult
        codecStatus = controller.loadCodecModule(bytes)
        codecCanWrite = controller.canWriteCodec
        codecCanRemove = controller.canRemoveCodec
    }
    var voiceStatus by remember { mutableStateOf("") }
    var voiceCanWrite by remember { mutableStateOf(false) }
    var voiceCanRemove by remember { mutableStateOf(false) }
    var voiceBusy by remember { mutableStateOf(false) }
    val voicePicker = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri: Uri? ->
        if (uri == null) return@rememberLauncherForActivityResult
        val bytes = readAtMost(ctx, uri, Gtv1.SIZE + 1)
        if (bytes.size > Gtv1.SIZE) {
            voiceStatus = "That file is not a voice container this radio accepts (size)."
            voiceCanWrite = false
            return@rememberLauncherForActivityResult
        }
        voiceStatus = controller.loadVoiceContainer(bytes)
        voiceCanWrite = controller.canWriteVoice
        voiceCanRemove = controller.canRemoveVoice
    }

    fun work(action: () -> String) {
        if (busy) return
        busy = true; connector.begin(); status = "Working. Do not unplug the cable."
        thread {
            val r = try { action() } catch (_: Exception) { "Operation failed. Check the cable and saved backup." }
            android.os.Handler(ctx.mainLooper).post { status = r; flashable = controller.canFlash; busy = false; connector.end() }
        }
    }

    fun codecWork(action: () -> String) {
        if (codecBusy) return
        codecBusy = true; connector.begin(); codecStatus = "Working. Do not unplug the cable."
        thread {
            val r = try { action() } catch (_: Exception) { "Operation failed. Check the cable." }
            android.os.Handler(ctx.mainLooper).post {
                codecStatus = r; codecCanWrite = controller.canWriteCodec; codecCanRemove = controller.canRemoveCodec
                codecBusy = false; connector.end()
            }
        }
    }

    fun voiceWork(action: () -> String) {
        if (voiceBusy) return
        voiceBusy = true; connector.begin(); voiceStatus = "Working. Do not unplug the cable."
        thread {
            val r = try { action() } catch (_: Exception) { "Operation failed. Check the cable." }
            android.os.Handler(ctx.mainLooper).post {
                voiceStatus = r; voiceCanWrite = controller.canWriteVoice; voiceCanRemove = controller.canRemoveVoice
                voiceBusy = false; connector.end()
            }
        }
    }

    fun connect(updateMode: Boolean = false) {
        restoreConsent.value = false
        val dev = usb.deviceList.values.firstOrNull() ?: run { status = "No USB device found."; return }
        if (!usb.hasPermission(dev)) {
            val flags = if (Build.VERSION.SDK_INT >= 31) PendingIntent.FLAG_MUTABLE else 0
            usb.requestPermission(dev, PendingIntent.getBroadcast(ctx, 0, Intent(USB_PERMISSION).setPackage(ctx.packageName), flags))
            status = "Allow USB access, then tap Connect again."
            return
        }
        // Opening the USB device enumerates interfaces and endpoints; keep it off the UI thread.
        val gen = connector.generation
        work {
            var reason = "open failed"
            val p = try { connector.open { AndroidUsb.open(usb, dev) } } catch (e: Exception) { reason = e.message ?: "open failed"; null }
            when {
                p != null -> { controller.noteConnected(updateMode); if (updateMode) "Connected in update mode." else "Connected." }
                connector.generation != gen -> "Connection cancelled."
                else -> reason
            }
        }
    }

    val picker = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri: Uri? ->
        if (uri == null) return@rememberLauncherForActivityResult
        val bytes = ctx.contentResolver.openInputStream(uri)?.use { it.readBytes() } ?: return@rememberLauncherForActivityResult
        imageName = uri.lastPathSegment?.substringAfterLast('/') ?: imageName
        work { controller.loadImage(bytes, digest) }
    }

    Scaffold { pad ->
        Column(
            Modifier.fillMaxSize().padding(pad).padding(20.dp).verticalScroll(rememberScrollState()),
            verticalArrangement = Arrangement.spacedBy(16.dp),
        ) {
            Text("Galena Flasher", style = MaterialTheme.typography.headlineMedium)
            Text(UNTESTED_WARNING, color = MaterialTheme.colorScheme.error)
            Text(status)
            OutlinedButton(onClick = { connect() }, Modifier.fillMaxWidth()) { Text("Connect radio (USB)") }
            OutlinedButton(
                onClick = { connect(updateMode = true) },
                Modifier.fillMaxWidth(),
            ) { Text("Reconnect in update mode (power on with PTT + SK1)") }

            Text("Step 1: Back up radio data over USB before flashing", style = MaterialTheme.typography.titleMedium)
            Button(
                onClick = {
                    restoreConsent.value = false
                    work {
                        controller.backUp(
                            storageCheck(freeBytesOf(ctx.filesDir), defaultSpaceBudget()),
                        )
                    }
                },
                enabled = !busy && port != null,
                modifier = Modifier.fillMaxWidth(),
            ) {
                Text("Back up DM-32 flash")
            }

            Text("Step 2: Verify firmware image (BFUV32-V2 header and SHA-256)", style = MaterialTheme.typography.titleMedium)
            OutlinedTextField(digest, { digest = it }, Modifier.fillMaxWidth(), label = { Text("Expected SHA-256") }, singleLine = true)
            OutlinedButton(onClick = { picker.launch(arrayOf("*/*")) }, enabled = !busy, modifier = Modifier.fillMaxWidth()) {
                Text("Select and verify firmware image")
            }

            Text("Step 3: Power the radio into update mode (hold PTT + SK1 while turning on), tap Connect, then flash", style = MaterialTheme.typography.titleMedium)
            Button(onClick = { work { controller.flash(imageName) } }, enabled = !busy && flashable && port != null, modifier = Modifier.fillMaxWidth()) {
                Text("Flash firmware (requires backup)")
            }

            Row(verticalAlignment = Alignment.CenterVertically) {
                Checkbox(restoreConsent.value, { restoreConsent.value = it })
                Text("I consent to restoring this backup to the connected radio")
            }
            OutlinedButton(
                onClick = {
                    val consent = restoreConsent.value
                    restoreConsent.value = false
                    work {
                        // One load: these same bytes are verified and then restored, never re-read.
                        val saved = loadBackup(ctx.filesDir)
                        if (saved == null) {
                            "No saved backup to restore."
                        } else {
                            controller.restore(saved.bytes, checkRestore(saved.record, saved.bytes, consent))
                        }
                    }
                },
                enabled = !busy && port != null,
                modifier = Modifier.fillMaxWidth(),
            ) {
                Text("Restore saved radio data")
            }

            Text("Side load a voice codec", style = MaterialTheme.typography.titleMedium)
            Text(
                "Load a codec module you already have into the radio's codec slot. Use this to side load a legally obtained or licensed codec.",
                style = MaterialTheme.typography.bodySmall,
            )
            OutlinedButton(
                onClick = { codecPicker.launch(arrayOf("*/*")) },
                enabled = !busy,
                modifier = Modifier.fillMaxWidth(),
            ) { Text("Pick a codec module file") }
            Text(codecStatus)
            OutlinedButton(
                onClick = { codecWork { controller.readCodecSlot() } },
                enabled = !busy && !codecBusy && port != null,
                modifier = Modifier.fillMaxWidth(),
            ) { Text("Read the slot and back it up") }
            Button(
                onClick = { codecWork { controller.writeCodecModule() } },
                enabled = !busy && !codecBusy && codecCanWrite && port != null,
                modifier = Modifier.fillMaxWidth(),
            ) { Text("Write the module") }
            OutlinedButton(
                onClick = { codecWork { controller.removeCodec() } },
                enabled = !busy && !codecBusy && codecCanRemove && port != null,
                modifier = Modifier.fillMaxWidth(),
            ) { Text("Remove (restore the backup)") }

            Text("Side-load voice tables (optional)", style = MaterialTheme.typography.titleMedium)
            Text(
                "You can use this to side-load voice tables you obtained legally. Galena does not include them or say where to get them.",
                style = MaterialTheme.typography.bodySmall,
            )
            OutlinedButton(
                onClick = { voicePicker.launch(arrayOf("*/*")) },
                enabled = !busy,
                modifier = Modifier.fillMaxWidth(),
            ) { Text("Pick a voice container file") }
            Text(voiceStatus)
            OutlinedButton(
                onClick = { voiceWork { controller.readVoiceSlot() } },
                enabled = !busy && !voiceBusy && port != null,
                modifier = Modifier.fillMaxWidth(),
            ) { Text("Read the container and back it up") }
            Button(
                onClick = { voiceWork { controller.writeVoiceContainer() } },
                enabled = !busy && !voiceBusy && voiceCanWrite && port != null,
                modifier = Modifier.fillMaxWidth(),
            ) { Text("Write the container") }
            OutlinedButton(
                onClick = { voiceWork { controller.removeVoiceContainer() } },
                enabled = !busy && !voiceBusy && voiceCanRemove && port != null,
                modifier = Modifier.fillMaxWidth(),
            ) { Text("Remove") }

            Text("Step 4: Bench checks (safe: no radio commands)", style = MaterialTheme.typography.titleMedium)
            OutlinedTextField(
                simulatedInput.value,
                { simulatedInput.value = it.filter { c -> c.isDigit() }.take(19) },
                Modifier.fillMaxWidth(),
                label = { Text("Simulated free bytes (optional, digits only)") },
                singleLine = true,
            )
            OutlinedButton(
                onClick = {
                    val saved = try { loadBackup(ctx.filesDir) } catch (_: Exception) {
                        benchLines = listOf("Backup unreadable or damaged. Restore unavailable.")
                        return@OutlinedButton
                    }
                    benchLines = runSafeDiagnostics(
                        BenchEnv(
                            freeBytesOf(ctx.filesDir),
                            saved?.bytes,
                            saved?.record,
                            restoreConsent.value,
                            simulatedInput.value.toLongOrNull(),
                        ),
                    ).lines
                },
                enabled = !busy,
                modifier = Modifier.fillMaxWidth(),
            ) {
                Text("Run safe bench diagnostics")
            }
            Column(Modifier.semantics { contentDescription = "Bench diagnostics result" }) {
                benchLines.forEach { Text(it) }
            }
            Text("Physical checks (by hand on a spare radio, never by the app)", style = MaterialTheme.typography.titleMedium)
            physicalChecks.forEach { check ->
                Text("${check.id}: ${check.title}")
                Text(check.detail)
                Text(check.pass)
                Row(Modifier.horizontalScroll(rememberScrollState()), verticalAlignment = Alignment.CenterVertically) {
                    ManualMark.entries.forEach { mark ->
                        val selectedMark = benchMarks[check.id] ?: ManualMark.UNRUN
                        OutlinedButton(
                            onClick = { benchMarks = benchMarks + (check.id to mark) },
                            enabled = !busy,
                        ) {
                            Text((if (selectedMark == mark) "[x] " else "[ ] ") + mark.name)
                        }
                    }
                }
            }
            OutlinedButton(
                onClick = {
                    val shared = redactBenchShare(
                        benchLines.joinToString("\n") + "\n" + physicalShare(physicalChecks, benchMarks),
                    )
                    val send = Intent(Intent.ACTION_SEND).setType("text/plain")
                        .putExtra(Intent.EXTRA_TEXT, shared.ifBlank { "Galena bench: no diagnostics run yet." })
                    ctx.startActivity(Intent.createChooser(send, "Share redacted bench report"))
                },
                enabled = !busy,
                modifier = Modifier.fillMaxWidth(),
            ) {
                Text("Share redacted bench report")
            }
        }
    }
}

/** Read at most [limit] bytes: the voice picker refuses an oversized container before reading it all. */
private fun readAtMost(ctx: android.content.Context, uri: Uri, limit: Int): ByteArray {
    val out = java.io.ByteArrayOutputStream()
    val buf = ByteArray(4096)
    val input = ctx.contentResolver.openInputStream(uri) ?: return out.toByteArray()
    input.use {
        var n = 0
        while (n < limit) {
            val r = it.read(buf, 0, minOf(buf.size, limit - n))
            if (r < 0) break
            out.write(buf, 0, r)
            n += r
        }
    }
    return out.toByteArray()
}

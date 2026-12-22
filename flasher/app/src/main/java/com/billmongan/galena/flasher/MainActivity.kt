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
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import java.io.File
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
    val backupFile = remember { File(ctx.filesDir, "dm32-backup.bin") }
    var port by remember { mutableStateOf<SerialPort?>(null) }
    val controller = remember {
        val wf = FlashWorkflowState()
        FlasherController(
            wf,
            { Dm32Session(port ?: error("Connect the radio first"), wf) },
            { backupFile.writeBytes(it) },
            { if (backupFile.exists()) backupFile.readBytes() else null },
        )
    }
    var status by remember { mutableStateOf(controller.status) }
    var digest by remember { mutableStateOf("") }
    var imageName by remember { mutableStateOf("galena-dm32.bin") }
    var busy by remember { mutableStateOf(false) }
    var flashable by remember { mutableStateOf(controller.canFlash) }

    fun work(action: () -> String) {
        if (busy) return
        busy = true; status = "Working. Do not unplug the cable."
        thread {
            val r = action()
            android.os.Handler(ctx.mainLooper).post { status = r; flashable = controller.canFlash; busy = false }
        }
    }

    fun connect() {
        val dev = usb.deviceList.values.firstOrNull() ?: run { status = "No USB device found."; return }
        if (usb.hasPermission(dev)) {
            port = runCatching { AndroidUsb.open(usb, dev) }.onFailure { status = it.message ?: "open failed" }.getOrNull()
            if (port != null) {
                controller.noteReconnectedInUpdateMode()
                status = "Connected."
            }
        } else {
            val flags = if (Build.VERSION.SDK_INT >= 31) PendingIntent.FLAG_MUTABLE else 0
            usb.requestPermission(dev, PendingIntent.getBroadcast(ctx, 0, Intent(USB_PERMISSION).setPackage(ctx.packageName), flags))
            status = "Allow USB access, then tap Connect again."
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
                onClick = { connect(); if (port != null) { controller.noteReconnectedInUpdateMode(); status = "Connected in update mode." } },
                Modifier.fillMaxWidth(),
            ) { Text("Reconnect in update mode (power on with PTT + SK1)") }

            Text("Step 1: Back up radio flash (mandatory before flashing)", style = MaterialTheme.typography.titleMedium)
            Button(onClick = { work { controller.backUp() } }, enabled = !busy && port != null, modifier = Modifier.fillMaxWidth()) {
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

            OutlinedButton(onClick = { work { controller.restore() } }, enabled = !busy && port != null, modifier = Modifier.fillMaxWidth()) {
                Text("Restore saved backup to radio")
            }
        }
    }
}

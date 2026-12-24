package com.billmongan.galena.companion

import android.app.PendingIntent
import android.content.Context
import android.content.Intent
import android.hardware.usb.UsbManager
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
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.material3.AlertDialog
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import kotlin.concurrent.thread

/** The warning the flasher README carries too; this app is just as untested. */
private const val UNTESTED_WARNING =
    "UNTESTED: Galena has never been tested on a real radio. Do not use it on a real radio. If you do, it is at your own risk: there is no warranty, and the author accepts no liability for damage, injury, license violations or legal trouble. Transmit only with a license for the band."

/**
 * Galena Companion entry point: read-only USB backup of a DM-32 radio.
 * Scope is strictly reading the flash; there is no restore, flash or RF setting here.
 */
class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        setContent { MaterialTheme { CompanionScreen() } }
    }
}

private const val USB_PERMISSION = "com.billmongan.galena.companion.USB_PERMISSION"

@Composable
fun CompanionScreen() {
    val ctx = LocalContext.current
    val usb = remember { ctx.getSystemService(Context.USB_SERVICE) as UsbManager }
    var port by remember { mutableStateOf<SerialPort?>(null) }
    val connector = remember {
        PortConnector().also { it.listener = { p -> port = p } }
    }
    DisposableEffect(Unit) { onDispose { connector.cancel() } }
    val controller = remember {
        BackupController(
            { Dm32Session(port ?: error("Connect the radio first")) },
            { bytes -> persistBackup(ctx.filesDir, bytes) },
        )
    }
    var status by remember { mutableStateOf(controller.status) }
    var record by remember { mutableStateOf(controller.lastRecord) }
    var busy by remember { mutableStateOf(false) }
    var view by remember { mutableStateOf<BackupImage?>(null) }
    var openedName by remember { mutableStateOf<String?>(null) }
    var shareUri by remember { mutableStateOf<android.net.Uri?>(null) }
    var confirmShare by remember { mutableStateOf(false) }

    fun work(action: () -> String) {
        if (busy) return
        busy = true; connector.begin(); status = "Working. Do not unplug the cable."
        thread {
            val r = try { action() } catch (_: Exception) { "Operation failed. Check the cable and saved backup." }
            android.os.Handler(ctx.mainLooper).post {
                status = r; record = controller.lastRecord; busy = false; connector.end()
                if (r == BackupController.CABLE_UNPLUGGED) connector.closePort()
            }
        }
    }

    val openBackup = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri == null) return@rememberLauncherForActivityResult
        status = "Reading backup."
        thread {
            val parsed = try {
                val bytes = ctx.contentResolver.openInputStream(uri)?.use { it.readBytes() }
                    ?: error("Could not read the file.")
                openedName = uri.lastPathSegment
                shareUri = uri
                Result.success(BackupImage.parse(bytes))
            } catch (e: Exception) {
                openedName = null
                Result.failure<BackupImage>(e)
            }
            android.os.Handler(ctx.mainLooper).post {
                val img = parsed.getOrNull()
                if (img != null) {
                    view = img
                    status = "Opened ${openedName ?: "backup"}."
                } else {
                    status = parsed.exceptionOrNull()?.message ?: "Could not read the backup."
                }
            }
        }
    }

    fun connect() {
        val dev = usb.deviceList.values.firstOrNull() ?: run { status = "No USB device found."; return }
        if (!usb.hasPermission(dev)) {
            val flags = if (Build.VERSION.SDK_INT >= 31) PendingIntent.FLAG_MUTABLE else 0
            usb.requestPermission(dev, PendingIntent.getBroadcast(ctx, 0, Intent(USB_PERMISSION).setPackage(ctx.packageName), flags))
            status = "Allow USB access, then tap Connect again."
            return
        }
        val gen = connector.generation
        work {
            var reason = "open failed"
            val p = try { connector.open { AndroidUsb.open(usb, dev) } } catch (e: Exception) { reason = e.message ?: "open failed"; null }
            when {
                p != null -> "Connected."
                connector.generation != gen -> "Connection cancelled."
                !usb.hasPermission(dev) -> "USB permission refused. Allow access, then tap Connect again."
                else -> reason
            }
        }
    }

    Scaffold { pad ->
        Column(
            Modifier.fillMaxSize().padding(pad).padding(20.dp).verticalScroll(rememberScrollState()),
            verticalArrangement = Arrangement.spacedBy(16.dp),
        ) {
            Text("Galena Companion", style = MaterialTheme.typography.headlineMedium)
            Text(UNTESTED_WARNING, color = MaterialTheme.colorScheme.error)
            Text(status)
            OutlinedButton(onClick = { connect() }, Modifier.fillMaxWidth()) { Text("Connect radio (USB)") }

            Text("Read-only backup", style = MaterialTheme.typography.titleMedium)
            Button(
                onClick = { work { controller.backUp(storageCheck(freeBytesOf(ctx.filesDir), defaultSpaceBudget())) } },
                enabled = !busy && port != null,
                modifier = Modifier.fillMaxWidth(),
            ) {
                Text("Back up DM-32 flash")
            }

            record?.let {
                Text("Saved backup", style = MaterialTheme.typography.titleMedium)
                Text("SHA-256: ${it.sha256}")
                Text("Bytes: ${it.sizeBytes}")
                Text("Saved: ${it.savedAtMs}")
            }

            Text("Open a saved backup", style = MaterialTheme.typography.titleMedium)
            OutlinedButton(
                onClick = { openBackup.launch(arrayOf("*/*")) },
                modifier = Modifier.fillMaxWidth(),
            ) { Text("Open backup file") }

            view?.let { img ->
                Text(openedName ?: "Opened backup", style = MaterialTheme.typography.titleSmall)
                if (!img.hasChannels) {
                    Text("Channels and zones: unknown (this file has no Galena channel area).")
                } else img.zones.forEach { zone ->
                    Text(zone.name, style = MaterialTheme.typography.titleSmall)
                    zone.channels.forEachIndexed { i, ch ->
                        val hz = ch.rxHz?.let { mhz(it) } ?: "unknown"
                        val tone = listOfNotNull(ch.rxTone, ch.txTone).joinToString("/")
                        Text("%d. %s %s MHz %s %s".format(i + 1, ch.name.ifEmpty { "(no name)" }, hz, ch.mode, tone))
                    }
                }
                if (!img.hasContacts) {
                    Text("Contacts: unknown (this file has no DMR ID database).")
                } else {
                    Text("Contacts (${img.contacts.size})", style = MaterialTheme.typography.titleSmall)
                    img.contacts.forEach { Text("${it.id} ${it.call} ${it.name}") }
                }
                Button(
                    onClick = { confirmShare = true },
                    enabled = shareUri != null,
                    modifier = Modifier.fillMaxWidth(),
                ) { Text("Share backup") }
            }
        }
    }

    if (confirmShare) {
        AlertDialog(
            onDismissRequest = { confirmShare = false },
            title = { Text("Share backup") },
            text = { Text("This file holds your radio ID and contacts.") },
            confirmButton = {
                Button(onClick = {
                    shareUri?.let { shareFile(ctx, it) }
                    confirmShare = false
                }) { Text("Share") }
            },
            dismissButton = {
                OutlinedButton(onClick = { confirmShare = false }) { Text("Cancel") }
            },
        )
    }
}

/** MHz with five decimals, as the channel page writes them. */
private fun mhz(hz: Long): String = java.lang.String.format(java.util.Locale.US, "%.5f", hz / 1_000_000.0)

private fun shareFile(ctx: Context, uri: android.net.Uri) {
    val send = Intent(Intent.ACTION_SEND).apply {
        type = ctx.contentResolver.getType(uri) ?: "application/octet-stream"
        putExtra(Intent.EXTRA_STREAM, uri)
        clipData = android.content.ClipData.newRawUri("backup", uri)
        addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
    }
    ctx.startActivity(Intent.createChooser(send, "Share backup"))
}

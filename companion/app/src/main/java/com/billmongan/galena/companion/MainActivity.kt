package com.billmongan.galena.companion

import android.app.PendingIntent
import android.content.Context
import android.content.Intent
import android.hardware.usb.UsbManager
import android.net.Uri
import android.os.Build
import android.os.Bundle
import android.provider.OpenableColumns
import androidx.activity.ComponentActivity
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.compose.setContent
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Scaffold
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import androidx.core.content.FileProvider
import com.billmongan.galena.companion.bench.BenchSection
import com.billmongan.galena.companion.channels.ChannelEditorSection
import com.billmongan.galena.companion.log.ContactLogSection
import com.billmongan.galena.companion.log.ContactStore
import com.billmongan.galena.companion.log.contactLogFile
import com.billmongan.galena.companion.repeaters.RepeaterSection
import com.billmongan.galena.companion.repeaters.RepeaterStore
import com.billmongan.galena.companion.repeaters.repeaterLogFile
import com.billmongan.galena.companion.net.NetSection
import com.billmongan.galena.companion.net.MessageSection
import com.billmongan.galena.companion.update.UpdateSection
import java.io.File
import kotlin.concurrent.thread

/** The warning the flasher README carries too; this app is just as untested. */
internal const val UNTESTED_WARNING =
    "UNTESTED: Galena has never been tested on a real radio. Do not use it on a real radio. If you do, it is at your own risk: there is no warranty, and the author accepts no liability for damage, injury, license violations or legal trouble. Transmit only with a license for the band."

/** The largest raw backup the web page writes (a whole chip) plus its bundle header. */
private const val MAX_RAW_BACKUP = 0x1000000L + 512L

private const val USB_PERMISSION = "com.billmongan.galena.companion.USB_PERMISSION"

/** One line of the opened backup's list: a zone header or a channel. */
internal data class BackupRow(val text: String, val header: Boolean)

/**
 * The list's lines, addressed by index so a large backup is never composed all at once. A zone's header takes one
 * slot and its channels follow it.
 */
internal class Rows(private val zones: List<BackupZone>, private val hasChannels: Boolean = true) {
    private val starts: IntArray
    val total: Int

    init {
        starts = IntArray(zones.size)
        var n = 0
        for (i in zones.indices) {
            starts[i] = n
            n += 1 + zones[i].channels.size
        }
        total = if (hasChannels) n + 1 else 1 // the contacts note, or the unknown line
    }

    fun at(i: Int): BackupRow {
        if (!hasChannels) return BackupRow("Channels and zones: unknown (this file has no Galena channel area).", false)
        if (i >= total - 1) return BackupRow("Contacts: not read from this backup (the DMR ID database is not copied).", false)
        var lo = 0
        var hi = zones.size - 1
        while (lo <= hi) {
            val m = (lo + hi) / 2
            val end = starts[m] + 1 + zones[m].channels.size
            when {
                i < starts[m] -> hi = m - 1
                i >= end -> lo = m + 1
                i == starts[m] -> return BackupRow(zones[m].name, true)
                else -> {
                    val ch = zones[m].channels[i - starts[m] - 1]
                    val hz = ch.rxHz?.let { mhz(it) } ?: "unknown"
                    val tone = listOfNotNull(ch.rxTone, ch.txTone).joinToString("/")
                    return BackupRow(
                        "%d. %s %s MHz %s %s".format(i - starts[m], ch.name.ifEmpty { "(no name)" }, hz, ch.mode, tone) +
                            (if (ch.digitalName == null) "" else " " + (if (ch.groupCall) "group call" else "private call")),
                        false,
                    )
                }
            }
        }
        return BackupRow("", false)
    }
}

/** The display name of a picked file, not its provider's path segment. */
private fun displayName(ctx: Context, uri: Uri): String? = runCatching {
    ctx.contentResolver.query(uri, null, null, null, null)?.use { c ->
        if (c.moveToFirst()) {
            val i = c.getColumnIndex(OpenableColumns.DISPLAY_NAME)
            if (i >= 0) c.getString(i) else null
        } else null
    }
}.getOrNull() ?: uri.lastPathSegment

/** MHz with five decimals, as the channel page writes them. */
private fun mhz(hz: Long): String = java.lang.String.format(java.util.Locale.US, "%.5f", hz / 1_000_000.0)

private fun shareFile(ctx: Context, uri: Uri) {
    val send = Intent(Intent.ACTION_SEND).apply {
        type = ctx.contentResolver.getType(uri) ?: "application/octet-stream"
        putExtra(Intent.EXTRA_STREAM, uri)
        clipData = android.content.ClipData.newRawUri("backup", uri)
        addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
    }
    ctx.startActivity(Intent.createChooser(send, "Share backup"))
}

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

@Composable
fun CompanionScreen() {
    val ctx = LocalContext.current
    val contactStore = remember { ContactStore(contactLogFile(ctx)) }
    var contactRevision by remember { mutableStateOf(0) }
    val repeaterStore = remember { RepeaterStore(repeaterLogFile(ctx)) }
    val usb = remember { ctx.getSystemService(Context.USB_SERVICE) as UsbManager }
    var port by remember { mutableStateOf<SerialPort?>(null) }
    val connector = remember {
        PortConnector().also { it.listener = { p -> port = p } }
    }
    DisposableEffect(Unit) { onDispose { connector.cancel() } }
    val controller = remember {
        BackupController(
            { Dm32Session(port ?: error("Connect the radio first")) },
            { bytes, channels, map -> persistBackup(ctx.filesDir, bytes, channels, map = map) },
        )
    }
    val mapController = remember {
        MapAreaController(
            { Dm32Session(port ?: error("Connect the radio first")) },
            { File(ctx.filesDir, MAP_AREA_FILE_NAME) },
        )
    }
    var status by remember { mutableStateOf(controller.status) }
    var record by remember { mutableStateOf(controller.lastRecord) }
    var busy by remember { mutableStateOf(false) }
    var rows by remember { mutableStateOf<Rows?>(null) }
    var openedName by remember { mutableStateOf<String?>(null) }
    var openedOwn by remember { mutableStateOf(false) }
    var shareUri by remember { mutableStateOf<Uri?>(null) }
    var confirmShare by remember { mutableStateOf(false) }
    var mapStatus by remember { mutableStateOf(mapController.status) }
    var hasSavedArea by remember { mutableStateOf(mapController.savedArea() != null) }
    var pendingBackupMap by remember { mutableStateOf<ByteArray?>(null) }
    var confirmSaveMap by remember { mutableStateOf(false) }
    var pendingMap by remember { mutableStateOf<ByteArray?>(null) }
    var confirmLoad by remember { mutableStateOf(false) }
    var confirmRestore by remember { mutableStateOf(false) }
    val canSaveBackupMap = pendingBackupMap?.let { pm ->
        val cur = mapController.savedArea()
        cur == null || !cur.contentEquals(pm)
    } == true

    fun work(action: () -> String) {
        if (busy) return
        busy = true; connector.begin(); status = "Working. Do not unplug the cable."
        thread {
            val r = try { action() } catch (_: Exception) { "Operation failed. Check the cable and saved backup." }
            android.os.Handler(ctx.mainLooper).post {
                status = r; record = controller.lastRecord; busy = false; connector.end()
                if (r == BackupController.CABLE_UNPLUGGED || r == BackupController.UNEXPECTED_ANSWER) connector.closePort()
            }
        }
    }

    val openMapFile = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri == null) return@rememberLauncherForActivityResult
        mapStatus = "Reading the street-map file."
        thread {
            var result: Result<ByteArray> = Result.failure(Exception("could not read"))
            runCatching {
                val size = ctx.contentResolver.openAssetFileDescriptor(uri, "r")?.length ?: -1L
                require(size in 1..(MAP_MAX + 1L) || size < 0) { "That file is larger than a street map." }
                val raw = ctx.contentResolver.openInputStream(uri)?.use { stream ->
                    val cap = MAP_MAX + 1
                    val buf = ByteArray(cap)
                    var got = 0
                    while (got < cap) {
                        val n = stream.read(buf, got, cap - got)
                        if (n < 0) break
                        got += n
                    }
                    if (got == 0) error("Could not read the file.")
                    if (got < cap) buf.copyOf(got) else error("That file is larger than a street map.")
                } ?: error("Could not read the file.")
                require(raw.size.toLong() == size || size < 0) { "That file changed while it was read." }
                result = Result.success(raw)
            }
            android.os.Handler(ctx.mainLooper).post {
                runCatching { pendingMap = result.getOrThrow() }.onFailure {
                    mapStatus = it.message ?: "That file is not a street map."
                }
            }
        }
    }

    fun fail(uri: Uri): Nothing {
        openedName = null; shareUri = null; rows = null
        status = "That file is not a DM-32 backup."
        error(status)
    }

    /** Says what a backup's street-map part holds and stages it for the save button. */
    fun noteBundleMap(map: ByteArray?) {
        pendingBackupMap = map
        mapStatus = if (map == null) {
            "This backup holds no street-map part; nothing was saved."
        } else {
            "This backup holds ${MapAreaController.text(MapAreaController.describe(map))}. Choose Save below to keep it as the area file."
        }
    }

    fun readOpened(uri: Uri, raw: ByteArray) {
        openedOwn = false
        // This app's own bundle names its parts; a raw web backup is the whole chip or its first 0x140000 bytes.
        val bundle = parseBundle(raw)
        if (bundle != null) {
            val img = BackupImage.parse(bundle.bytes, bundle.channels)
            rows = Rows(img.zones, img.hasChannels)
            openedName = displayName(ctx, uri)
            shareUri = uri
            noteBundleMap(bundle.map)
            status = "Opened ${openedName ?: "backup"}."
            return
        }
        val base = if (raw.size >= BackupController.BACKUP_END) raw.copyOfRange(0, BackupController.BACKUP_END) else return fail(uri)
        val channels = if (raw.size >= BackupImage.CH_END) raw.copyOfRange(BackupImage.CH_BASE, BackupImage.CH_END) else null
        val img = BackupImage.parse(base, channels)
        rows = Rows(img.zones, img.hasChannels)
        openedName = displayName(ctx, uri)
        shareUri = uri
        pendingBackupMap = null
        mapStatus = "A raw flash file has no named parts, so it has no saved street-map area."
        status = "Opened ${openedName ?: "backup"}."
    }

    val openFile = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri == null) return@rememberLauncherForActivityResult
        status = "Reading backup."
        thread {
            var result: Result<ByteArray> = Result.failure(Exception("could not read"))
            runCatching {
                // A provider may not know the length: a negative one is allowed, the read is capped instead.
                val size = ctx.contentResolver.openAssetFileDescriptor(uri, "r")?.length ?: -1L
                require(size in 1..MAX_RAW_BACKUP || size < 0) { "That file is not a DM-32 backup." }
                val raw = ctx.contentResolver.openInputStream(uri)?.use { stream ->
                    // Read one byte past the limit, so an oversized file is caught by what was read.
                    val cap = (MAX_RAW_BACKUP + 1L).toInt()
                    val buf = ByteArray(cap)
                    var got = 0
                    while (got < cap) {
                        val n = stream.read(buf, got, cap - got)
                        if (n < 0) break
                        got += n
                    }
                    if (got == 0) error("Could not read the file.")
                    if (got < cap) buf.copyOf(got) else error("That file is not a DM-32 backup.")
                } ?: error("Could not read the file.")
                require(raw.size.toLong() == size || size < 0) { "That file changed while it was read." }
                require(raw.size >= BackupController.BACKUP_END) { "That file is not a DM-32 backup." }
                result = Result.success(raw)
            }
            android.os.Handler(ctx.mainLooper).post {
                runCatching { readOpened(uri, result.getOrThrow()) }.onFailure {
                    openedName = null; shareUri = null; rows = null
                    status = it.message ?: "That file is not a DM-32 backup."
                }
            }
        }
    }

    /** Any street-map job, with progress and a cancel the screen can press. */
    fun mapJob(block: (onProgress: (Int, Int) -> Unit) -> String) {
        if (busy) return
        busy = true; connector.begin(); mapStatus = "Working with the street-map area. Do not unplug the cable."
        thread {
            val r = try {
                block { done, total -> mapStatus = "Street map: $done / $total bytes" }
            } catch (_: Exception) { "Operation failed. Check the cable and saved area." }
            android.os.Handler(ctx.mainLooper).post {
                mapStatus = r
                hasSavedArea = mapController.savedArea() != null
                busy = false; connector.end()
                if (r == BackupController.CABLE_UNPLUGGED || r == BackupController.UNEXPECTED_ANSWER) connector.closePort()
            }
        }
    }

    fun readAreaWork() { mapJob { mapController.saveArea(it) } }

    fun openLast() {
        status = "Reading backup."
        thread {
            val saved = runCatching { loadBackup(ctx.filesDir) }.getOrNull()
            android.os.Handler(ctx.mainLooper).post {
                if (saved == null) {
                    status = "No saved backup yet."; openedName = null; shareUri = null; rows = null; openedOwn = false
                    noteBundleMap(null)
                } else {
                    val img = runCatching { BackupImage.parse(saved.bytes, saved.channels) }.getOrNull()
                    if (img == null) {
                        openedName = null; shareUri = null; rows = null; openedOwn = false; status = "That backup could not be read."
                    } else {
                        rows = Rows(img.zones, img.hasChannels)
                        openedName = "last backup"
                        shareUri = FileProvider.getUriForFile(ctx, "${ctx.packageName}.fileprovider", File(ctx.filesDir, BACKUP_FILE_NAME))
                        openedOwn = true
                        noteBundleMap(saved.map)
                        status = if (img.hasChannels) "Opened last backup: ${img.zones.size} zones." else "Opened last backup: no channel area."
                    }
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
        // One list for the whole screen: on a small phone every control stays reachable by scrolling.
        LazyColumn(
            Modifier.fillMaxSize().padding(pad).padding(20.dp),
            verticalArrangement = Arrangement.spacedBy(12.dp),
        ) {
            item { Text("Galena Companion", style = MaterialTheme.typography.headlineMedium) }
            item { Text(UNTESTED_WARNING, color = MaterialTheme.colorScheme.error) }
            item { Text(status) }
            item { OutlinedButton(onClick = { connect() }, Modifier.fillMaxWidth()) { Text("Connect radio (USB)") } }

            item { Text("Read-only backup", style = MaterialTheme.typography.titleMedium) }
            item {
                Button(
                    onClick = { work { controller.backUp(storageCheck(freeBytesOf(ctx.filesDir), defaultSpaceBudget())) } },
                    enabled = !busy && port != null,
                    modifier = Modifier.fillMaxWidth(),
                ) {
                    Text("Back up DM-32 flash")
                }
            }

            record?.let {
                item { Text("Saved backup", style = MaterialTheme.typography.titleMedium) }
                item { Text("SHA-256: ${it.sha256}") }
                item { Text("Bytes: ${it.sizeBytes}") }
                item { Text("Saved: ${it.savedAtMs}") }
            }

            item { Text("Open a saved backup", style = MaterialTheme.typography.titleMedium) }
            item {
                OutlinedButton(
                    onClick = { openFile.launch(arrayOf("*/*")) },
                    modifier = Modifier.fillMaxWidth(),
                ) { Text("Open backup file") }
            }
            item { OutlinedButton(onClick = { openLast() }, modifier = Modifier.fillMaxWidth()) { Text("Open last backup") } }

            item { ChannelEditorSection() }

            item {
                StreetMapSection(
                    status = mapStatus,
                    hasSavedArea = hasSavedArea,
                    busy = busy && port != null,
                    canSaveBackupMap = canSaveBackupMap,
                    canRestore = savedMap != null || hasSavedArea,
                    onReadArea = { readAreaWork() },
                    onSaveBackupMap = { confirmSaveMap = true },
                    onLoadMap = { openMapFile.launch(arrayOf("*/*")) },
                    onRestore = { confirmRestore = true },
                    onCancel = { mapController.cancel() },
                )
            }

            item { RepeaterSection(repeaterStore, port = { port }, onDisconnected = { connector.closePort() }) }

            item { BenchSection(port = { port }, onDisconnected = { connector.closePort() }) }

            item { ContactLogSection(contactStore, contactRevision) { contactRevision++ } }

            item { Text("Net", style = MaterialTheme.typography.titleMedium) }
            item { NetSection(contactStore) { contactRevision++ } }
            item { MessageSection() }

            item { Text("Read-only readouts", style = MaterialTheme.typography.titleMedium) }
            item { RadioReadoutSection(port = { port }, onDisconnected = { connector.closePort() }) }

            item { Text("Update", style = MaterialTheme.typography.titleMedium) }
            item { UpdateSection() }

            rows?.let { r ->
                item { Text(openedName ?: "Opened backup", style = MaterialTheme.typography.titleSmall) }
                item {
                    Button(
                        onClick = { confirmShare = true },
                        enabled = shareUri != null,
                        modifier = Modifier.fillMaxWidth(),
                    ) { Text("Share backup") }
                }
                items(r.total) { i ->
                    val row = r.at(i)
                    Text(row.text, style = if (row.header) MaterialTheme.typography.titleSmall else MaterialTheme.typography.bodySmall)
                }
            }
        }
    }

    pendingMap?.let { file ->
        AlertDialog(
            onDismissRequest = { pendingMap = null },
            title = { Text("Load this street map?") },
            text = {
                Text(
                    "Load this ${file.size}-byte file into the radio's street-map area? The current area is " +
                        "read first and kept in a file you can put back later.",
                )
            },
            confirmButton = {
                Button(onClick = {
                    mapJob { p -> mapController.loadMap(file, { true }, p) }
                    pendingMap = null
                }) { Text("Write") }
            },
            dismissButton = {
                OutlinedButton(onClick = { pendingMap = null }) { Text("Cancel") }
            },
        )
    }

    if (confirmRestore) {
        AlertDialog(
            onDismissRequest = { confirmRestore = false },
            title = { Text("Put the saved area back?") },
            text = { Text("Write the saved bytes back over the street-map area, mark sector included?") },
            confirmButton = {
                Button(onClick = {
                    val saved = savedMap ?: mapController.savedArea()
                    if (saved != null) mapJob { p -> mapController.restoreArea(saved, p) }
                    confirmRestore = false
                }) { Text("Write") }
            },
            dismissButton = {
                OutlinedButton(onClick = { confirmRestore = false }) { Text("Cancel") }
            },
        )
    }

    if (confirmSaveMap) {
        AlertDialog(
            onDismissRequest = { confirmSaveMap = false },
            title = { Text("Save this backup's street-map area?") },
            text = {
                Text(
                    "Write the saved area file from this backup? It holds ${pendingBackupMap?.size ?: 0} bytes, " +
                        "mark sector included, and the web page takes it for put-back.",
                )
            },
            confirmButton = {
                Button(onClick = {
                    pendingBackupMap?.let { pm ->
                        runCatching { writeDurable(File(ctx.filesDir, MAP_AREA_FILE_NAME), pm) }
                            .onSuccess { hasSavedArea = true }
                    }
                    pendingBackupMap = null
                    confirmSaveMap = false
                }) { Text("Save") }
            },
            dismissButton = {
                OutlinedButton(onClick = { confirmSaveMap = false }) { Text("Cancel") }
            },
        )
    }

    if (confirmShare) {
        AlertDialog(
            onDismissRequest = { confirmShare = false },
            title = { Text("Share backup") },
            text = {
                Text(
                    if (openedOwn) "This file holds your radio ID and channels."
                    else "This file may hold your radio ID, channels and contacts.",
                )
            },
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

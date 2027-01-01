package com.billmongan.galena.companion

import android.os.Handler
import android.os.Looper
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.fillMaxWidth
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
import kotlin.concurrent.thread

/** The names `src/pcread.h` gives the read-back areas. */
private val AREA_NAMES = mapOf(0 to "start-up picture", 1 to "DMR IDs", 2 to "repeaters", 3 to "satellites", 4 to "street map")

/** The power words `src/chans.h` encodes in record byte 26 bits 4-5. */
private val POWER_WORDS = listOf("radio", "low", "mid", "high")

/** MHz with five decimals, as the channel page writes them. */
private fun mhz(hz: Long): String = String.format(java.util.Locale.US, "%.5f", hz / 1_000_000.0)

private fun identityLines(i: Identity) = listOf(
    "Who: ${i.who}",
    "Version: ${i.version}",
    "Settings bytes: ${i.settingsBytes}",
    "Layout: ${i.layout}",
    "Flash id: ${i.flashId.toString(16)}",
    "Port mode: ${i.portMode}",
)

private fun statusLines(s: Status): List<String> {
    val mode = when {
        s.am -> "AM"
        s.mode in 0..9 -> listOf("FM", "DMR", "P25", "NXDN", "NXDN96", "dPMR", "YSF", "M17", "D-STAR", "SSB")[s.mode]
        else -> "mode ${s.mode}"
    }
    val flags = listOfNotNull(
        if (s.rx) "rx" else null,
        if (s.tx) "tx" else null,
        if (s.scan) "scan" else null,
        if (s.monitoring) "monitoring" else null,
    ).joinToString(" ").ifEmpty { "none" }
    return listOf(
        "Frequency: ${mhz(s.hz)} MHz",
        "Transmit: ${mhz(s.txHz)} MHz",
        "Mode: $mode",
        "Flags: $flags",
        "Level: ${s.level}",
        "Signal: ${s.dbm} dBm",
        "Source ID: ${s.sourceId}",
        "Talk group: ${s.talkGroup}",
        "Name: ${s.name.ifEmpty { "-" }}",
        "Call: ${s.call.ifEmpty { "-" }}",
        "Battery: ${s.batteryMv} mV (${s.batteryPct}%)",
        "GPS fix: ${s.gpsFix}, used: ${s.gpsUsed}, lat ${s.lat ?: "-"}, lon ${s.lon ?: "-"}",
        "Squelch: ${s.squelch}, wide: ${s.wide}",
        "New texts: ${s.newTexts}",
    )
}

private fun holdsLines(h: Holds) = listOf(
    "ID records: ${h.idRecords}",
    "Repeaters: ${h.repeaters}",
    "Satellites: ${h.satellites} (${h.satellitesFromWeb} from the web)",
    "Boot picture: ${h.bootPicture}",
    "Channel zones: ${h.channelZones}",
    "Knows H/L/Y: ${h.knowsHly}",
    "Reads areas: ${h.readsAreas}, zones: ${h.readsZones}, CRCs: ${h.readsCrcs}",
)

private fun zoneLines(p: ZonePage): List<String> =
    listOf("Zones the radio has: ${p.total}") + p.zones.map {
        "${it.number}. ${it.name.ifEmpty { "(no name)" }} (${it.kindName}), ${it.channelCount} channels" +
            ", shown ${it.shown}, ticked ${it.ticked}"
    }

internal fun channelLines(p: ChannelPage): List<String> =
    listOf("Zone ${p.zone}, from channel ${p.first}: ${p.channels.size} sent") + p.channels.map { c ->
        val tones = listOfNotNull(c.rxToneText, c.txToneText).joinToString("/")
        "${c.index}. ${c.name.ifEmpty { "(no name)" }} ${mhz(c.rxHz)} MHz" +
            (c.txHz?.let { " -> ${mhz(it)}" } ?: " (receive only)") +
            " ${c.mode}" +
            (if (tones.isEmpty()) "" else " tone $tones") +
            " CC${c.colorCode} TS${c.timeslot}" +
            (c.talkGroup?.let { " TG $it" } ?: "") +
            " power ${POWER_WORDS.getOrElse(c.power) { "?" }}" +
            (if (c.skipped) " skipped" else "") +
            (if (c.receiveGroup > 0) " rx group ${c.receiveGroup}" else "") +
            (if (c.digitalName == null) "" else " " + (if (c.groupCall) "group call" else "private call"))
    }

private fun partLines(p: ReadPart): List<String> {
    val preview = p.bytes.take(128).chunked(16).mapIndexed { row, chunk ->
        String.format(
            java.util.Locale.US,
            "%04X: %s",
            row * 16,
            chunk.joinToString(" ") { String.format(java.util.Locale.US, "%02X", it) },
        )
    }
    return listOf("${p.label}: sector ${p.sector}, part ${p.part}, ${p.bytes.size} bytes") +
        preview + listOf("... (${p.bytes.size - 128} more bytes)")
}

private fun crcLines(c: SectorCrcs): List<String> =
    listOf("Area ${c.area}: ${c.count} sectors") +
        c.crcs.mapIndexed { i, crc -> "  sector $i CRC ${String.format(java.util.Locale.US, "%08X", crc)}" }

private fun settingsLines(b: SettingsBlock): List<String> =
    listOf("Settings block at ${b.base}, ${b.size} bytes") +
        (if (b.withheld.isEmpty()) emptyList()
         else listOf("Withheld:", "  " + b.withheld.joinToString(", "))) +
        b.lines

/**
 * The line a failed readout shows. A [RadioReadException] already names its screen; any other failure
 * (a bad offset/length, say) is prefixed with the screen that asked, so the screen never shows a bare
 * exception message.
 */
internal fun readoutFailure(title: String, t: Throwable): String {
    val raw = t.message ?: "failed"
    return if (t is RadioReadException) raw else "$title: $raw"
}

/**
 * The read-only readouts over the cable: one button per PC-link command the firmware already answers
 * (`src/port.c`). Every group shows the UNTESTED banner, and nothing here writes to the radio: the session
 * only sends `I`, `S`, `R`, `N`, `k`, `c`, `L`, `r` and `h`.
 */
@Composable
fun RadioReadoutSection(port: () -> SerialPort?, onDisconnected: () -> Unit = {}) {
    var status by remember {
        mutableStateOf("Connect the radio, then read what it sends. Nothing here writes.")
    }
    var busy by remember { mutableStateOf(false) }
    var lines by remember { mutableStateOf<List<String>>(emptyList()) }
    var offset by remember { mutableStateOf("0") }
    var length by remember { mutableStateOf("64") }
    var fix by remember(port()) { mutableStateOf<Pair<Double, Double>?>(null) }
    var passesOpen by remember { mutableStateOf(false) }
    var zone by remember { mutableStateOf("0") }
    var first by remember { mutableStateOf("0") }
    var sector by remember { mutableStateOf("0") }
    var part by remember { mutableStateOf("0") }
    var area by remember { mutableStateOf("0") }

    /** A non-negative whole number, or null after saying what is wrong. */
    fun num(text: String, label: String): Int? {
        val v = text.trim().toIntOrNull()
        if (v == null || v < 0) {
            status = "$label must be a whole number."
            return null
        }
        return v
    }

    /** Runs one readout off the main thread, so a slow cable is a message rather than a frozen screen. */
    fun read(title: String, block: (Dm32Session) -> List<String>) {
        if (busy) return
        val p = port() ?: run { status = "Connect the radio first."; return }
        busy = true
        status = "Reading $title. Do not unplug the cable."
        thread {
            val out = runCatching { block(Dm32Session(p)) }
            Handler(Looper.getMainLooper()).post {
                busy = false
                out.fold(
                    onSuccess = {
                        lines = it
                        status = "Read $title."
                    },
                    onFailure = {
                        val raw = it.message ?: "failed"
                        val message = readoutFailure(title, it)
                        lines = listOf(message)
                        status = message
                        if (raw == BackupController.CABLE_UNPLUGGED ||
                            raw == BackupController.UNEXPECTED_ANSWER
                        ) {
                            onDisconnected()
                        }
                    },
                )
            }
        }
    }

    Text("Read-only readouts over the cable", style = MaterialTheme.typography.titleMedium)
    Text(UNTESTED_WARNING, color = MaterialTheme.colorScheme.error)
    Text(status)

    ReadoutGroup("Identity") {
        OutlinedButton(
            onClick = { read("Identity") { identityLines(parseIdentity(it.identity())) } },
            enabled = !busy,
            modifier = Modifier.fillMaxWidth(),
        ) { Text("Read identity") }
    }

    ReadoutGroup("Status") {
        OutlinedButton(
            onClick = {
                fix = null
                read("Status") {
                    val snapshot = parseStatus(it.status())
                    if (snapshot.lat != null && snapshot.lon != null) {
                        Handler(Looper.getMainLooper()).post { fix = snapshot.lat to snapshot.lon }
                    }
                    statusLines(snapshot)
                }
            },
            enabled = !busy,
            modifier = Modifier.fillMaxWidth(),
        ) { Text("Read status") }
        OutlinedButton(onClick = { passesOpen = true }, enabled = !busy, modifier = Modifier.fillMaxWidth()) {
            Text("Satellite passes")
        }
        if (passesOpen) SatelliteDialog(fix) { passesOpen = false }
    }

    ReadoutGroup("Settings block") {
        Field(offset, { offset = it }, "Offset")
        Field(length, { length = it }, "Length (at most 512)")
        OutlinedButton(
            onClick = {
                val off = num(offset, "Offset") ?: return@OutlinedButton
                val n = num(length, "Length") ?: return@OutlinedButton
                read("Settings block") { settingsLines(SettingsBlock(off, it.settings(off, n))) }
            },
            enabled = !busy,
            modifier = Modifier.fillMaxWidth(),
        ) { Text("Read settings block") }
    }

    ReadoutGroup("What the radio holds") {
        OutlinedButton(
            onClick = { read("What the radio holds") { holdsLines(parseHolds(it.holds())) } },
            enabled = !busy,
            modifier = Modifier.fillMaxWidth(),
        ) { Text("Read what the radio holds") }
    }

    ReadoutGroup("Zones") {
        Field(first, { first = it }, "First zone")
        OutlinedButton(
            onClick = {
                val f = num(first, "First zone") ?: return@OutlinedButton
                read("Zones") { zoneLines(parseZones(it.zones(f))) }
            },
            enabled = !busy,
            modifier = Modifier.fillMaxWidth(),
        ) { Text("Read zones") }
    }

    ReadoutGroup("A zone's channels") {
        Field(zone, { zone = it }, "Zone")
        Field(first, { first = it }, "First channel")
        OutlinedButton(
            onClick = {
                val z = num(zone, "Zone") ?: return@OutlinedButton
                val f = num(first, "First channel") ?: return@OutlinedButton
                read("Zone channels") { channelLines(parseChannels(it.zoneChannels(z, f))) }
            },
            enabled = !busy,
            modifier = Modifier.fillMaxWidth(),
        ) { Text("Read a zone's channels") }
    }

    ReadoutGroup("Channels back (1 KB)") {
        Field(sector, { sector = it }, "Sector")
        Field(part, { part = it }, "Part 0..3")
        OutlinedButton(
            onClick = {
                val sc = num(sector, "Sector") ?: return@OutlinedButton
                val pt = num(part, "Part") ?: return@OutlinedButton
                read("Channels back") {
                    partLines(parsePart("Channels back", "Channels back", sc, pt, it.channelSector(sc, pt)))
                }
            },
            enabled = !busy,
            modifier = Modifier.fillMaxWidth(),
        ) { Text("Read channels back") }
    }

    ReadoutGroup("Area readback (1 KB)") {
        Field(area, { area = it }, "Area 0..3")
        Field(sector, { sector = it }, "Sector")
        Field(part, { part = it }, "Part 0..3")
        OutlinedButton(
            onClick = {
                val a = num(area, "Area") ?: return@OutlinedButton
                val sc = num(sector, "Sector") ?: return@OutlinedButton
                val pt = num(part, "Part") ?: return@OutlinedButton
                val name = AREA_NAMES[a] ?: "area $a"
                read("Area readback") {
                    partLines(parsePart("Area readback", name, sc, pt, it.areaReadback(a, sc, pt)))
                }
            },
            enabled = !busy,
            modifier = Modifier.fillMaxWidth(),
        ) { Text("Read an area back") }
    }

    ReadoutGroup("Channel sector CRCs") {
        Field(area, { area = it }, "Area (0)")
        OutlinedButton(
            onClick = {
                val a = num(area, "Area") ?: return@OutlinedButton
                read("Sector CRCs") { crcLines(parseSectorCrcs(a, it.sectorCrcs(a))) }
            },
            enabled = !busy,
            modifier = Modifier.fillMaxWidth(),
        ) { Text("Read sector CRCs") }
    }

    if (lines.isNotEmpty()) {
        Text("Last readout", style = MaterialTheme.typography.titleSmall)
        lines.take(80).forEach { Text(it, style = MaterialTheme.typography.bodySmall) }
        if (lines.size > 80) Text("and ${lines.size - 80} more", style = MaterialTheme.typography.bodySmall)
    }
}

/**
 * The N6 street-map screen (`docs/APRS-MAP.md`): reads the radio's whole area through the nine read
 * commands, says what it holds and keeps the exact bytes in a file the offline web page takes for its
 * **Put the saved area back** action. This screen never writes the radio: only the web page sends
 * `n`/`m`/`p`.
 */
@Composable
fun StreetMapSection(
    status: String,
    hasSavedArea: Boolean,
    busy: Boolean,
    canSaveBackupMap: Boolean,
    canRestore: Boolean,
    onReadArea: () -> Unit,
    onSaveBackupMap: () -> Unit,
    onLoadMap: () -> Unit,
    onRestore: () -> Unit,
    onCancel: (() -> Unit)? = null,
) {
    Text("Street map (APRS)", style = MaterialTheme.typography.titleMedium)
    Text(UNTESTED_WARNING, color = MaterialTheme.colorScheme.error)
    Text(status)
    OutlinedButton(onClick = onReadArea, enabled = !busy, modifier = Modifier.fillMaxWidth()) {
        Text("Read and save the street-map area")
    }
    OutlinedButton(onClick = onLoadMap, enabled = !busy, modifier = Modifier.fillMaxWidth()) {
        Text("Load a street-map file")
    }
    OutlinedButton(onClick = onRestore, enabled = !busy && canRestore, modifier = Modifier.fillMaxWidth()) {
        Text(if (canRestore) "Put the saved area back" else "No saved area to put back")
    }
    if (busy && onCancel != null) {
        OutlinedButton(onClick = onCancel, modifier = Modifier.fillMaxWidth()) { Text("Cancel the read") }
    }
    OutlinedButton(
        onClick = onSaveBackupMap,
        enabled = !busy && canSaveBackupMap,
        modifier = Modifier.fillMaxWidth(),
    ) { Text("Save this backup's street-map area") }
    Text(
        if (hasSavedArea) "The saved area file is ready for the web page's Put back."
        else "No saved area file yet.",
        style = MaterialTheme.typography.bodySmall,
    )
}

/**
 * One readout screen: its title, the UNTESTED banner every group carries (`docs/companion.md`), and its
 * own fields and button.
 */
@Composable
private fun ReadoutGroup(title: String, content: @Composable ColumnScope.() -> Unit) {
    Column(Modifier.fillMaxWidth()) {
        Text(title, style = MaterialTheme.typography.titleSmall)
        Text(
            UNTESTED_WARNING,
            style = MaterialTheme.typography.bodySmall,
            color = MaterialTheme.colorScheme.error,
        )
        content()
    }
}

/** One labelled whole-number field; the read buttons parse what it holds. */
@Composable
private fun Field(value: String, onChange: (String) -> Unit, label: String) {
    OutlinedTextField(
        value = value,
        onValueChange = onChange,
        label = { Text(label) },
        singleLine = true,
        modifier = Modifier.fillMaxWidth(),
    )
}

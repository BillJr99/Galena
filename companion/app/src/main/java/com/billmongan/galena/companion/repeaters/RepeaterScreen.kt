package com.billmongan.galena.companion.repeaters

import android.content.Context
import android.os.Handler
import android.os.Looper
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.itemsIndexed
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
import com.billmongan.galena.companion.BackupController
import com.billmongan.galena.companion.Dm32Session
import com.billmongan.galena.companion.SerialPort
import com.billmongan.galena.companion.UNTESTED_WARNING
import com.billmongan.galena.companion.channels.displayName
import com.billmongan.galena.companion.channels.readText
import com.billmongan.galena.companion.parseStatus
import com.billmongan.galena.companion.readoutFailure
import java.io.File
import java.util.Locale
import kotlin.concurrent.thread

/** Where the repeater list lives on the phone, beside the app's other saved files. */
internal fun repeaterLogFile(context: Context): File = File(context.filesDir, "galena-repeaters.json")

/** MHz with five decimals, as the channel page writes them. */
private fun mhz(hz: Long): String = String.format(Locale.US, "%.5f", hz / 1_000_000.0)

/**
 * The repeater list: a CHIRP or RepeaterBook CSV imported from the phone's own storage, kept in the app's
 * file, listed nearest first from a position the person types or reads once from the radio's status answer.
 * No network, no location permission, and nothing here reads or writes a radio beyond that one status read.
 */
@Composable
fun RepeaterSection(store: RepeaterStore, port: () -> SerialPort?, onDisconnected: () -> Unit = {}) {
    val ctx = LocalContext.current
    var revision by remember { mutableStateOf(0) }
    var repeaters by remember(revision) { mutableStateOf(store.repeaters) }
    var status by remember { mutableStateOf("Import a CHIRP or RepeaterBook CSV to list repeaters.") }
    var lat by remember { mutableStateOf("") }
    var lon by remember { mutableStateOf("") }
    var busy by remember { mutableStateOf(false) }

    /** The typed position, or null when it is empty or not a finite in-range coordinate. */
    val origin: Pair<Double, Double>? = positionOf(lat, lon)

    /** Why the typed position cannot be used, or null when it is empty or valid. */
    val originProblem = when {
        lat.isBlank() && lon.isBlank() -> null
        origin == null -> "Latitude must be -90 to 90 and longitude -180 to 180."
        else -> null
    }

    fun import(uri: android.net.Uri) {
        if (busy) return
        busy = true
        status = "Reading ${displayName(ctx, uri) ?: "the file"}."
        thread {
            val result = runCatching { store.import(readText(ctx, uri)) }
            Handler(Looper.getMainLooper()).post {
                busy = false
                result.fold(
                    onSuccess = { imported ->
                        revision++
                        repeaters = store.repeaters
                        status = "Imported ${imported.keptCount} repeaters, skipped ${imported.skippedCount}." +
                            (imported.skipped.firstOrNull()?.let { " First skipped: $it" } ?: "")
                    },
                    onFailure = { status = it.message ?: "That file is not a repeater list." },
                )
            }
        }
    }

    /** Reads the radio's own GPS position once, off the main thread. */
    fun useRadioPosition() {
        if (busy) return
        val p = port() ?: run { status = "Connect the radio first."; return }
        busy = true
        status = "Reading the radio's position."
        thread {
            val out = runCatching { parseStatus(Dm32Session(p).status()) }
            Handler(Looper.getMainLooper()).post {
                busy = false
                out.fold(
                    onSuccess = { s ->
                        if (s.lat != null && s.lon != null) {
                            lat = s.lat.toString()
                            lon = s.lon.toString()
                            status = "Using the radio's position."
                        } else {
                            status = "The radio has no GPS fix yet."
                        }
                    },
                    onFailure = {
                        status = readoutFailure("Status", it)
                        if (it.message == BackupController.CABLE_UNPLUGGED ||
                            it.message == BackupController.UNEXPECTED_ANSWER
                        ) {
                            onDisconnected()
                        }
                    },
                )
            }
        }
    }

    val picker = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) import(uri)
    }

    Text("Repeaters", style = MaterialTheme.typography.titleMedium)
    Text(UNTESTED_WARNING, color = MaterialTheme.colorScheme.error)
    Text(status)
    OutlinedButton(
        onClick = { picker.launch(arrayOf("*/*")) },
        enabled = !busy,
        modifier = Modifier.fillMaxWidth(),
    ) { Text("Import repeater CSV") }
    OutlinedTextField(
        value = lat,
        onValueChange = { lat = it },
        label = { Text("Latitude") },
        singleLine = true,
        modifier = Modifier.fillMaxWidth(),
    )
    OutlinedTextField(
        value = lon,
        onValueChange = { lon = it },
        label = { Text("Longitude") },
        singleLine = true,
        modifier = Modifier.fillMaxWidth(),
    )
    OutlinedButton(
        onClick = { useRadioPosition() },
        enabled = !busy,
        modifier = Modifier.fillMaxWidth(),
    ) { Text("Use the radio's position") }
    if (origin == null) {
        Text(
            originProblem ?: "Type a latitude and longitude, or read the radio's, to sort by distance.",
            style = MaterialTheme.typography.bodySmall,
        )
    }
    LazyColumn(modifier = Modifier.fillMaxWidth().heightIn(max = 260.dp)) {
        itemsIndexed(if (origin == null) repeaters else repeaters.nearest(origin.first, origin.second)) { _, r ->
            val km = if (origin != null && r.latitude != null && r.longitude != null) {
                "  " + String.format(Locale.US, "%.1f", distanceKm(origin.first, origin.second, r.latitude, r.longitude)) + " km"
            } else ""
            val tone = if (r.tone.isEmpty()) "" else "  ${r.tone}"
            Text(
                "${r.name.ifEmpty { "(no name)" }}  ${mhz(r.rxHz)} MHz  ${r.mode}$tone$km",
                style = MaterialTheme.typography.bodySmall,
            )
        }
    }
    Text(
        "${repeaters.size} saved. A second import replaces the list, never adds to it.",
        style = MaterialTheme.typography.bodySmall,
    )
}

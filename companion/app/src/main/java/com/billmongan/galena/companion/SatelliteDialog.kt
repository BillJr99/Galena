package com.billmongan.galena.companion

import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.ui.unit.dp
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.*
import androidx.compose.runtime.*
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.InputStream
import java.time.Instant
import java.time.ZoneOffset
import java.time.format.DateTimeFormatter
import java.util.Locale
import kotlin.math.abs
import kotlin.math.roundToLong

internal fun readElements(input: InputStream): List<Orbit> {
    val bytes = ByteArray(1024 * 1024 + 1)
    var count = 0
    while (count < bytes.size) {
        val n = input.read(bytes, count, bytes.size - count)
        if (n < 0) break
        require(n > 0)
        count += n
    }
    require(count < bytes.size) { "Choose a file no larger than 1 MiB." }
    return parseElements(bytes.decodeToString(0, count, throwOnInvalidSequence = true))
}

private val utc = DateTimeFormatter.ofPattern("MMM d HH:mm:ss", Locale.US).withZone(ZoneOffset.UTC)
private val utcDate = DateTimeFormatter.ofPattern("MMM d, yyyy", Locale.US).withZone(ZoneOffset.UTC)

// A phone clock that has drifted either way makes the elements unusable, so the warning names the date the
// phone itself reports. The TLE epoch and the phone clock are both seconds, and the app shows UTC.
internal fun staleWarning(epoch: Double, now: Double): String? {
    if (abs(now - epoch) <= 14 * 86400) return null
    val date = utcDate.format(Instant.ofEpochSecond(now.roundToLong()))
    return "Elements are more than 14 days from the phone date (UTC $date). Times may be inaccurate."
}

private fun Look.label(): String {
    val direction = listOf("N", "NE", "E", "SE", "S", "SW", "W", "NW")[((az + 22.5) / 45).toInt() % 8]
    return "${utc.format(Instant.ofEpochSecond(time.roundToLong()))}  $direction ${az.roundToLong() % 360}°"
}

@Composable
internal fun SatelliteDialog(
    fix: Pair<Double, Double>?,
    initial: List<Orbit> = emptyList(),
    load: (() -> List<Orbit>)? = null,
    close: () -> Unit,
) {
    val resolver = LocalContext.current.contentResolver
    val scope = rememberCoroutineScope()
    var lat by remember { mutableStateOf("") }
    var lon by remember { mutableStateOf("") }
    var entries by remember { mutableStateOf(initial) }
    var index by remember { mutableIntStateOf(0) }
    var menu by remember { mutableStateOf(false) }
    var result by remember { mutableStateOf<List<Pass>?>(null) }
    var busy by remember { mutableStateOf(false) }
    var error by remember { mutableStateOf<String?>(null) }

    fun <T> compute(task: () -> T, accept: (T) -> Unit) {
        busy = true
        error = null
        scope.launch {
            try {
                accept(withContext(Dispatchers.IO) { task() })
            } catch (e: IllegalArgumentException) {
                error = e.message?.takeUnless { it.startsWith("Failed requirement") } ?: "Invalid TLE file."
            } catch (_: Exception) {
                error = "Could not read the file or calculate passes."
            } finally {
                busy = false
            }
        }
    }

    fun show(list: List<Orbit>) {
        entries = list
        index = 0
        result = null
        menu = false
    }

    val picker = rememberLauncherForActivityResult(ActivityResultContracts.OpenDocument()) { uri ->
        if (uri != null) compute({
            requireNotNull(resolver.openInputStream(uri)) { "Cannot open this file." }.use { readElements(it) }
        }) { show(it) }
    }
    AlertDialog(
        onDismissRequest = close,
        title = { Text("Satellite passes") },
        confirmButton = { TextButton(onClick = close) { Text("Close") } },
        text = {
            Column(Modifier.verticalScroll(rememberScrollState())) {
                Text("Enter decimal degrees. South and west are negative.")
                OutlinedTextField(lat, { lat = it; result = null }, enabled = !busy,
                    singleLine = true, label = { Text("Latitude") })
                OutlinedTextField(lon, { lon = it; result = null }, enabled = !busy,
                    singleLine = true, label = { Text("Longitude") })
                if (fix != null) {
                    OutlinedButton(enabled = !busy, onClick = {
                        lat = fix.first.toString()
                        lon = fix.second.toString()
                        result = null
                    }) { Text("Use radio fix") }
                } else Text("For a radio fix, close this window and read status first.")
                OutlinedButton(enabled = !busy && !menu, onClick = {
                    // [load] stands in for the document picker where no document provider exists (tests).
                    if (load != null) compute(load) { show(it) } else picker.launch(arrayOf("*/*"))
                }) {
                    Text("Choose TLE file")
                }
                error?.let { Text(it, color = MaterialTheme.colorScheme.error) }
                if (busy) Text("Working…")
                entries.getOrNull(index)?.let { orbit ->
                    Text(orbit.name, style = MaterialTheme.typography.titleMedium)
                    if (entries.size > 1) {
                        TextButton(enabled = !busy, onClick = { menu = !menu }) {
                            Text("Choose satellite (${index + 1} of ${entries.size})")
                        }
                        if (menu) SatelliteChoices(entries) {
                            index = it
                            menu = false
                            result = null
                        }
                    }
                    staleWarning(orbit.epoch, System.currentTimeMillis() / 1000.0)?.let {
                        Text(it, color = MaterialTheme.colorScheme.error)
                    }
                    Button(enabled = !busy && !menu, onClick = {
                        val latitude = lat.toDoubleOrNull() ?: Double.NaN
                        val longitude = lon.toDoubleOrNull() ?: Double.NaN
                        result = null
                        compute({ orbit.passes(latitude, longitude, System.currentTimeMillis() / 1000.0) }) {
                            result = it
                        }
                    }) { Text("Predict") }
                    result?.let { passes ->
                        if (passes.isEmpty()) Text("No rises in the next 24 hours.")
                        else Text("Next 24 hours · UTC · true bearings")
                        for (pass in passes) {
                            HorizontalDivider()
                            Text("Rise  ${pass.rise.label()}")
                            Text("Peak  ${pass.peak.label()} · ${pass.peak.el.roundToLong()}° up")
                            Text("Set  ${pass.set.label()}")
                        }
                    }
                }
            }
        },
    )
}

@Composable
private fun SatelliteChoices(entries: List<Orbit>, select: (Int) -> Unit) {
    LazyColumn(Modifier.height(180.dp)) {
        items(entries.size) { i ->
            TextButton(onClick = { select(i) }) { Text(entries[i].name) }
        }
    }
}

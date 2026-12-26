package com.billmongan.galena.companion.update

import android.content.Context
import android.content.Intent
import android.os.Handler
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.core.content.FileProvider
import com.billmongan.galena.companion.UNTESTED_WARNING
import java.io.File
import kotlin.concurrent.thread

/** Where a downloaded APK is kept while the person decides; the cache, so it never piles up. */
private fun updateDir(ctx: Context): File = File(ctx.cacheDir, "updates")

/**
 * One section: a check the person starts, then the version, SHA-256 and signer it found, then one tap
 * to open Android's installer. It never installs by itself and never checks in the background.
 */
@Composable
fun UpdateSection() {
    val ctx = LocalContext.current
    val facts = remember(ctx) { AndroidApkFacts(ctx) }
    var status by remember { mutableStateOf("Not checked.") }
    var lines by remember { mutableStateOf<List<String>>(emptyList()) }
    var busy by remember { mutableStateOf(false) }
    var found by remember { mutableStateOf<Update?>(null) }
    var confirm by remember { mutableStateOf(false) }

    fun check() {
        if (busy) return
        busy = true; found = null; lines = emptyList(); status = "Checking GitHub for a release."
        thread {
            val result = runCatching {
                UpdateCheck(HttpsGet(), facts, facts, updateDir(ctx)).check()
            }.getOrElse { Checked.Refused("The check failed: ${it.message ?: "no answer"}.") }
            Handler(ctx.mainLooper).post {
                busy = false
                when (result) {
                    is Checked.Ready -> {
                        val u = result.update
                        found = u
                        status = "Version ${u.versionName} passed every check."
                        lines = listOf(
                            "Version: ${u.versionName} (${u.versionCode}), this app is ${facts.installedVersionCode}",
                            "File: ${u.apk.name}",
                            "SHA-256: ${u.sha256}",
                            "Signer: ${u.signerSha256}",
                        )
                    }
                    is Checked.Refused -> {
                        status = result.why
                        lines = emptyList()
                    }
                }
            }
        }
    }

    Column(Modifier.fillMaxWidth()) {
        Text("Update", style = MaterialTheme.typography.titleSmall)
        Text(
            UNTESTED_WARNING,
            style = MaterialTheme.typography.bodySmall,
            color = MaterialTheme.colorScheme.error,
        )
        Text("Checks GitHub only when you ask. It sends nothing about this phone, and it never installs without your tap.")
        Text(status)
        OutlinedButton(onClick = { check() }, enabled = !busy, modifier = Modifier.fillMaxWidth()) {
            Text("Check for update")
        }
        lines.forEach { Text(it, style = MaterialTheme.typography.bodySmall) }
        found?.let { u ->
            Button(onClick = { confirm = true }, modifier = Modifier.fillMaxWidth()) {
                Text("Install version ${u.versionName}")
            }
        }
    }

    val ready = found
    if (confirm && ready != null) {
        AlertDialog(
            onDismissRequest = { confirm = false },
            title = { Text("Install version ${ready.versionName}?") },
            text = {
                Text(
                    "Android's installer asks for its own confirmation. This app only opens it, after checking " +
                        "the file's SHA-256 and signing certificate.",
                )
            },
            confirmButton = {
                Button(onClick = {
                    val refusal = install(ctx, ready.apk)
                    if (refusal != null) status = refusal
                    confirm = false
                }) { Text("Open installer") }
            },
            dismissButton = {
                OutlinedButton(onClick = { confirm = false }) { Text("Cancel") }
            },
        )
    }
}

/**
 * Runs [start], or names why it could not run. The installer is another app, and a phone with nothing
 * to answer must not take this one down with it.
 */
internal fun guarded(start: () -> Unit): String? = try {
    start()
    null
} catch (t: Throwable) {
    "The installer could not be opened: ${t.message ?: "no answer"}."
}

/** Hands the checked file to Android's installer. The app cannot install it itself. */
private fun install(ctx: Context, apk: File): String? = guarded {
    val uri = FileProvider.getUriForFile(ctx, "${ctx.packageName}.fileprovider", apk)
    val open = Intent(Intent.ACTION_VIEW).apply {
        setDataAndType(uri, "application/vnd.android.package-archive")
        addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
    }
    ctx.startActivity(open)
}

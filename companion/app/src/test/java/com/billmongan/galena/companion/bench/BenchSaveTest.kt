package com.billmongan.galena.companion.bench

import android.app.Activity
import android.content.Context
import android.content.Intent
import android.net.Uri
import androidx.activity.ComponentActivity
import androidx.activity.compose.LocalActivityResultRegistryOwner
import androidx.activity.result.ActivityResultRegistry
import androidx.activity.result.ActivityResultRegistryOwner
import androidx.activity.result.contract.ActivityResultContract
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.ui.test.junit4.createAndroidComposeRule
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.Modifier
import androidx.compose.ui.test.performScrollTo
import androidx.core.app.ActivityOptionsCompat
import com.billmongan.galena.companion.SerialPort
import androidx.test.core.app.ApplicationProvider
import androidx.test.ext.junit.runners.AndroidJUnit4
import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config
import java.io.ByteArrayOutputStream
import java.io.File

/**
 * Saving and sharing the bench report. Both build the JSON from the saved marks at the moment the picker
 * answers, so a rotation or process kill under the picker cannot write an empty file, and both use the
 * last radio version that was read rather than a fresh read that fails with no cable.
 */
@RunWith(AndroidJUnit4::class)
@Config(sdk = [34], qualifiers = "w411dp-h891dp-hdpi")
class BenchSaveTest {
    @get:Rule val rule = createAndroidComposeRule<ComponentActivity>()

    /** Answers the file picker with [uri] the moment the screen asks for a file. */
    private class UriResultRegistry(private val uri: Uri) : ActivityResultRegistry() {
        override fun <I, O> onLaunch(
            requestCode: Int,
            contract: ActivityResultContract<I, O>,
            input: I,
            options: ActivityOptionsCompat?,
        ) {
            dispatchResult(requestCode, Activity.RESULT_OK, Intent().setData(uri))
        }
    }

    /** A scripted radio: answers each PC-link command from [respond]. */
    private class FakeRadio(private val respond: (Char) -> ByteArray) : SerialPort {
        private var pending = ByteArray(0)
        override fun write(data: ByteArray) { pending += respond(data[2].toInt().toChar()) }
        override fun read(count: Int, timeoutMs: Long): ByteArray {
            val n = minOf(count, pending.size)
            return pending.copyOfRange(0, n).also { pending = pending.copyOfRange(n, pending.size) }
        }
        override fun drop() { pending = ByteArray(0) }
    }

    /** A PC-link answer frame: `AB CD cmd|0x80 len(2, LE) payload sum` (`src/port.c`). */
    private fun pcAnswer(cmd: Char, payload: ByteArray): ByteArray {
        val f = ByteArray(6 + payload.size)
        f[0] = 0xAB.toByte(); f[1] = 0xCD.toByte(); f[2] = (cmd.code or 0x80).toByte()
        f[3] = (payload.size and 0xFF).toByte(); f[4] = (payload.size shr 8 and 0xFF).toByte()
        payload.copyInto(f, 5)
        var s = (f[2].toInt() and 0xFF) + (f[3].toInt() and 0xFF) + (f[4].toInt() and 0xFF)
        for (b in payload) s += b.toInt() and 0xFF
        f[5 + payload.size] = (s and 0xFF).toByte()
        return f
    }

    /** The 40-byte `I` answer with the label `"WAVEX DM-32 [version]"`. */
    private fun identityPayload(version: String): ByteArray {
        val b = ByteArray(40)
        val who = "WAVEX DM-32 $version".toByteArray(Charsets.US_ASCII)
        who.copyInto(b, 0, 0, minOf(who.size, 24))
        return b
    }

    /** The 16-byte bench telemetry record, magic `GBT1`, with one uptime value. */
    private fun telemetryPayload(uptime: Int): ByteArray {
        val b = ByteArray(16)
        b[0] = 0x31; b[1] = 0x54; b[2] = 0x42; b[3] = 0x47
        b[4] = (uptime and 0xFF).toByte(); b[5] = (uptime shr 8 and 0xFF).toByte()
        return b
    }

    /** Composes the bench with the picker answered by [uri]; returns what the picker wrote. */
    private fun composeBench(uri: Uri, port: () -> SerialPort? = { null }, show: () -> Boolean = { true }): ByteArrayOutputStream {
        val ctx = ApplicationProvider.getApplicationContext<Context>()
        val saved = ByteArrayOutputStream()
        val owner = object : ActivityResultRegistryOwner {
            override val activityResultRegistry: ActivityResultRegistry = UriResultRegistry(uri)
        }
        rule.activityRule.scenario.onActivity { activity ->
            shadowOf(activity.contentResolver).registerOutputStream(uri, saved)
        }
        rule.setContent {
            CompositionLocalProvider(LocalActivityResultRegistryOwner provides owner) {
                Column(Modifier.verticalScroll(rememberScrollState())) {
                    if (show()) BenchSection(port = port)
                }
            }
        }
        return saved
    }

    private fun waitFor(text: String) {
        rule.waitUntil(5_000L) { rule.onAllNodesWithText(text).fetchSemanticsNodes().isNotEmpty() }
    }

    @Test
    fun saveAndShareUseTheLastVersionReadAfterTheCableIsUnplugged() {
        val ctx = ApplicationProvider.getApplicationContext<Context>()
        benchFile(ctx).delete()
        File(ctx.cacheDir, "bench").deleteRecursively()
        val radio = FakeRadio { cmd ->
            when (cmd) {
                'I' -> pcAnswer('I', identityPayload("9.9"))
                'v' -> pcAnswer('v', telemetryPayload(100))
                else -> ByteArray(0)
            }
        }
        var connected = true
        val uri = Uri.parse("content://galena.test/bench.json")
        val saved = composeBench(uri, port = { if (connected) radio else null })
        // Read while the cable is on, and let the report read the radio's own version.
        rule.onAllNodesWithText("Read before")[0].performScrollTo().performClick()
        waitFor("Telemetry before read.")
        rule.onNodeWithText("Report").performClick()
        waitFor("Report ready.")
        // Unplug: a fresh read would fail and must not overwrite the version that was read.
        connected = false
        rule.waitForIdle()
        rule.onNodeWithText("Save results").performClick()
        waitFor("Report saved.")
        assertEquals("9.9", JSONObject(String(saved.toByteArray(), Charsets.UTF_8)).getString("firmware"))
        rule.onNodeWithText("Share").performClick()
        waitFor("Sharing the bench results.")
        val shared = File(ctx.cacheDir, "bench").listFiles()!!.maxByOrNull { it.lastModified() }!!
        assertEquals("9.9", JSONObject(shared.readText()).getString("firmware"))
    }

    @Test
    fun savingAfterTheSectionIsRecomposedWritesTheWholeJson() {
        val ctx = ApplicationProvider.getApplicationContext<Context>()
        benchFile(ctx).delete()
        BenchStore(benchFile(ctx)).save(listOf(BenchRow("BK01", BenchMark.FAIL, "still here", null, null, "2.0")))
        var show = true
        val uri = Uri.parse("content://galena.test/bench-rebuilt.json")
        val saved = composeBench(uri, show = { show })
        // A rotation or process kill throws away the composition's remembered forms.
        show = false
        rule.waitForIdle()
        show = true
        rule.waitForIdle()
        rule.onNodeWithText("Save results").performClick()
        waitFor("Report saved.")
        val json = JSONObject(String(saved.toByteArray(), Charsets.UTF_8))
        assertTrue("the rebuilt report is empty", json.toString().isNotEmpty())
        assertEquals("2.0", json.getString("firmware"))
        assertEquals("still here", json.getJSONArray("checks").getJSONObject(0).getString("note"))
        assertEquals("FAIL", json.getJSONArray("checks").getJSONObject(0).getString("mark"))
    }
}

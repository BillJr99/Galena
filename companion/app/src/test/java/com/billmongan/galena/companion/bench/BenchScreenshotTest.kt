package com.billmongan.galena.companion.bench

import android.content.Context
import android.graphics.Bitmap
import android.graphics.Canvas
import android.os.Handler
import android.os.Looper
import android.view.PixelCopy
import androidx.activity.ComponentActivity
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.test.junit4.createAndroidComposeRule
import androidx.test.core.app.ApplicationProvider
import androidx.test.ext.junit.runners.AndroidJUnit4
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config
import org.robolectric.annotation.GraphicsMode
import java.io.File

/**
 * Renders the bench screen in light and dark and writes PNGs for the docs, the way Lodestone's
 * ScreenshotTest does. Nothing here touches a radio or the network.
 *
 * The three backup checks are saved as Pass first, so the picture shows the whole bench enabled. The
 * output directory comes from GALENA_SCREENSHOT_DIR (tools/galena/companion-shots.sh sets it), and
 * falls back to build/screenshots.
 */
@RunWith(AndroidJUnit4::class)
@Config(sdk = [34], qualifiers = "w411dp-h1500dp-hdpi")
@GraphicsMode(GraphicsMode.Mode.NATIVE)
class BenchScreenshotTest {
    @get:Rule val rule = createAndroidComposeRule<ComponentActivity>()

    /** The window as a bitmap. Compose's own captureToImage never draws under Robolectric's paused looper. */
    private fun grab(): Bitmap {
        rule.waitForIdle()
        val window = rule.activity.window
        val v = window.decorView
        val bmp = Bitmap.createBitmap(v.width, v.height, Bitmap.Config.ARGB_8888)
        var result = -1
        PixelCopy.request(window, bmp, { result = it }, Handler(Looper.getMainLooper()))
        shadowOf(Looper.getMainLooper()).idle()
        if (result != PixelCopy.SUCCESS) {
            bmp.eraseColor(0)
            v.draw(Canvas(bmp))
        }
        return bmp
    }

    @Test
    fun rendersTheBenchLightAndDark() {
        val ctx = ApplicationProvider.getApplicationContext<Context>()
        BenchStore(benchFile(ctx)).save(backupChecks.map { BenchRow(it.id, BenchMark.PASS, "", null, null) })
        val dir = File(System.getenv("GALENA_SCREENSHOT_DIR") ?: "build/screenshots").also { it.mkdirs() }
        var dark by mutableStateOf(false)
        rule.setContent {
            MaterialTheme(colorScheme = if (dark) darkColorScheme() else lightColorScheme()) { BenchSection() }
        }
        val written = ArrayList<String>()
        for (d in listOf(false, true)) {
            dark = d
            val name = "bench-${if (d) "dark" else "light"}.png"
            File(dir, name).outputStream().use { grab().compress(Bitmap.CompressFormat.PNG, 90, it) }
            written += name
        }
        assertTrue("the bench light and dark pictures were written", written.size == 2)
    }
}

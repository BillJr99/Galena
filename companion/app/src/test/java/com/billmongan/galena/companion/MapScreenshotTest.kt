package com.billmongan.galena.companion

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
 * Renders the N6 street-map screen in light and dark at one window width, for docs/screenshots/companion.
 * Nothing here touches a radio or the network. The width comes from the subclass's [CONFIG]; the picture
 * name says which one it is.
 */
@GraphicsMode(GraphicsMode.Mode.NATIVE)
abstract class MapScreenshotTestBase {
    /** The file name this width writes. */
    protected abstract val name: String

    @get:Rule val rule = createAndroidComposeRule<ComponentActivity>()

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
    fun rendersLightAndDark() {
        val dir = File(System.getenv("GALENA_SCREENSHOT_DIR") ?: "build/screenshots").also { it.mkdirs() }
        var dark by mutableStateOf(false)
        rule.setContent {
            MaterialTheme(colorScheme = if (dark) darkColorScheme() else lightColorScheme()) {
                StreetMapSection(
                    status = "Saved the street-map area ($MAP_SAVE_MAX bytes): a street map (Made Up Town, 546 bytes).",
                    hasSavedArea = true,
                    busy = false,
                    canSaveBackupMap = true,
                    canRestore = true,
                    onReadArea = {},
                    onSaveBackupMap = {},
                    onLoadMap = {},
                    onRestore = {},
                )
            }
        }
        val written = ArrayList<String>()
        for (d in listOf(false, true)) {
            dark = d
            val file = "$name-${if (d) "dark" else "light"}.png"
            File(dir, file).outputStream().use { grab().compress(Bitmap.CompressFormat.PNG, 90, it) }
            written += file
        }
        assertTrue("the $name light and dark pictures were written", written.size == 2)
    }
}

/** A phone-width window. */
@RunWith(AndroidJUnit4::class)
@Config(sdk = [34], qualifiers = "w411dp-h1500dp-hdpi")
class MapPhoneScreenshotTest : MapScreenshotTestBase() {
    override val name = "map-phone"
}

/** A laptop-width window. */
@RunWith(AndroidJUnit4::class)
@Config(sdk = [34], qualifiers = "w1280dp-h1024dp-xhdpi")
class MapLaptopScreenshotTest : MapScreenshotTestBase() {
    override val name = "map-laptop"
}

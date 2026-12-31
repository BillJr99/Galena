package com.billmongan.galena.companion.channels

import android.app.Activity
import android.content.Intent
import android.net.Uri
import android.os.Bundle
import androidx.activity.compose.LocalActivityResultRegistryOwner
import androidx.activity.result.ActivityResultContract
import androidx.activity.result.ActivityResultRegistry
import androidx.activity.result.ActivityResultRegistryOwner
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.junit4.createComposeRule
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollTo
import androidx.test.ext.junit.runners.AndroidJUnit4
import org.json.JSONArray
import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config
import java.io.ByteArrayInputStream
import java.io.ByteArrayOutputStream

/**
 * The real section's own Apply path. A DMR channel keeps its digital group and talk group; an FM channel is not
 * given a digital group. The `if (mode == "DMR")` line in ChannelEditorSection is the line under test, so the FM
 * case fails when that condition is dropped.
 */
@RunWith(AndroidJUnit4::class)
@Config(sdk = [34], qualifiers = "h1000dp")
class ChannelEditorSectionApplyTest {
    @get:Rule val rule = createComposeRule()

    /** Answers the file picker with [uri] the moment the section asks for a file. */
    private class UriResultRegistry(private val uri: Uri) : ActivityResultRegistry() {
        override fun <I, O> onLaunch(
            requestCode: Int,
            contract: ActivityResultContract<I, O>,
            input: I,
            options: Bundle?,
        ) {
            dispatchResult(requestCode, contract.parseResult(Activity.RESULT_OK, Intent().setData(uri)))
        }
    }

    private class OpenedFile(val saved: ByteArrayOutputStream)

    private fun fileText(mode: String, digital: JSONObject?): String {
        val channel = JSONObject()
            .put("id", "c1").put("name", "Home")
            .put("rxHz", 146_520_000L).put("txHz", JSONObject.NULL)
            .put("mode", mode).put("power", "high").put("scan", true).put("squelch", 1)
            .put("rxTone", JSONObject.NULL).put("txTone", JSONObject.NULL)
            .put("digital", digital ?: JSONObject.NULL).put("extra", JSONObject.NULL)
        return JSONObject().put("format", "radio-channels").put("version", 1)
            .put("zones", JSONArray()).put("channels", JSONArray().put(channel))
            .toString()
    }

    /** Renders the real section, answers the picker with [text], and waits until the channel is listed. */
    private fun openSection(text: String): OpenedFile {
        val uri = Uri.parse("content://galena.test/channels.json")
        val saved = ByteArrayOutputStream()
        val owner = object : ActivityResultRegistryOwner {
            override val activityResultRegistry: ActivityResultRegistry = UriResultRegistry(uri)
        }
        rule.activityRule.scenario.onActivity { activity ->
            shadowOf(activity.contentResolver).registerInputStream(uri, ByteArrayInputStream(text.toByteArray(Charsets.UTF_8)))
            shadowOf(activity.contentResolver).registerOutputStream(uri, saved)
        }
        rule.setContent {
            CompositionLocalProvider(LocalActivityResultRegistryOwner provides owner) {
                ChannelEditorSection()
            }
        }
        rule.onNodeWithText("Open channel file").performClick()
        rule.waitUntil(5_000L) {
            rule.onAllNodesWithText("Edit c1").fetchSemanticsNodes().isNotEmpty()
        }
        return OpenedFile(saved)
    }

    /** Opens the channel, optionally toggles its group call, optionally makes it FM, then applies and saves. */
    private fun applyAndSave(opened: OpenedFile, toggleGroup: Boolean, makeFm: Boolean) {
        rule.onNodeWithText("Edit c1").performScrollTo().performClick()
        if (toggleGroup) {
            rule.onNodeWithText("Group call: false").performScrollTo().performClick()
            rule.onNodeWithText("Group call: true").assertIsDisplayed()
        }
        if (makeFm) {
            rule.onNodeWithText("Mode: DMR").performScrollTo().performClick()
            rule.onNodeWithText("FM").performScrollTo().performClick()
        }
        rule.onNodeWithText("Apply").performClick()
        rule.onNodeWithText("Save").performClick()
        rule.waitUntil(5_000L) {
            rule.onAllNodesWithText("Saved", substring = true).fetchSemanticsNodes().isNotEmpty()
        }
    }

    private fun savedChannel(opened: OpenedFile): JSONObject {
        val saved = JSONObject(String(opened.saved.toByteArray(), Charsets.UTF_8))
        return saved.getJSONArray("channels").getJSONObject(0)
    }

    @Test fun dmrApplyStoresTheGroupAndKeepsTheTalkGroup() {
        val digital = JSONObject().put("colorCode", 4).put("slot", 2).put("talkGroup", 9)
        val opened = openSection(fileText("DMR", digital))
        applyAndSave(opened, toggleGroup = true, makeFm = false)
        val digitalSaved = savedChannel(opened).getJSONObject("digital")
        assertTrue("DMR must store the group flag", digitalSaved.getBoolean("group"))
        assertEquals("the talk group is kept", 9, digitalSaved.getInt("talkGroup"))
        assertEquals("the colour code is kept", 4, digitalSaved.getInt("colorCode"))
    }

    @Test fun fmApplyStoresNoDigitalGroupAndKeepsTheTalkGroup() {
        val digital = JSONObject().put("colorCode", 4).put("slot", 2).put("talkGroup", 9)
        val opened = openSection(fileText("DMR", digital))
        // The group call is set while the channel is still DMR, then the mode becomes FM before Apply.
        applyAndSave(opened, toggleGroup = true, makeFm = true)
        val channel = savedChannel(opened)
        assertEquals("FM", channel.getString("mode"))
        val digitalSaved = channel.optJSONObject("digital")
        assertTrue(
            "FM must not gain a digital group, saved: $channel",
            digitalSaved == null || !digitalSaved.has("group"),
        )
        assertEquals("the talk group is kept", 9, digitalSaved!!.getInt("talkGroup"))
    }
}

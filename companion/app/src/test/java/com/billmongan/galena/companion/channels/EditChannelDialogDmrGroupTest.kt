package com.billmongan.galena.companion.channels

import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.runtime.mutableStateOf
import org.json.JSONArray
import androidx.compose.ui.test.junit4.createComposeRule
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollTo
import androidx.test.ext.junit.runners.AndroidJUnit4
import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.annotation.Config
import org.robolectric.annotation.GraphicsMode

@RunWith(AndroidJUnit4::class)
@GraphicsMode(GraphicsMode.Mode.NATIVE)
@Config(sdk = [34], qualifiers = "w420dp-h1000dp")
class EditChannelDialogDmrGroupTest {
    @get:Rule val rule = createComposeRule()

    private fun openDialog(mode: String, initial: Any? = null): ChannelEditViewModel {
        val digital = JSONObject().put("colorCode", 4).put("slot", 2).put("talkGroup", 9)
        if (initial != null) digital.put("group", initial)
        val channel = JSONObject()
            .put("id", "c1").put("name", "Home")
            .put("rxHz", 146_520_000L).put("txHz", JSONObject.NULL)
            .put("mode", mode).put("power", "high").put("scan", true).put("squelch", 1)
            .put("rxTone", JSONObject.NULL).put("txTone", JSONObject.NULL)
            .put("digital", if (mode == "DMR") digital else JSONObject.NULL).put("extra", JSONObject.NULL)
        val file = JSONObject().put("format", "radio-channels").put("version", 1)
            .put("zones", JSONArray()).put("channels", JSONArray().put(channel))
        val vm = ChannelEditViewModel()
        assertEquals(emptyList<Problem>(), vm.open(file.toString()))
        val visible = mutableStateOf(true)
        rule.setContent {
            if (visible.value) EditChannelDialog(
                channel = vm.channels().single(),
                onDismiss = { visible.value = false },
                onApply = { _, _, _, selected, _, _, group ->
                    assertEquals("DMR", selected)
                    vm.setDigitalGroup("c1", group)
                    null
                },
            )
        }
        return vm
    }

    private fun toggle(value: Boolean) = rule.onNodeWithText("Group call: $value").performScrollTo()

    private fun roundTrip(initial: Any?, expected: Boolean) {
        val vm = openDialog("DMR", initial)
        toggle(!expected).assertIsDisplayed().performClick()
        toggle(expected).assertIsDisplayed()
        rule.onNodeWithText("Apply").performClick()
        rule.onNodeWithText("Apply").assertDoesNotExist()
        var saved = ""
        val target = object : SaveTarget {
            override fun lastModified() = 0L
            override fun write(text: String) { saved = text }
        }
        assertEquals(SaveResult.Saved, vm.save(target))
        val reopened = ChannelEditViewModel()
        assertEquals(emptyList<Problem>(), reopened.open(saved))
        val channel = reopened.channels().single()
        assertEquals(expected, digitalGroupOf(channel))
        assertEquals(9, channel.getJSONObject("digital").getInt("talkGroup"))
    }

    @Test fun settingGroupSurvivesSaveAndReload() = roundTrip(null, true)

    @Test fun clearingNumericGroupSurvivesSaveAndReload() = roundTrip(1, false)

    @Test fun onlyDmrShowsTheGroupToggle() {
        openDialog("FM")
        rule.onNodeWithText("Group call:", substring = true).assertDoesNotExist()
        rule.onNodeWithText("Mode: FM").performScrollTo().performClick()
        rule.onNodeWithText("DMR").performScrollTo().performClick()
        toggle(false).assertIsDisplayed()
        rule.onNodeWithText("Mode: DMR").performScrollTo().performClick()
        rule.onNodeWithText("FM").performScrollTo().performClick()
        rule.onNodeWithText("Group call:", substring = true).assertDoesNotExist()
    }
}

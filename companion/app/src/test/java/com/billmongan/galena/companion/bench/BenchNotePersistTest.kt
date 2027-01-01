package com.billmongan.galena.companion.bench

import android.content.Context
import androidx.activity.ComponentActivity
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.test.assertTextContains
import androidx.compose.ui.test.hasSetTextAction
import androidx.compose.ui.test.junit4.createAndroidComposeRule
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performTextInput
import androidx.test.core.app.ApplicationProvider
import androidx.test.ext.junit.runners.AndroidJUnit4
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.annotation.Config

/** A note typed just before the screen closes is written at once, not lost with the debounce. */
@RunWith(AndroidJUnit4::class)
@Config(sdk = [34], qualifiers = "w411dp-h891dp-hdpi")
class BenchNotePersistTest {
    @get:Rule val rule = createAndroidComposeRule<ComponentActivity>()

    @Test
    fun aNoteTypedJustBeforeLeavingIsKept() {
        val ctx = ApplicationProvider.getApplicationContext<Context>()
        benchFile(ctx).delete()
        var show by mutableStateOf(true)
        rule.setContent { if (show) BenchSection() }
        val first = rule.onAllNodes(hasSetTextAction())[0]
        first.performClick()
        first.performTextInput("kept note")
        // Leave at once, inside the 400 ms debounce, then come back.
        show = false
        rule.waitForIdle()
        show = true
        rule.waitForIdle()
        rule.onAllNodes(hasSetTextAction())[0].assertTextContains("kept note")
    }
}

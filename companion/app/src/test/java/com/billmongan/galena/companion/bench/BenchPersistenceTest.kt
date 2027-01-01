package com.billmongan.galena.companion.bench

import android.content.Context
import androidx.activity.ComponentActivity
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.test.assertTextContains
import androidx.compose.ui.test.hasSetTextAction
import androidx.compose.ui.test.junit4.createAndroidComposeRule
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performTextInput
import androidx.test.core.app.ApplicationProvider
import androidx.test.ext.junit.runners.AndroidJUnit4
import androidx.lifecycle.Lifecycle
import org.junit.Assert.assertEquals
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.annotation.Config

/**
 * The bench marks, notes and before/after readings are on disk before the screen leaves, so an app kill
 * at any moment cannot lose them, and they come back when the screen is composed again (rotation).
 */
@RunWith(AndroidJUnit4::class)
@Config(sdk = [34], qualifiers = "w411dp-h891dp-hdpi")
class BenchPersistenceTest {
    @get:Rule val rule = createAndroidComposeRule<ComponentActivity>()

    private val ctx get() = ApplicationProvider.getApplicationContext<Context>()

    /** Click the first mark button labelled [mark]; it belongs to the first card, BK01. */
    private fun markFirstCheck(mark: String) {
        val target = rule.onAllNodesWithText(mark)
        assert(target.fetchSemanticsNodes().isNotEmpty()) { "no $mark node" }
        target[0].performClick()
        rule.waitForIdle()
        val marked = rule.onAllNodesWithText("Marked $mark.").fetchSemanticsNodes()
        assert(marked.isNotEmpty()) { "the $mark button did not take" }
    }

    private fun typeFirstNote(text: String) {
        val field = rule.onAllNodes(hasSetTextAction())[0]
        field.performClick()
        field.performTextInput(text)
        rule.waitForIdle()
    }

    @Test
    fun aMarkIsOnDiskAsSoonAsItIsTapped() {
        benchFile(ctx).delete()
        rule.setContent { Column(Modifier.verticalScroll(rememberScrollState())) { BenchSection() } }
        markFirstCheck("PASS")
        assertEquals(BenchMark.PASS, BenchStore(benchFile(ctx)).rows()["BK01"]?.mark)
    }

    @Test
    fun aNoteIsOnDiskWhenTheScreenStops() {
        benchFile(ctx).delete()
        rule.mainClock.autoAdvance = false
        try {
            rule.setContent { Column(Modifier.verticalScroll(rememberScrollState())) { BenchSection() } }
            typeFirstNote("stop note")
            // Stop inside the 400 ms debounce: the screen writes the note at once.
            rule.activityRule.scenario.moveToState(Lifecycle.State.CREATED)
            assertEquals("stop note", BenchStore(benchFile(ctx)).rows()["BK01"]?.note)
        } finally {
            rule.mainClock.autoAdvance = true
        }
    }

    @Test
    fun savedMarksNotesAndTelemetryComeBackAfterTheScreenIsRecomposed() {
        benchFile(ctx).delete()
        val before = BenchTelemetry(100, 2000, 1, 1, 0, 0, 4000, 1, 0)
        val after = BenchTelemetry(200, 1900, 1, 1, 0, 0, 3900, 1, 1)
        BenchStore(benchFile(ctx)).save(listOf(BenchRow("BK01", BenchMark.PASS, "kept note", before, after)))
        var show by mutableStateOf(true)
        rule.setContent {
            Column(Modifier.verticalScroll(rememberScrollState())) { if (show) BenchSection() }
        }
        rule.onAllNodesWithText("Marked PASS.").fetchSemanticsNodes().let {
            assert(it.isNotEmpty()) { "the saved mark did not come back" }
        }
        rule.onAllNodesWithText("Before: uptime=100 s", substring = true).fetchSemanticsNodes().let {
            assert(it.isNotEmpty()) { "the saved before reading did not come back" }
        }
        // Rotation: the composition goes away and comes back, and the store is the only state left.
        show = false
        rule.waitForIdle()
        show = true
        rule.waitForIdle()
        rule.onAllNodesWithText("Marked PASS.").fetchSemanticsNodes().let {
            assert(it.isNotEmpty()) { "the mark did not survive the recomposition" }
        }
        rule.onAllNodesWithText("Before: uptime=100 s", substring = true).fetchSemanticsNodes().let {
            assert(it.isNotEmpty()) { "the before reading did not survive the recomposition" }
        }
        rule.onAllNodes(hasSetTextAction())[0].assertTextContains("kept note")
        // And the file still holds the same values.
        val row = BenchStore(benchFile(ctx)).rows()["BK01"]!!
        assertEquals(BenchMark.PASS, row.mark)
        assertEquals("kept note", row.note)
        assertEquals(before, row.before)
        assertEquals(after, row.after)
    }
}

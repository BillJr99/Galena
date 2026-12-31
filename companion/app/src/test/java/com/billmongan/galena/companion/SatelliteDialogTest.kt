package com.billmongan.galena.companion

import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.junit4.createComposeRule
import androidx.compose.ui.test.onAllNodesWithText
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollTo
import androidx.test.ext.junit.runners.AndroidJUnit4
import org.junit.Rule
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.annotation.Config

@RunWith(AndroidJUnit4::class)
@Config(sdk = [34], qualifiers = "h1000dp")
class SatelliteDialogTest {
    @get:Rule val rule = createComposeRule()

    @Test fun radioFixRequiresExplicitChoice() {
        rule.setContent { SatelliteDialog(40.25 to -75.5) {} }
        rule.onNodeWithText("40.25").assertDoesNotExist()
        rule.onNodeWithText("Use radio fix").performScrollTo().performClick()
        rule.onNodeWithText("40.25").assertExists()
        rule.onNodeWithText("-75.5").assertExists()
    }

    @Test fun filePickerAvailableWithoutRadio() {
        rule.setContent { SatelliteDialog(null) {} }
        rule.onNodeWithText("Use radio fix").assertDoesNotExist()
        rule.onNodeWithText("Choose TLE file").performScrollTo().assertIsDisplayed()
        rule.onNodeWithText("Predict").assertDoesNotExist()
    }

    @Test fun theSatelliteMenuSwitchesEntries() {
        val (first, second) = parseElements("$tle\nOther\n$pair")
        rule.setContent { SatelliteDialog(null, listOf(first, second)) {} }
        rule.onNodeWithText("Choose satellite (1 of 2)").performScrollTo().performClick()
        rule.onNodeWithText("Other").performClick()
        rule.onNodeWithText("Other").assertIsDisplayed()
        rule.onNodeWithText("Choose satellite (2 of 2)").assertIsDisplayed()
    }

    @Test fun aStaleElementWarnsWithThePhoneDate() {
        val orbit = parseElements(tle).single()
        rule.setContent { SatelliteDialog(null, listOf(orbit)) {} }
        rule.onNodeWithText("Elements are more than 14 days from the phone date (UTC ", substring = true)
            .performScrollTo().assertIsDisplayed()
    }

    @Test fun aDeepSpaceElementShowsTheError() {
        val geo = tle.replace("10.82419157413667", " 1.00270000413660")
        val line = geo.substringAfterLast('\n').take(68)
        val check = line.filter { it.isDigit() }.sumOf { it.digitToInt() } % 10
        val deep = geo.dropLast(1) + check
        rule.setContent { SatelliteDialog(null, load = { parseElements(deep) }) {} }
        rule.onNodeWithText("Choose TLE file").performScrollTo().performClick()
        rule.waitUntil(5_000L) {
            rule.onAllNodesWithText("Deep space", substring = true).fetchSemanticsNodes().isNotEmpty()
        }
        rule.onNodeWithText("Deep space", substring = true).assertIsDisplayed()
    }

    private companion object {
        const val tle = """Vanguard
1 00005U 58002B   00179.78495062  .00000023  00000-0  28098-4 0  4753
2 00005  34.2682 348.7242 1859667 331.7664  19.3264 10.82419157413667"""
        val pair = tle.substringAfter('\n')
    }
}

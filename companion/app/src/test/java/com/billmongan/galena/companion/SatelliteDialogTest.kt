package com.billmongan.galena.companion

import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.junit4.createComposeRule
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
}

package com.billmongan.galena.companion

import org.junit.Assert.assertEquals
import org.junit.Test

class RadioScreensTest {
    /** A refused or short answer already names its screen, and the line must not rename it. */
    @Test fun aRefusedReadKeepsItsOwnScreenName() {
        val e = RadioReadException("Status", "Status answer was 63 bytes, expected 64")
        assertEquals("Status answer was 63 bytes, expected 64", readoutFailure("Status", e))
    }

    /** A bad offset/length is a screen failure, so the screen that asked is named with it. */
    @Test fun aBadSettingsRangeNamesTheScreenThatAsked() {
        val e = IllegalArgumentException("that settings range is outside the block")
        assertEquals(
            "Settings block: that settings range is outside the block",
            readoutFailure("Settings block", e),
        )
    }

    /** A failure with no message of its own still says which screen failed. */
    @Test fun aFailureWithNoMessageIsNamedByItsScreen() {
        assertEquals("Zones: failed", readoutFailure("Zones", IllegalStateException()))
    }
}

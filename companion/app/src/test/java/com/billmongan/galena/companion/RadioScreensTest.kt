package com.billmongan.galena.companion

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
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

    /** The channel readout shows the record's group bit for a digital channel, and not for FM. */
    @Test fun aDigitalChannelShowsItsGroupFlagAndAnAnalogChannelDoesNot() {
        val bytes = ByteArray(4 + 40 * 3)
        bytes[0] = 3; bytes[1] = 0; bytes[2] = 0; bytes[3] = 3
        // record 0: DMR, wide and the group bit set; record 1: DMR without it; record 2: FM with it.
        bytes[4 + 26] = (1 or 2).toByte(); bytes[4 + 27] = 1
        bytes[4 + 40 + 26] = 1.toByte(); bytes[4 + 40 + 27] = 1
        bytes[4 + 80 + 26] = (1 or 2).toByte()
        val lines = channelLines(parseChannels(bytes))
        assertEquals(4, lines.size)
        assertTrue(lines[1], lines[1].endsWith("group call"))
        assertTrue(lines[2], lines[2].endsWith("private call"))
        assertFalse(lines[3], lines[3].contains("call"))
    }
}

package com.billmongan.galena.companion.update

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Test

/** Handing the checked file to Android's installer must never crash the app. */
class InstallerGuardTest {

    /** A phone where nothing answers the installer is a refusal, not a thrown exception. */
    @Test fun anInstallerThatDoesNotAnswerIsARefusal() {
        val refusal = runCatching { guarded { error("no activity handles the installer") } }.getOrNull()
        assertNotNull("a throwing installer was not turned into a refusal", refusal)
    }

    /** When the installer opens, there is nothing to report. */
    @Test fun anInstallerThatAnswersHasNothingToReport() {
        var opened = 0
        assertNull(guarded { opened++ })
        assertEquals(1, opened)
    }
}

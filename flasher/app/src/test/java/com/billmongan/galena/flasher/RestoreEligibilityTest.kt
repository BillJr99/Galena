package com.billmongan.galena.flasher

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class RestoreEligibilityTest {
    private val bytes = ByteArray(512) { (it % 251).toByte() }
    private fun record(deviceId: String = "") = BackupRecord(
        sha256 = FirmwareImage.sha256Hex(bytes),
        sizeBytes = bytes.size.toLong(),
        savedAtMs = 1_764_000_000_000L,
        deviceId = deviceId,
    )

    @Test fun readyWhenRereadMatchesRecordAndConsent() {
        assertTrue(checkRestore(record(), bytes, consent = true) is RestoreCheck.Ready)
    }

    @Test fun existingBackupWithoutARecordStillRestores() {
        // Backups saved before records existed have no sidecar; they must not be locked out.
        assertTrue(checkRestore(null, bytes, consent = true) is RestoreCheck.Ready)
    }

    @Test fun aBackupFromAnotherRadioRefuses() {
        val check = checkRestore(record(deviceId = "radio-a"), bytes, consent = true, deviceId = "radio-b")
        assertTrue(check is RestoreCheck.Refused)
        assertTrue((check as RestoreCheck.Refused).reason.contains("another radio", ignoreCase = true))
    }

    @Test fun aBackupWithNoRadioIdStillRestores() {
        assertTrue(checkRestore(record(), bytes, consent = true, deviceId = "radio-b") is RestoreCheck.Ready)
    }

    @Test fun missingBackupRefuses() {
        val check = checkRestore(record(), null, consent = true)
        assertTrue(check is RestoreCheck.Refused)
        assertTrue((check as RestoreCheck.Refused).reason.contains("No saved backup", ignoreCase = false))
    }

    @Test fun changedSizeRefuses() {
        val changed = bytes + byteArrayOf(1)
        val check = checkRestore(record(), changed, consent = true)
        assertTrue(check is RestoreCheck.Refused)
        assertTrue((check as RestoreCheck.Refused).reason.contains("size", ignoreCase = true))
    }

    @Test fun changedBytesRefuse() {
        val changed = bytes.copyOf().also { it[7] = (it[7] + 1).toByte() }
        val check = checkRestore(record(), changed, consent = true)
        assertTrue(check is RestoreCheck.Refused)
        assertTrue((check as RestoreCheck.Refused).reason.contains("changed", ignoreCase = true))
    }

    @Test fun missingConsentRefuses() {
        val check = checkRestore(record(), bytes, consent = false)
        assertTrue(check is RestoreCheck.Refused)
        assertTrue((check as RestoreCheck.Refused).reason.contains("consent", ignoreCase = true))
    }

    @Test fun invalidRecordRefuses() {
        val bad = BackupRecord("", -4L, 0L)
        assertTrue(checkRestore(bad, bytes, consent = true) is RestoreCheck.Refused)
    }

    @Test fun sidecarRoundTripPreservesTheRecord() {
        val record = record()
        assertEquals(record, parseSidecar(record.toSidecar()))
    }

    @Test fun sidecarRejectsUnknownKeysMissingKeysAndGarbage() {
        assertTrue(parseSidecar("sha256=00\nsizeBytes=8\nsavedAtMs=1\nradioLabel=X\n") == null)
        assertTrue(parseSidecar("sha256=00\nsizeBytes=8\n") == null)
        assertTrue(parseSidecar("not a sidecar") == null)
    }
}

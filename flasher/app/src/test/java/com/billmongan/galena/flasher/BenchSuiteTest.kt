package com.billmongan.galena.flasher

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

class BenchSuiteTest {
    private fun env(
        freeBytes: Long? = 100L * 1024 * 1024,
        backup: ByteArray? = null,
        record: BackupRecord? = null,
        consent: Boolean = false,
        simulatedFreeBytes: Long? = null,
    ) = BenchEnv(freeBytes, backup, record, consent, simulatedFreeBytes)

    @Test fun safeDiagnosticsListStorageBackupAndConsentWithNoBluetoothMention() {
        val lines = runSafeDiagnostics(env()).lines
        assertTrue(lines.any { it.contains("Storage", ignoreCase = true) })
        assertTrue(lines.any { it.contains("Backup", ignoreCase = true) })
        assertTrue(lines.any { it.contains("Consent", ignoreCase = true) })
        assertTrue("no Bluetooth update surface: $lines", lines.none { it.contains("Bluetooth", ignoreCase = true) })
    }

    @Test fun diagnosticsHeaderStatesAutomaticLocalOnly() {
        val lines = runSafeDiagnostics(env()).lines
        assertTrue("first line names the automatic scope: ${lines.firstOrNull()}", (lines.firstOrNull() ?: "").contains("automatic", ignoreCase = true))
    }

    @Test fun lowStorageIsReportedNotHidden() {
        val lines = runSafeDiagnostics(env(freeBytes = 7L)).lines
        assertTrue(lines.any { it.contains("Backup refused") })
        assertTrue("must report low storage: $lines", lines.any { it.contains("7 bytes", ignoreCase = false) })
    }

    @Test fun unknownStorageIsReported() {
        val lines = runSafeDiagnostics(env(freeBytes = null)).lines
        assertTrue(lines.any { it.contains("unknown", ignoreCase = true) })
    }

    @Test fun backupMismatchIsReported() {
        val bytes = ByteArray(64) { it.toByte() }
        val record = BackupRecord(FirmwareImage.sha256Hex(bytes), 64L, 1L)
        val changed = bytes.copyOf().also { it[3] = (it[3] + 1).toByte() }
        val lines = runSafeDiagnostics(env(backup = changed, record = record)).lines
        assertTrue("must report mismatch: $lines", lines.any { it.contains("changed", ignoreCase = true) })
    }

    @Test fun physicalChecksHaveStableIdsOperatorOnly() {
        assertEquals(listOf("P01", "P02", "P03", "P04", "P05"), physicalChecks.map { it.id })
        val text = physicalChecks.joinToString("\n") { it.title + "\n" + it.detail + "\n" + it.pass }
        assertTrue(text.contains("low storage", ignoreCase = true))
        assertTrue(text.contains("reconnect", ignoreCase = true))
        assertTrue(text.contains("interruption", ignoreCase = true))
        assertTrue(text.contains("back to stock", ignoreCase = true))
        assertTrue(text.contains("share", ignoreCase = true))
        assertTrue("operator only: $text", text.contains("operator only", ignoreCase = true))
        assertTrue(text.contains("cannot restore firmware", ignoreCase = true))
        assertTrue("spare radio, never daily: $text", text.contains("never a daily", ignoreCase = true))
        assertTrue("no deliberate filling: $text", !text.contains("fill the phone", ignoreCase = true))
        assertTrue("radio data, not full firmware: $text", !text.contains("full flash", ignoreCase = true) && !text.contains("full firmware", ignoreCase = true))
    }

    @Test fun manualMarksRideInTheRedactedShare() {
        val marks = mapOf("P01" to ManualMark.PASS, "P02" to ManualMark.FAIL, "P05" to ManualMark.SKIP)
        val shared = redactBenchShare(physicalShare(physicalChecks, marks) + "\nlow storage\n")
        assertTrue("P01 pass: $shared", shared.contains("P01") && shared.contains("PASS"))
        assertTrue("P02 fail: $shared", shared.contains("P02") && shared.contains("FAIL"))
        assertTrue("unmarked stays unrun: $shared", shared.contains("P03") && shared.contains("UNRUN"))
        assertTrue("P05 skip: $shared", shared.contains("P05") && shared.contains("SKIP"))
        assertTrue("pass criteria travel: $shared", shared.contains("Ready"))
    }

    @Test fun simulatedLowSpaceEvaluatesTheBudgetWithoutFilling() {
        val lines = runSafeDiagnostics(env(simulatedFreeBytes = 7L)).lines
        assertTrue("simulated shortfall: $lines", lines.any { it.contains("Simulated", ignoreCase = false) && it.contains("7 bytes", ignoreCase = false) })
    }

    @Test fun noDeliberateFillingAnywhereInBenchText() {
        val text = (physicalChecks.flatMap { listOf(it.title, it.detail, it.pass) } + runSafeDiagnostics(env()).lines).joinToString("\n")
        assertTrue("never direct filling a phone: $text", !text.contains("fill the phone", ignoreCase = true))
    }

    @Test fun shareRedactsAbsolutePathsButKeepsVersionsAndDigests() {
        val digest = "ab".repeat(32)
        val shared = redactBenchShare("backup at /data/user/0/com.example/files/dm32-backup.bin sha256=$digest version 9")
        assertTrue("must hide the path: $shared", !shared.contains("/data/user"))
        assertTrue("must keep the digest: $shared", shared.contains(digest))
        assertTrue("must keep the version: $shared", shared.contains("version 9"))
    }

    @Test fun shareRedactsHomeDirectories() {
        val shared = redactBenchShare("saved under /home/example/radio/backup.bin ok")
        assertTrue("must hide the home dir: $shared", !shared.contains("/home/example"))
    }
}

package com.billmongan.galena.flasher

/** Bench diagnosis environment: local reads only, never the radio. */
data class BenchEnv(
    val freeBytes: Long?,
    val backupBytes: ByteArray?,
    val record: BackupRecord?,
    val consent: Boolean,
    /** When set, the budget is evaluated against this simulated value instead of filling storage. */
    val simulatedFreeBytes: Long? = null,
)

/** Safe bench diagnostics: lines describing storage, backup and consent. */
data class BenchDiagnosis(val lines: List<String>)

/** Runs the safe diagnostics from local state. Reads nothing from the radio and sends nothing. */
fun runSafeDiagnostics(env: BenchEnv): BenchDiagnosis {
    val lines = ArrayList<String>()
    lines += "Galena bench automatic diagnostics (local only, no radio commands):"
    val free = env.freeBytes
    lines += if (free == null) {
        "Storage: free space is unknown; free up phone storage and rerun."
    } else {
        when (val check = storageCheck(free, defaultSpaceBudget())) {
            is StorageCheck.Ready -> "Storage: Ready. $free bytes free, ${check.requiredBytes} required."
            is StorageCheck.Refused -> "Storage: $free bytes free. Backup refused. ${check.reason}"
        }
    }
    env.simulatedFreeBytes?.let { simulated ->
        val verdict = storageCheck(simulated, defaultSpaceBudget())
        lines += if (verdict is StorageCheck.Ready) {
            "Simulated: $simulated bytes free is enough for a full backup."
        } else {
            "Simulated: $simulated bytes free refuses a full backup."
        }
    }
    val backup = env.backupBytes
    lines += when {
        backup == null -> "Backup: no saved backup yet."
        env.record == null -> "Backup: a backup is present but has no record; back up again to create one."
        backup.size.toLong() != env.record.sizeBytes -> "Backup: saved backup changed size since it was recorded."
        FirmwareImage.sha256Hex(backup) != env.record.sha256 -> "Backup: saved backup changed since it was recorded."
        else -> "Backup: saved backup rereads clean and matches its record."
    }
    lines += if (env.consent) "Consent: restore consent is currently given." else "Consent: restore consent is currently not given."
    return BenchDiagnosis(lines)
}

/** A hand-run bench check with a stable ID, steps and a clear pass criterion. */
data class PhysicalCheck(
    val id: String,
    val title: String,
    val detail: String,
    val pass: String,
)

/** Manual mark recorded per physical check. */
enum class ManualMark { UNRUN, PASS, FAIL, SKIP }

/**
 * Physical checks the bench lists, operator only: done by hand on a spare test radio over the
 * USB cable, never a daily-use radio and never by the app. There is no Bluetooth firmware update
 * path; ordinary Bluetooth use is untouched by this screen. Backups below are radio data only,
 * never full firmware: a settings or codeplug backup cannot restore firmware.
 */
val physicalChecks: List<PhysicalCheck> = listOf(
    PhysicalCheck(
        id = "P01",
        title = "Phone low storage (operator only)",
        detail = "Enter a simulated free-bytes value in the bench and confirm the report refuses a full backup; never fill a phone on purpose.",
        pass = "Pass when the simulated value below the budget reports refusal and the real value reports Ready.",
    ),
    PhysicalCheck(
        id = "P02",
        title = "Persisted backup after reconnect (operator only)",
        detail = "Back up radio data over the cable, force-stop the app, reopen it, reconnect the same radio and confirm the backup and its record are still there.",
        pass = "Pass when the bench reports that the saved data matches its record after reconnecting.",
    ),
    PhysicalCheck(
        id = "P03",
        title = "Interruption and restore (operator only, spare radio, never a daily)",
        detail = "Unplug the cable mid-backup on a spare test radio and confirm the app reports the failure without writing a record; restore the proven radio data backup afterwards.",
        pass = "Pass when the previous backup still verifies after the interruption and the restore completes.",
    ),
    PhysicalCheck(
        id = "P04",
        title = "Back to stock over cable (operator only, spare radio, never a daily)",
        detail = "Use the matching stock firmware and the same radio’s saved backup. Start the factory loader with PTT and SK1 at power-on, reinstall stock over USB, then restore radio data. A settings backup cannot restore firmware.",
        pass = "Pass when the radio boots stock with the expected channels and contacts, and calibration is unchanged.",
    ),
    PhysicalCheck(
        id = "P05",
        title = "Explicit redacted share (operator only)",
        detail = "Share the report only by tapping Share, and confirm paths are redacted while versions and digests stay readable.",
        pass = "Pass when the shared text has no absolute paths and keeps versions and digests.",
    ),
)

/** Renders the physical checks with their manual marks for the redacted share. */
fun physicalShare(checks: List<PhysicalCheck>, marks: Map<String, ManualMark>): String =
    checks.joinToString("\n") { check ->
        val mark = marks[check.id] ?: ManualMark.UNRUN
        "${check.id} $mark: ${check.title}. ${check.pass}"
    }

/** Redacts absolute paths and home directories from a shared report, keeping versions and digests. */
fun redactBenchShare(text: String): String {
    var out = text.replace(Regex("/home/[^/\\s]+[^\\s]*"), "[home]")
    out = out.replace(Regex("/[^\\s]*"), "[path]")
    return out
}

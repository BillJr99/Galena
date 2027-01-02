package com.billmongan.galena.companion.bench

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

/** The bench list against docs/BENCH-TESTS.md: a new section in the file must fail here until it has a check. */
class BenchChecksTest {

    /** docs/BENCH-TESTS.md, found by walking up from the test's working directory (the companion module). */
    private fun benchTestsFile(): File {
        var dir: File? = File(System.getProperty("user.dir") ?: ".")
        while (dir != null) {
            val candidate = File(dir, "docs/BENCH-TESTS.md")
            if (candidate.isFile) return candidate
            dir = dir.parentFile
        }
        throw AssertionError("docs/BENCH-TESTS.md not found above ${System.getProperty("user.dir")}")
    }

    /** The `## ` section headings of the bench file, in order. */
    private fun sections(): List<String> =
        benchTestsFile().readText().lines()
            .map { it.trim() }
            .filter { it.startsWith("## ") }
            .map { it.removePrefix("## ").trim() }

    @Test
    fun everySectionOfTheBenchFileHasExactlyOneCheck() {
        val fileSections = sections()
        assertTrue("docs/BENCH-TESTS.md has no ## sections", fileSections.isNotEmpty())
        assertEquals("a section of docs/BENCH-TESTS.md has no check, or a check has no section",
            fileSections, benchChecks.map { it.section })
        assertEquals(fileSections.toSet(), benchChecks.map { it.section }.toSet())
    }

    @Test
    fun theThreeBackupChecksComeFirstAndAreNotSections() {
        assertEquals(listOf("BK01", "BK02", "BK03"), backupChecks.map { it.id })
        assertTrue(backupChecks.all { it.section == null })
        assertEquals(backupChecks, allChecks.take(3))
    }

    @Test
    fun everyCheckHasStepsAndAPass() {
        assertTrue(allChecks.all { it.steps.isNotBlank() && it.pass.isNotBlank() })
        assertTrue(allChecks.all { it.id.isNotBlank() && it.title.isNotBlank() })
    }

    @Test
    fun onlyTheTransmitSectionsAreMarkedAsTransmit() {
        assertEquals(listOf("G01", "G10", "G11", "G15", "G16", "G17", "G20", "G23", "G25", "G27", "G30", "G31", "G32", "G39", "G34", "G35", "G33", "G44", "G47"), benchChecks.filter { it.needsTx }.map { it.id })
        val titles = benchChecks.filter { it.needsTx }.joinToString("\n") { it.title }
        for (topic in listOf("Louder digital voice", "transmission that is refused", "Beacon retry", "band plan note", "channel editor rows", "Per-mode transmit fields", "voice codec module", "TX NAC and RAN on the air")) {
            assertTrue("a transmit check is missing: $topic", titles.contains(topic))
        }
        assertFalse(backupChecks.any { it.needsTx })
    }

    /** docs/BENCH-EVENING.md, found by walking up from the test's working directory (the companion module). */
    private fun benchEveningFile(): File {
        var dir: File? = File(System.getProperty("user.dir") ?: ".")
        while (dir != null) {
            val candidate = File(dir, "docs/BENCH-EVENING.md")
            if (candidate.isFile) return candidate
            dir = dir.parentFile
        }
        throw AssertionError("docs/BENCH-EVENING.md not found above ${System.getProperty("user.dir")}")
    }

    /** The one-evening order names every card by id, so a new check cannot be left out of it. */
    @Test
    fun theEveningListCoversEveryCheckById() {
        val ids = Regex("\\b(BK\\d{2}|G\\d{2})\\b")
            .findAll(benchEveningFile().readText())
            .map { it.value }
            .toList()
        assertTrue("docs/BENCH-EVENING.md names no check ids", ids.isNotEmpty())
        val known = allChecks.map { it.id }.toSet()
        assertEquals(
            "docs/BENCH-EVENING.md names a check that does not exist",
            emptyList<String>(),
            ids.filterNot { it in known },
        )
        assertEquals(
            "a check has no step in docs/BENCH-EVENING.md",
            emptyList<String>(),
            known.filterNot { ids.contains(it) },
        )
    }

    @Test
    fun theMarksAreTheFourTheBenchUses() {
        assertEquals(listOf("UNRUN", "PASS", "FAIL", "SKIP"), BenchMark.entries.map { it.word })
    }

    @Test
    fun theBackupChecksNameTheRadioBackupAndTheRestoreSteps() {
        val text = backupChecks.joinToString("\n") { it.title + " " + it.steps + " " + it.pass }
        for (topic in listOf("Full backup", "Backup verified", "Restore steps")) {
            assertTrue("a backup check is missing: $topic", text.contains(topic))
        }
        assertNull(backupChecks.first().section)
    }

    @Test
    fun theVoiceTableCheckCoversListeningNotJustTheLoader() {
        val g41 = benchChecks.first { it.id == "G41" }
        val text = g41.steps + " " + g41.pass
        for (topic in listOf("clear", "encrypted", "silence", "Remove")) {
            assertTrue("G41 does not cover: $topic", text.contains(topic))
        }
    }
}

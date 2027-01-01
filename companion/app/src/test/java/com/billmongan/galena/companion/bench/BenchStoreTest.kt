package com.billmongan.galena.companion.bench

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder

/** The bench marks, notes and telemetry survive a restart: a saved file is read back whole. */
class BenchStoreTest {
    @get:Rule val folder = TemporaryFolder()

    private val telemetry = BenchTelemetry(3721, 1480, 2, 1, 0, 0, 4180, 0x01, 0)

    @Test
    fun rowsRoundTripThroughTheFile() {
        val file = folder.newFile("galena-bench.json")
        BenchStore(file).save(listOf(BenchRow("G01", BenchMark.PASS, "ok", telemetry, null)))
        val reloaded = BenchStore(file).rows()
        assertEquals(BenchMark.PASS, reloaded["G01"]?.mark)
        assertEquals("ok", reloaded["G01"]?.note)
        assertEquals(telemetry, reloaded["G01"]?.before)
        assertNull(reloaded["G01"]?.after)
    }

    @Test
    fun theLastFirmwareReadRoundTripsWithTheRows() {
        val file = folder.newFile("galena-bench.json")
        BenchStore(file).save(listOf(BenchRow("G01", BenchMark.PASS, "ok", null, null, "9.9")))
        assertEquals("9.9", BenchStore(file).firmware())
    }

    @Test
    fun firmwareIsUnknownWhenItWasNeverRead() {
        val file = folder.newFile("galena-bench.json")
        BenchStore(file).save(listOf(BenchRow("G01", BenchMark.PASS, "ok", null, null)))
        assertEquals("unknown", BenchStore(file).firmware())
    }

    @Test
    fun aCheckWithNoSavedRowIsAbsentAndAnUnknownMarkReadsAsUnrun() {
        val file = folder.newFile("galena-bench.json")
        file.writeText("[{\"id\":\"G02\",\"mark\":\"NOT_A_MARK\",\"note\":\"x\"}]")
        val rows = BenchStore(file).rows()
        assertEquals(BenchMark.UNRUN, rows["G02"]?.mark)
        assertNull(rows["G01"])
    }

    @Test
    fun aMissingTelemetryFieldReadsAsUnknownNotNullZero() {
        val file = folder.newFile("galena-bench.json")
        file.writeText("[{\"id\":\"G01\",\"mark\":\"PASS\",\"note\":\"n\",\"before\":{\"uptimeS\":5}}]")
        val before = BenchStore(file).rows()["G01"]?.before!!
        assertEquals(5, before.uptimeS)
        assertNull(before.stackFree)
        assertNull(before.resets)
        assertNull(before.crcBad)
    }

    @Test
    fun savingAgainReplacesTheRows() {
        val file = folder.newFile("galena-bench.json")
        val store = BenchStore(file)
        store.save(listOf(BenchRow("G01", BenchMark.PASS, "first", null, null)))
        store.save(listOf(BenchRow("G02", BenchMark.FAIL, "second", null, null)))
        val rows = BenchStore(file).rows()
        assertNull(rows["G01"])
        assertEquals("second", rows["G02"]?.note)
    }
}

package com.billmongan.galena.companion.bench

import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test

/** The bench report: the text the user reads whole, and the JSON a workbench or the web page reads. */
class BenchReportTest {

    private val g01 = benchChecks.first { it.id == "G01" }

    private val rows = listOf(
        BenchReportRow(backupChecks[0], BenchMark.PASS, "saved", null, null, emptyList()),
        BenchReportRow(
            g01,
            BenchMark.FAIL,
            "too loud",
            BenchTelemetry(3721, 1480, 2, 1, 0, 0, 4180, 0x01, 0),
            BenchTelemetry(3731, 1400, 2, 1, 0, 0, 4100, 0x01, 1),
            listOf("Uptime +10 s.", "Stack low water -80 B.", "Battery -80 mV.", "Bad-CRC digital frames +1."),
        ),
    )

    private val header = BenchReportHeader("1.2.3", "0.4.0", "2027-01-01T10:00:00Z")

    @Test
    fun textNamesTheFirmwareTheCountsAndEveryCheck() {
        val t = benchReportText("1.2.3", rows)
        val lines = t.trim().lines()
        assertEquals("GALENA BENCH REPORT", lines[0])
        assertEquals("firmware=1.2.3", lines[1])
        assertEquals("pass=1 fail=1 skip=0 unrun=0", lines[2])
        assertTrue(t.contains("BK01 PASS: Full backup from this radio"))
        assertTrue(t.contains("G01 FAIL TX: Louder digital voice transmit"))
        assertTrue(t.contains("note: saved"))
        assertTrue(t.contains("note: too loud"))
        assertTrue(t.contains("Uptime +10 s."))
        assertTrue(t.contains("before: uptime=3721 s"))
        assertTrue(t.contains("after: uptime=3731 s"))
    }

    @Test
    fun jsonCarriesTheFormatVersionAppVersionAndTime() {
        val o = JSONObject(benchReportJson(header, rows))
        assertEquals("galena-bench", o.getString("format"))
        assertEquals(1, o.getInt("version"))
        assertEquals("0.4.0", o.getString("appVersion"))
        assertEquals("2027-01-01T10:00:00Z", o.getString("time"))
        assertEquals("1.2.3", o.getString("firmware"))
    }

    @Test
    fun jsonSaysUnknownForAMissingHeaderField() {
        val o = JSONObject(benchReportJson(BenchReportHeader("", "", ""), rows))
        assertEquals("unknown", o.getString("firmware"))
        assertEquals("unknown", o.getString("appVersion"))
        assertEquals("unknown", o.getString("time"))
    }

    @Test
    fun jsonCarriesTheMarksTheNotesAndTheTelemetry() {
        val o = JSONObject(benchReportJson(header, rows))
        assertEquals(1, o.getInt("pass"))
        assertEquals(1, o.getInt("fail"))
        assertEquals(0, o.getInt("skip"))
        assertEquals(0, o.getInt("unrun"))
        val checks = o.getJSONArray("checks")
        assertEquals(2, checks.length())
        assertEquals("BK01", checks.getJSONObject(0).getString("id"))
        assertEquals("PASS", checks.getJSONObject(0).getString("mark"))
        assertEquals("saved", checks.getJSONObject(0).getString("note"))
        val g01 = checks.getJSONObject(1)
        assertEquals("G01", g01.getString("id"))
        assertEquals("FAIL", g01.getString("mark"))
        assertTrue(g01.getBoolean("needsTx"))
        assertEquals(3721, g01.getJSONObject("before").getInt("uptimeS"))
        assertEquals(3731, g01.getJSONObject("after").getInt("uptimeS"))
        assertEquals("Uptime +10 s.", g01.getJSONArray("diff").getString(0))
    }

    @Test
    fun jsonSaysUnknownForAMissingTelemetryFieldRatherThanZero() {
        val partial = rows[1].copy(before = BenchTelemetry(null, 1480, 2, 1, 0, 0, 4180, 0x01, 0))
        val o = JSONObject(benchReportJson(header, listOf(rows[0], partial)))
        val before = o.getJSONArray("checks").getJSONObject(1).getJSONObject("before")
        assertEquals("unknown", before.getString("uptimeS"))
        assertEquals(1480, before.getInt("stackFree"))
    }

    @Test
    fun jsonLeaksNoRadioSerialContactOrChannelName() {
        val text = benchReportJson(header, rows)
        assertTrue(text.contains("BK01"))
        assertTrue(text.contains("G01"))
        listOf("serial", "callsign", "contact", "channel").forEach { forbidden ->
            assertTrue("$forbidden must not appear", !text.contains(forbidden, ignoreCase = true))
        }
    }

    @Test
    fun theFileNameIsTimestamped() {
        assertTrue(benchReportFileName("json").matches(Regex("galena-bench-\\d{8}-\\d{4}\\.json")))
        assertTrue(benchReportFileName("txt").matches(Regex("galena-bench-\\d{8}-\\d{4}\\.txt")))
    }
}

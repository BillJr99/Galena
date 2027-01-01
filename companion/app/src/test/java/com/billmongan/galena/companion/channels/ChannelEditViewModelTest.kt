package com.billmongan.galena.companion.channels

import org.json.JSONArray
import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * The editor's promises, which are about files rather than rules: opening never writes, an edit is applied all at
 * once or not at all, a save needs a clean file, and a copy that changed since it was opened cannot replace it. The
 * channel and CHIRP rules themselves are covered by [ChannelVectorsTest].
 */
class ChannelEditViewModelTest {

    private fun channel(id: String, name: String, rxHz: Long = 146_520_000L, txHz: Any? = JSONObject.NULL): JSONObject =
        JSONObject()
            .put("id", id).put("name", name).put("rxHz", rxHz).put("txHz", txHz)
            .put("mode", "FM").put("rxTone", JSONObject.NULL).put("txTone", JSONObject.NULL)
            .put("power", "high").put("scan", true).put("squelch", 1)
            .put("digital", JSONObject.NULL).put("extra", JSONObject.NULL)

    private fun file(channels: List<JSONObject>, zones: JSONArray = JSONArray()): JSONObject =
        JSONObject().put("format", "radio-channels").put("version", 1).put("zones", zones).put("channels", JSONArray(channels))

    private class FakeTarget(startModified: Long) : SaveTarget {
        var modified = startModified
        var text: String? = null
        var writes = 0
        var touch = false
        override fun lastModified(): Long = modified
        override fun write(text: String) {
            this.text = text
            writes++
            if (touch) modified++
        }
    }

    @Test
    fun openingAFileNeverWrites() {
        val target = FakeTarget(0)
        val vm = ChannelEditViewModel(Limits.DM32)
        val problems = vm.open(file(listOf(channel("c1", "Home"))).toString())
        assertTrue(problems.isEmpty())
        assertEquals(0, target.writes)
        assertNull(target.text)
    }

    @Test(expected = IllegalArgumentException::class)
    fun aBadVersionIsRefused() {
        val f = file(listOf(channel("c1", "Home"))).put("version", 2)
        ChannelEditViewModel(Limits.DM32).open(f.toString())
    }

    @Test(expected = IllegalArgumentException::class)
    fun aBadModeIsRefused() {
        val c = channel("c1", "Home").put("mode", "ZZ")
        ChannelEditViewModel(Limits.DM32).open(file(listOf(c)).toString())
    }

    @Test
    fun removingAChannelDropsItFromItsZones() {
        val zones = JSONArray().put(JSONObject().put("name", "Home").put("members", JSONArray().put("c1").put("c2")))
        val vm = ChannelEditViewModel(Limits.DM32)
        vm.open(file(listOf(channel("c1", "One"), channel("c2", "Two")), zones).toString())
        vm.removeChannel("c1")
        assertEquals(listOf("c2"), vm.channels().map { it.optString("id") })
        assertEquals(listOf("c2"), vm.zones().first().second)
    }

    @Test
    fun aFileWithProblemsCannotBeSaved() {
        // Seventeen characters passes the format's own limit of twenty, but the DM-32 holds fourteen.
        val vm = ChannelEditViewModel(Limits.DM32)
        val problems = vm.open(file(listOf(channel("c1", "A very long name!"))).toString())
        assertTrue(problems.any { it.field == "name" })
        val target = FakeTarget(0)
        val result = vm.save(target)
        assertTrue(result is SaveResult.Refused)
        assertEquals(0, target.writes)
        assertNull(target.text)
    }

    @Test
    fun anOlderFileCannotReplaceANewerOne() {
        val vm = ChannelEditViewModel(Limits.DM32)
        vm.open(file(listOf(channel("c1", "Home"))).toString(), storedModified = 100)
        val target = FakeTarget(150)
        val result = vm.save(target)
        assertTrue(result is SaveResult.Refused)
        assertNull(target.text)
    }

    @Test
    fun aTargetThatReportsAnEarlierTimeIsRefusedToo() {
        val vm = ChannelEditViewModel(Limits.DM32)
        vm.open(file(listOf(channel("c1", "Home"))).toString(), storedModified = 100)
        val result = vm.save(FakeTarget(90))
        assertTrue(result is SaveResult.Refused)
    }

    @Test
    fun twoSavesInARowWork() {
        val vm = ChannelEditViewModel(Limits.DM32)
        vm.open(file(listOf(channel("c1", "Home"))).toString(), storedModified = 100)
        val target = FakeTarget(100)
        target.touch = true
        assertEquals(SaveResult.Saved, vm.save(target))
        assertEquals(SaveResult.Saved, vm.save(target))
        assertEquals(2, target.writes)
    }

    @Test
    fun saveAsDoesNotCheckTheTargetTime() {
        val vm = ChannelEditViewModel(Limits.DM32)
        vm.open(file(listOf(channel("c1", "Home"))).toString(), storedModified = 100)
        val target = FakeTarget(500)
        assertEquals(SaveResult.Saved, vm.saveAs(target))
        assertEquals(ChannelFile.serialize(vm.file!!), target.text)
    }

    @Test
    fun aCleanSaveWritesTheWholeFile() {
        val vm = ChannelEditViewModel(Limits.DM32)
        val opened = file(listOf(channel("c1", "Home")))
        vm.open(opened.toString(), storedModified = 100)
        val target = FakeTarget(100)
        assertEquals(SaveResult.Saved, vm.save(target))
        assertEquals(ChannelFile.serialize(vm.file!!), target.text)
    }

    @Test
    fun anEditIsAppliedAllAtOnceOrNotAtAll() {
        val vm = ChannelEditViewModel(Limits.DM32)
        vm.open(file(listOf(channel("c1", "Home"))).toString())
        val message = try {
            vm.edit("c1") {
                it.put("name", "New name")
                it.put("rxHz", -5)
            }
            error("the edit should have been refused")
        } catch (e: IllegalArgumentException) {
            e.message
        }
        assertTrue("wanted a problem, got $message", message!!.contains("rxHz"))
        val after = vm.channels()[0]
        assertEquals("Home", after.optString("name"))
        assertEquals(146_520_000L, after.optLong("rxHz"))
        assertTrue(vm.problems.none { it.channel == "c1" })
    }

    @Test
    fun anEditThatBreaksALimitIsNotApplied() {
        val vm = ChannelEditViewModel(Limits.DM32)
        vm.open(file(listOf(channel("c1", "Home"))).toString())
        val message = try {
            vm.edit("c1") { it.put("name", "A name far too wide") }
            error("the edit should have been refused")
        } catch (e: IllegalArgumentException) {
            e.message
        }
        assertTrue("wanted a name problem, got $message", message!!.contains("name"))
        assertEquals("Home", vm.channels()[0].optString("name"))
    }

    @Test
    fun oneEditCanChangeSeveralFields() {
        val vm = ChannelEditViewModel(Limits.DM32)
        vm.open(file(listOf(channel("c1", "Home", txHz = JSONObject.NULL))).toString())
        vm.edit("c1") {
            it.put("name", "New name")
            it.put("rxHz", hertz("145.123456")!!)
            it.put("txHz", JSONObject.NULL)
            it.put("mode", "NFM")
            it.put("power", "low")
        }
        val after = vm.channels()[0]
        assertEquals("New name", after.optString("name"))
        assertEquals(145_123_456L, after.optLong("rxHz"))
        assertEquals("NFM", after.optString("mode"))
        assertEquals("low", after.optString("power"))
        assertTrue(vm.problems.none { it.channel == "c1" })
    }

    @Test
    fun anUnchangedFrequencyKeepsEveryHertz() {
        val vm = ChannelEditViewModel(Limits.DM32)
        vm.open(file(listOf(channel("c1", "Home", rxHz = 145_123_456L, txHz = 446_006_250L))).toString())
        vm.rename("c1", "Renamed")
        assertEquals(145_123_456L, vm.channels()[0].optLong("rxHz"))
        assertEquals(446_006_250L, vm.channels()[0].optLong("txHz"))
        assertEquals("145.123456", ChannelFile.mhz(145_123_456L))
        assertEquals("446.00625", ChannelFile.mhz(446_006_250L))
        assertEquals("146.52", ChannelFile.mhz(146_520_000L))
    }

    @Test
    fun mhzPrintsExactHertz() {
        assertEquals("145.123456", ChannelFile.mhz(145_123_456L))
        assertEquals("446.00625", ChannelFile.mhz(446_006_250L))
        assertEquals("146.52", ChannelFile.mhz(146_520_000L))
        assertEquals("7", ChannelFile.mhz(7_000_000L))
    }

    @Test
    fun aNameThatFitsTheCharactersButNotTheBytesIsRefused() {
        // Fourteen characters, sixteen UTF-8 bytes: the DM-32 field holds bytes.
        val vm = ChannelEditViewModel(Limits.DM32)
        val problems = vm.open(file(listOf(channel("c1", "Café Zürich 12"))).toString())
        val name = problems.firstOrNull { it.field == "name" }
        assertTrue("wanted a byte problem, got $problems", name != null && name.message.contains("bytes"))
    }

    @Test
    fun aTransmitOutsideTheBandsIsShownAndTheFileIsNotChanged() {
        val vm = ChannelEditViewModel(Limits.DM32)
        vm.open(file(listOf(channel("c1", "Home", txHz = 100_000_000L))).toString())
        val notice = vm.txNotices().firstOrNull { it.first == "c1" }
        assertTrue("wanted a transmit notice, got ${vm.txNotices()}", notice != null)
        assertTrue(notice!!.second.contains("transmit is off"))
        val target = FakeTarget(0)
        assertEquals(SaveResult.Saved, vm.save(target))
        assertEquals(100_000_000L, vm.channels()[0].optLong("txHz"))
    }

    @Test
    fun chirpLossesAreReportedBeforeSaving() {
        val digital = channel("c1", "Home").put(
            "digital",
            JSONObject().put("id", 1),
        )
        val zones = JSONArray().put(JSONObject().put("name", "Home").put("members", JSONArray().put("c1")))
        val vm = ChannelEditViewModel(Limits.DM32)
        vm.open(file(listOf(digital), zones).toString())
        assertEquals(listOf("zones", "digital fields"), vm.chirpLosses())
    }

    @Test
    fun openingABadFileLeavesTheLastGoodOneLoaded() {
        val vm = ChannelEditViewModel(Limits.DM32)
        vm.open(file(listOf(channel("c1", "Home"))).toString())
        try {
            vm.open("Location,Name,Frequency\n1,Bad,soon\n")
            error("the bad file should have been refused")
        } catch (e: IllegalArgumentException) {
            // expected
        }
        assertEquals(listOf("c1"), vm.channels().map { it.optString("id") })
        assertEquals(FileFormat.CHANNELS, vm.format)
    }

    @Test
    fun aBadFrequencyMessageNamesMHz() {
        val vm = ChannelEditViewModel(Limits.DM32)
        vm.open(file(listOf(channel("c1", "Home"))).toString())
        val message = try {
            vm.setFrequency("c1", "soon", null)
            error("the frequency should have been refused")
        } catch (e: IllegalArgumentException) {
            e.message
        }
        assertTrue("wanted MHz in the message, got $message", message!!.contains("MHz"))
    }

    @Test
    fun chirpOpensAndSavesAsChirp() {
        val csv = "Location,Name,Frequency,Duplex,Offset,Tone,rToneFreq,cToneFreq,DtcsCode,DtcsPolarity," +
            "RxDtcsCode,CrossMode,Mode,TStep,Skip,Power,Comment,URCALL,RPT1CALL,RPT2CALL,DVCODE\r\n" +
            "1,Home,146.520000,,,,88.5,88.5,023,NN,,,FM,5.00,,50W,,,,,\r\n"
        val vm = ChannelEditViewModel(Limits.DM32)
        assertTrue(vm.open(csv).isEmpty())
        assertEquals(FileFormat.CHIRP, vm.format)
        val target = FakeTarget(0)
        assertEquals(SaveResult.Saved, vm.save(target))
        val again = ChannelEditViewModel(Limits.DM32)
        assertTrue(again.open(target.text!!).isEmpty())
        assertEquals(vm.channels().size, again.channels().size)
        val a = vm.channels()[0]
        val b = again.channels()[0]
        assertEquals(a.optString("name"), b.optString("name"))
        assertEquals(a.optLong("rxHz"), b.optLong("rxHz"))
        assertEquals(a.optString("mode"), b.optString("mode"))
    }

    @Test
    fun settingTheGroupFlagKeepsEveryOtherField() {
        val c = channel("c1", "Home").put("mode", "DMR")
            .put("digital", JSONObject().put("colorCode", 4).put("slot", 2).put("talkGroup", 9))
        val vm = ChannelEditViewModel(Limits.DM32)
        vm.open(file(listOf(c)).toString())
        vm.setDigitalGroup("c1", true)
        val out = vm.channels()[0]
        val d = out.getJSONObject("digital")
        assertEquals(true, d.get("group"))
        assertEquals(4, d.get("colorCode"))
        assertEquals(2, d.get("slot"))
        assertEquals(9, d.get("talkGroup"))
        assertEquals("Home", out.optString("name"))
        assertEquals("DMR", out.optString("mode"))
        assertEquals("high", out.optString("power"))
        assertTrue(out.optBoolean("scan"))
    }

    @Test
    fun numericOneIsLeftAloneWhenItAlreadyReadsTrue() {
        val c = channel("c1", "Home").put("mode", "DMR")
            .put("digital", JSONObject().put("colorCode", 5).put("slot", 1).put("talkGroup", 7).put("group", 1))
        val vm = ChannelEditViewModel(Limits.DM32)
        vm.open(file(listOf(c)).toString())
        vm.setDigitalGroup("c1", true)
        val d = vm.channels()[0].getJSONObject("digital")
        assertEquals(1, d.getInt("group"))
        assertEquals(5, d.get("colorCode"))
        assertEquals(1, d.get("slot"))
        assertEquals(7, d.get("talkGroup"))
    }

    @Test
    fun clearingAnAbsentFlagLeavesItAbsent() {
        val c = channel("c1", "Home").put("mode", "DMR")
            .put("digital", JSONObject().put("colorCode", 6).put("slot", 1).put("talkGroup", 8))
        val vm = ChannelEditViewModel(Limits.DM32)
        vm.open(file(listOf(c)).toString())
        vm.setDigitalGroup("c1", false)
        val d = vm.channels()[0].getJSONObject("digital")
        assertFalse(d.has("group"))
        assertEquals(6, d.get("colorCode"))
        assertEquals(8, d.get("talkGroup"))
    }

    @Test
    fun clearingATrueFlagWritesFalseAndKeepsItsFields() {
        val c = channel("c1", "Home").put("mode", "DMR")
            .put("digital", JSONObject().put("colorCode", 7).put("slot", 2).put("talkGroup", 10).put("group", true))
        val vm = ChannelEditViewModel(Limits.DM32)
        vm.open(file(listOf(c)).toString())
        vm.setDigitalGroup("c1", false)
        val d = vm.channels()[0].getJSONObject("digital")
        assertEquals(false, d.getBoolean("group"))
        assertEquals(7, d.get("colorCode"))
        assertEquals(2, d.get("slot"))
        assertEquals(10, d.get("talkGroup"))
    }

    /** A request that already matches the flag is a no-op: it leaves the file clean, so the screen does not
     *  ask about unsaved edits that were never made. */
    @Test
    fun aNoOpGroupRequestLeavesTheFileClean() {
        val c = channel("c1", "Home").put("mode", "DMR")
            .put("digital", JSONObject().put("colorCode", 4).put("slot", 1).put("talkGroup", 7).put("group", 1))
        val vm = ChannelEditViewModel(Limits.DM32)
        vm.open(file(listOf(c)).toString())
        vm.setDigitalGroup("c1", true)
        assertFalse("a request that changes nothing must not mark the file dirty", vm.dirty)
        val absent = channel("c2", "Other").put("mode", "DMR")
            .put("digital", JSONObject().put("colorCode", 5).put("slot", 1).put("talkGroup", 8))
        val vm2 = ChannelEditViewModel(Limits.DM32)
        vm2.open(file(listOf(absent)).toString())
        vm2.setDigitalGroup("c2", false)
        assertFalse(vm2.dirty)
        assertFalse(vm2.channels()[0].getJSONObject("digital").has("group"))
    }
}

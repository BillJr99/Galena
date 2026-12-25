package com.billmongan.galena.companion.channels

import org.json.JSONArray
import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

/**
 * The editor's promises, which are about files rather than rules: opening never writes, an edit is checked at once,
 * a save needs a clean file, and an older copy cannot replace a newer one. The channel and CHIRP rules themselves
 * are covered by [ChannelVectorsTest].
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
        override fun lastModified(): Long = modified
        override fun write(text: String) {
            this.text = text
            writes++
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
        assertEquals(emptyList<String>(), vm.zones().first().second)
    }

    @Test
    fun saveRefusesAnUncheckedFile() {
        val vm = ChannelEditViewModel(Limits.DM32)
        vm.open(file(listOf(channel("c1", "Home")), JSONArray()).toString())
        vm.rename("c1", "")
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
    fun aCleanSaveWritesTheWholeFile() {
        val vm = ChannelEditViewModel(Limits.DM32)
        val opened = file(listOf(channel("c1", "Home")))
        vm.open(opened.toString(), storedModified = 100)
        val target = FakeTarget(100)
        assertEquals(SaveResult.Saved, vm.save(target))
        assertEquals(ChannelFile.serialize(opened), target.text)
    }

    @Test
    fun everyEditIsCheckedAtOnce() {
        val vm = ChannelEditViewModel(Limits.DM32)
        vm.open(file(listOf(channel("c1", "Home"))).toString())
        vm.rename("c1", "")
        assertTrue(vm.problems.any { it.field == "name" })
        vm.rename("c1", "Back")
        assertTrue(vm.problems.none { it.field == "name" })
    }

    @Test
    fun chirpOpensAndSavesAsChirp() {
        val csv = "Location,Name,Frequency,Duplex,Offset,Tone,rToneFreq,cToneFreq,DtcsCode,DtcsPolarity," +
            "RxDtcsCode,CrossMode,Mode,TStep,Skip,Power,Comment,URCALL,RPT1CALL,RPT2CALL,DVCODE\r\n" +
            "1,Home,146.520000,,,,,88.5,88.5,023,NN,,,,FM,5.00,,50W,,,,,\r\n"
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
}

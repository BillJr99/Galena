package com.billmongan.galena.companion.net

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

/**
 * The shared storage the net uses: an unreadable file is copied aside and saving refuses until the copy
 * exists, one lock guards every change, and the saved bytes are written to a temp file then renamed.
 */
class NetStoreFileTest {

    private fun tmp(name: String) = File.createTempFile(name, ".json").apply { deleteOnExit() }

    @Test fun aDamagedFileIsCopiedAsideNumberedAndSavingRefusesUntilTheCopyExists() {
        tmp("net-folder").delete()
        val dir = File(tmp("net-folder").parentFile, "net-" + System.nanoTime())
        dir.mkdirs()
        val f = File(dir, "net.json")
        f.writeText("{not json")

        val store = NetStore(f)
        assertNotNull(store.damaged)
        val copy = store.damagedCopy!!
        assertTrue("a numbered copy: ${copy.name}", copy.name.endsWith(".1.bak"))
        assertEquals("the original is left alone", "{not json", f.readText())
        assertTrue("no copy is expected while it is there", !store.needsDamagedCopy)

        // Remove the store's own copy; the names are then all still free, so a save may make a fresh one.
        copy.delete()
        assertTrue("the copy is gone", store.needsDamagedCopy)
        assertEquals("the damaged bytes are untouched", "{not json", f.readText())
    }

    /** With every numbered name taken, no copy can be made at all and a save refuses. */
    @Test fun aSaveRefusesWhenNoCopyNameIsFree() {
        tmp("net-nocopy").delete()
        val dir = File(tmp("net-nocopy").parentFile, "net-nocopy-" + System.nanoTime())
        dir.mkdirs()
        val f = File(dir, "net.json")
        (1..99).forEach { File(dir, f.name + ".$it.bak").writeText("taken") }
        f.writeText("{not json")

        val store = NetStore(f)
        assertNull("no copy could be made", store.damagedCopy)
        assertTrue("a save is refused", store.saveFails())
        assertEquals("the damaged bytes are untouched", "{not json", f.readText())
    }

    @Test fun aSaveMakesTheCopyAgainWhenThereIsRoom() {
        tmp("net-room").delete()
        val dir = File(tmp("net-room").parentFile, "net-room-" + System.nanoTime())
        dir.mkdirs()
        val f = File(dir, "net.json")
        // Every numbered name is taken before anything reads the file, so no copy can be made.
        (1..99).forEach { File(dir, f.name + ".$it.bak").writeText("taken") }
        f.writeText("{not json")
        val store = NetStore(f)
        assertNull("no copy could be made", store.damagedCopy)
        assertTrue("no copy to start", store.needsDamagedCopy)
        File(dir, f.name + ".1.bak").delete()
        store.checkIn(NetCheckIn(call = "N0AAA"))
        assertEquals(listOf("N0AAA"), NetStore(f).checkIns.map { it.call })
    }

    @Test fun aFileWrittenThenReadBackHasTheSameContent() {
        val f = tmp("roundtrip")
        val store = NetStore(f, Net(name = "Club net", frequency = "146.52", startedUtc = "2026-12-26 19:00"))
        store.checkIn(NetCheckIn(call = "N0AAA", location = "Home"))
        val again = NetStore(f)
        assertEquals(listOf("N0AAA"), again.checkIns.map { it.call })
        assertEquals("Club net", again.net.name)
        assertNull("a healthy file is not damaged", again.damaged)
    }

    @Test fun twoThreadsChangingAtOnceDoNotLoseACheckIn() {
        val f = tmp("concurrent")
        val store = NetStore(f)
        val t1 = Thread { repeat(20) { store.checkIn(NetCheckIn(call = "N0A%02d".format(it))) } }
        val t2 = Thread { repeat(20) { store.checkIn(NetCheckIn(call = "N0B%02d".format(it))) } }
        t1.start(); t2.start(); t1.join(60_000); t2.join(60_000)
        assertEquals("all forty are kept", 40L, store.checkIns.size.toLong())
        assertEquals("and forty distinct numbers", 40, store.checkIns.map { it.number }.toSet().size)
    }

    @Test fun theSavedFileIsReplacedByRenameNotRewrittenInPlace() {
        val f = tmp("rename")
        NetStore(f).checkIn(NetCheckIn(call = "N0AAA"))
        assertFalse("no temp file is left behind", File(f.parentFile, f.name + ".tmp").exists())
    }
}

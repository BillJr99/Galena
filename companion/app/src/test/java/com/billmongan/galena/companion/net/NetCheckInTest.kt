package com.billmongan.galena.companion.net

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File

/** The rules of a net's check-ins: order numbers, repeat calls, status, edit, delete, undo and close. */
class NetCheckInTest {

    private fun tmp(name: String) = File.createTempFile(name, ".json").apply { deleteOnExit() }

    private fun call(n: Int) = "N0CALL$n"

    @Test fun checkInsAreNumberedByArrivalAndNeverRenumber() {
        val store = NetStore(tmp("net"))
        store.checkIn(NetCheckIn(call = "n0aaa", name = "Ann", location = "Home"))
        store.checkIn(NetCheckIn(call = "N0BBB", name = "Bob", location = "Town"))
        assertEquals(listOf(1, 2), store.checkIns.map { it.number })
        store.delete(store.checkIns.first().id)
        assertEquals("the survivor keeps its number", listOf(2), store.checkIns.map { it.number })
        store.checkIn(NetCheckIn(call = "N0CCC"))
        assertEquals("a new check-in takes the next number", listOf(2, 3), store.checkIns.map { it.number })
    }

    @Test fun aCallAlreadyCheckedInIsRefusedUnlessItIsOnPurpose() {
        val store = NetStore(tmp("repeat"))
        val first = store.checkIn(NetCheckIn(call = "n0call"))!!
        val again = store.checkIn(NetCheckIn(call = " N0CALL "))
        assertNull("a repeat is not added twice", again)
        assertTrue("and it says why", store.message!!.contains("already checked in"))
        assertEquals(1L, store.checkIns.size.toLong())
        val onPurpose = store.checkIn(NetCheckIn(call = "N0CALL", allowRepeat = true))
        assertNotNull("on purpose it is added", onPurpose)
        assertEquals(2L, store.checkIns.size.toLong())
        assertEquals("the first is untouched", first.id, store.checkIns.first().id)
    }

    @Test fun callsAreUpperCaseAndTrimmed() {
        val store = NetStore(tmp("case"))
        val c = store.checkIn(NetCheckIn(call = " n0xyz "))!!
        assertEquals("N0XYZ", c.call)
    }

    @Test fun aNetHasAStartAndAStatusAndAnEndWhenClosed() {
        val store = NetStore(tmp("status"), Net(name = "Club net", frequency = "146.52", startedUtc = "2026-12-26 19:00"))
        assertEquals(NetStatus.IN, store.status)
        assertNull("open until closed", store.net.endedUtc)
        store.close()
        assertEquals(NetStatus.CLOSED, store.status)
        assertNotNull("closing sets the end time", store.net.endedUtc)
    }

    @Test fun deletingThenUndoingKeepsTheOrderNumbers() {
        val store = NetStore(tmp("undo"))
        val a = store.checkIn(NetCheckIn(call = "N0AAA"))!!
        val b = store.checkIn(NetCheckIn(call = "N0BBB"))!!
        store.delete(a.id)
        assertEquals(listOf("N0BBB"), store.checkIns.map { it.call })
        store.undoDelete()
        assertEquals("both come back, a at its place", listOf("N0AAA", "N0BBB"), store.checkIns.map { it.call })
        assertEquals(listOf(1, 2), store.checkIns.map { it.number })
        assertFalse(store.canUndoDelete)
    }

    @Test fun editingDoesNotChangeANumberOrTheOrder() {
        val store = NetStore(tmp("edit"))
        val a = store.checkIn(NetCheckIn(call = "N0AAA", location = "Home"))!!
        store.checkIn(NetCheckIn(call = "N0BBB"))
        store.edit(a.id, a.copy(location = "Town", traffic = true, note = "5 pages"))
        assertEquals("Town", store.checkIns.first().location)
        assertTrue(store.checkIns.first().traffic)
        assertEquals(listOf(1, 2), store.checkIns.map { it.number })
    }

    /** The call is upper case and trimmed on an edit too, so an edited check-in matches a new one. */
    @Test fun editingKeepsTheCallUpperCaseAndTrimmed() {
        val store = NetStore(tmp("editcase"))
        val a = store.checkIn(NetCheckIn(call = "N0AAA"))!!
        store.edit(a.id, a.copy(call = " n0xyz "))
        assertEquals("N0XYZ", store.checkIns.first().call)
    }

    @Test fun startingANetAfterClosingStartsItEmpty() {
        val file = tmp("restart")
        val store = NetStore(file)
        store.checkIn(NetCheckIn(call = "N0AAA"))
        val second = store.checkIn(NetCheckIn(call = "N0BBB"))!!
        store.delete(second.id)
        store.start("Renamed", "146.52", "2026-12-27 18:00")
        assertEquals(listOf("N0AAA"), NetStore(file).checkIns.map { it.call })
        assertTrue(store.canUndoDelete)
        store.close()
        assertEquals(NetStatus.CLOSED, store.status)
        store.start("New net", "146.52", "2026-12-27 19:00")
        assertEquals("New net", store.net.name)
        assertTrue("a new net carries no old check-ins", store.checkIns.isEmpty())
        assertFalse(store.canUndoDelete)
        assertTrue(store.undoDelete().isEmpty())
        assertTrue(NetStore(file).checkIns.isEmpty())
        assertEquals(NetStatus.IN, store.status)
    }

    @Test fun aRowThatIsNotAnObjectIsSkippedAndDoesNotDamageTheNet() {
        val f = tmp("oddnet")
        f.writeText("""[{"name":"Club net","frequency":"146.52","startedUtc":"2026-12-26 19:00"},"junk"]""")
        val store = NetStore(f)
        assertEquals("Club net", store.net.name)
        assertTrue(store.checkIns.isEmpty())
        assertNull(store.damaged)
    }

    @Test fun aTrafficNoteIsKeptWithTheCheckIn() {
        val store = NetStore(tmp("traffic"))
        store.checkIn(NetCheckIn(call = "N0AAA", traffic = true, note = "Wants a QSL card"))
        store.checkIn(NetCheckIn(call = "N0BBB", traffic = false))
        assertTrue(store.checkIns[0].traffic)
        assertFalse(store.checkIns[1].traffic)
        assertEquals("Wants a QSL card", store.checkIns[0].note)
    }
}

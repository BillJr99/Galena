package com.billmongan.galena.companion

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertSame
import org.junit.Assert.assertTrue
import org.junit.Test

/** A port that only counts its closes, so a replaced or dropped open is seen. */
private class RecordingPort : SerialPort {
    var closed = 0
    override fun write(data: ByteArray) {}
    override fun read(count: Int, timeoutMs: Long) = ByteArray(0)
    override fun drop() {}
    override fun close() { closed++ }
}

class PortConnectorTest {
    @Test fun openPublishesTheNewPortAndClosesTheOneItReplaces() {
        val c = PortConnector()
        var published: SerialPort? = null
        c.listener = { published = it }
        val old = RecordingPort()
        c.open { old }
        val next = RecordingPort()
        c.open { next }
        assertEquals(1, old.closed)
        assertSame(next, c.port)
        assertSame(next, published)
    }

    @Test fun anOpenThatFailsLeavesNoPortAndClosesTheOldOne() {
        val c = PortConnector()
        val old = RecordingPort()
        c.open { old }
        assertNull(c.open { null })
        assertEquals(1, old.closed)
        assertNull(c.port)
    }

    /** The generation moved while the open was in flight: the late port is closed and dropped. */
    @Test fun aLateOpenIsClosedAndNeverPublished() {
        val c = PortConnector()
        val late = RecordingPort()
        assertNull(c.open { c.cancel(); late })
        assertEquals(1, late.closed)
        assertNull(c.port)
    }

    @Test fun cancelWhileBusyWaitsForEndThenCloses() {
        val c = PortConnector()
        val p = RecordingPort()
        c.open { p }
        c.begin()
        c.cancel()
        assertEquals("a flash holds the port, so the close waits", 0, p.closed)
        assertTrue(c.busy)
        c.end()
        assertEquals(1, p.closed)
        assertNull(c.port)
        assertTrue(!c.busy)
    }

    @Test fun cancelWhenIdleClosesAtOnce() {
        val c = PortConnector()
        val p = RecordingPort()
        c.open { p }
        c.cancel()
        assertEquals(1, p.closed)
        assertNull(c.port)
    }

    @Test fun closePortClosesOnceAndTellsTheListener() {
        val c = PortConnector()
        var published: SerialPort? = null
        c.listener = { published = it }
        val p = RecordingPort()
        c.open { p }
        c.closePort()
        assertEquals(1, p.closed)
        assertNull(published)
    }

    @Test fun endWithoutAPendingCloseLeavesAnOpenPortAlone() {
        val c = PortConnector()
        val p = RecordingPort()
        c.open { p }
        c.begin()
        c.end()
        assertEquals(0, p.closed)
        assertSame(p, c.port)
    }
}

package com.billmongan.galena.flasher

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertSame
import org.junit.Test

class PortConnectorTest {
    private class FakePort : SerialPort {
        var closed = 0
        override fun write(data: ByteArray) {}
        override fun read(count: Int, timeoutMs: Long) = ByteArray(0)
        override fun drop() {}
        override fun close() { closed++ }
    }

    @Test fun aReplaceClosesThePortItReplacesOnce() {
        val a = FakePort(); var next: SerialPort? = a
        val c = PortConnector()
        assertSame(a, c.open { next })
        val b = FakePort(); next = b
        assertSame(b, c.open { next })
        assertEquals("the replaced port is closed once", 1, a.closed)
        assertEquals("the new port is not closed", 0, b.closed)
    }

    @Test fun anOpenThatIsSupersededIsClosedAndNotPublished() {
        val a = FakePort(); var next: SerialPort? = a
        val c = PortConnector()
        assertSame(a, c.open { next })
        val b = FakePort(); next = b
        assertNull(c.open { c.cancel(); next })	// the screen goes away while the open runs
        assertEquals("the late open is closed", 1, b.closed)
        assertNull("nothing is published", c.port)
        assertEquals("the port it replaced is closed too", 1, a.closed)
    }

    @Test fun aNormalOpenIsKept() {
        val a = FakePort()
        val c = PortConnector()
        assertSame(a, c.open { a })
        assertEquals(0, a.closed)
        assertSame(a, c.port)
    }

    @Test fun cancelClosesThePortWhenIdle() {
        val a = FakePort()
        val c = PortConnector()
        c.open { a }
        c.cancel()
        assertEquals(1, a.closed)
        assertNull(c.port)
    }

    @Test fun cancelLeavesThePortWhenAFlashHoldsItAndEndClosesIt() {
        val a = FakePort()
        val c = PortConnector()
        c.open { a }
        c.begin()
        c.cancel()
        assertSame("a flash holds the port", a, c.port)
        assertEquals(0, a.closed)
        c.end()
        assertNull(c.port)
        assertEquals(1, a.closed)
    }

    @Test fun theListenerSeesEveryPublish() {
        val a = FakePort()
        var seen: SerialPort? = null
        var count = 0
        val c = PortConnector()
        c.listener = { seen = it; count++ }
        c.open { a }
        assertSame(a, seen)
        c.cancel()
        assertNull(seen)
        assertEquals(2, count)
    }
}

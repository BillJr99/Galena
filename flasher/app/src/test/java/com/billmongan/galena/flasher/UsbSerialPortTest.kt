package com.billmongan.galena.flasher

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Test

class UsbSerialPortTest {
    private class FakeEp(val inChunks: MutableList<ByteArray>, val failOut: Boolean = false) : BulkEndpoints {
        val out = java.io.ByteArrayOutputStream()
        var now = 0L
        override fun bulkIn(buffer: ByteArray, timeoutMs: Int): Int {
            if (inChunks.isEmpty()) { now += timeoutMs; return 0 }
            val c = inChunks.removeAt(0); c.copyInto(buffer); return c.size
        }
        override fun bulkOut(data: ByteArray, offset: Int, length: Int, timeoutMs: Int): Int {
            if (failOut) return -1
            out.write(data, offset, length); return length
        }
    }

    @Test fun readJoinsChunksPreservesTrailingBytesAndTimesOutShort() {
        val ep = FakeEp(mutableListOf(byteArrayOf(1, 2), byteArrayOf(3, 4, 5)))
        val port = UsbSerialPort(ep) { ep.now }
        assertArrayEquals(byteArrayOf(1, 2, 3), port.read(3, 1000))
        // Unread bytes from the second USB packet must be queued for the next read, not dropped.
        assertArrayEquals(byteArrayOf(4, 5), port.read(4, 300))
        assertArrayEquals(byteArrayOf(), port.read(4, 300))
    }

    @Test fun writeSplitsLargeFramesAndFailsOnError() {
        val ep = FakeEp(mutableListOf())
        val data = ByteArray(1300) { it.toByte() }
        UsbSerialPort(ep) { ep.now }.write(data)
        assertArrayEquals(data, ep.out.toByteArray())
        assertThrows(IllegalStateException::class.java) { UsbSerialPort(FakeEp(mutableListOf(), true)) { 0 }.write(byteArrayOf(1)) }
    }

    @Test fun dropDiscardsPendingBytes() {
        val ep = FakeEp(mutableListOf(byteArrayOf(9, 9)))
        val port = UsbSerialPort(ep) { ep.now }
        port.drop()
        assertEquals(0, port.read(1, 100).size)
    }
}

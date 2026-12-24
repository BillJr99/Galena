package com.billmongan.galena.flasher

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Test

class UsbSerialPortTest {
    private class FakeEp(
        val inChunks: MutableList<ByteArray>,
        val failOut: Boolean = false,
        var failIns: Int = 0,
    ) : BulkEndpoints {
        val out = java.io.ByteArrayOutputStream()
        var now = 0L
        override fun bulkIn(buffer: ByteArray, timeoutMs: Int): Int {
            if (failIns > 0) { failIns--; now += timeoutMs; return -1 }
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
        val port = UsbSerialPort(ep, clock = { ep.now })
        assertArrayEquals(byteArrayOf(1, 2, 3), port.read(3, 1000))
        // Unread bytes from the second USB packet must be queued for the next read, not dropped.
        assertArrayEquals(byteArrayOf(4, 5), port.read(4, 300))
        assertArrayEquals(byteArrayOf(), port.read(4, 300))
    }

    @Test fun writeSplitsLargeFramesAndFailsOnError() {
        val ep = FakeEp(mutableListOf())
        val data = ByteArray(1300) { it.toByte() }
        UsbSerialPort(ep, clock = { ep.now }).write(data)
        assertArrayEquals(data, ep.out.toByteArray())
        assertThrows(IllegalStateException::class.java) { UsbSerialPort(FakeEp(mutableListOf(), true), clock = { 0L }).write(byteArrayOf(1)) }
    }

    @Test fun dropDiscardsPendingBytes() {
        val ep = FakeEp(mutableListOf(byteArrayOf(9, 9)))
        val port = UsbSerialPort(ep, clock = { ep.now })
        port.drop()
        assertEquals(0, port.read(1, 100).size)
    }

    @Test fun ftdiStripsTwoStatusBytesPerPacket() {
        // First two bytes of each USB packet are modem status bytes, not payload.
        val ep = FakeEp(mutableListOf(byteArrayOf(1, 96, 0x41, 0x42), byteArrayOf(1, 96, 0x43)))
        val port = UsbSerialPort(ep, clock = { ep.now }, statusBytesPerPacket = 2)
        assertArrayEquals(byteArrayOf(0x41, 0x42, 0x43), port.read(3, 1000))
    }

    @Test fun ftdiStatusOnlyPacketsDoNotBecomeDataAndDoNotStopRead() {
        val ep = FakeEp(mutableListOf(byteArrayOf(1, 96), byteArrayOf(1, 96), byteArrayOf(1, 96, 0x55)))
        val port = UsbSerialPort(ep, clock = { ep.now }, statusBytesPerPacket = 2)
        assertArrayEquals(byteArrayOf(0x55), port.read(1, 1000))
    }

    @Test fun ftdiDropDiscardsStatusAndData() {
        val ep = FakeEp(mutableListOf(byteArrayOf(1, 96, 0x99.toByte()), byteArrayOf(1, 96)))
        val port = UsbSerialPort(ep, clock = { ep.now }, statusBytesPerPacket = 2)
        port.drop()
        assertEquals(0, port.read(1, 100).size)
    }

    @Test fun ftdiShortPacketAfterStatusIsIgnored() {
        val ep = FakeEp(mutableListOf(byteArrayOf(1), byteArrayOf(1, 96, 0x7A.toByte())))
        val port = UsbSerialPort(ep, clock = { ep.now }, statusBytesPerPacket = 2)
        assertArrayEquals(byteArrayOf(0x7A), port.read(1, 1000))
    }

    private fun packet(packetSize: Int, statusOnly: Boolean, tag: Int): ByteArray {
        val p = ByteArray(if (statusOnly) 2 else packetSize)
        p[0] = 1; p[1] = 96
        if (!statusOnly) for (i in 2 until packetSize) p[i] = (tag + i).toByte()
        return p
    }

    private fun expectedData(packetSize: Int, packets: Int, tag: Int): ByteArray {
        val out = ByteArray((packetSize - 2) * packets)
        var k = 0
        for (p in 0 until packets) for (i in 2 until packetSize) out[k++] = (tag + p * packetSize + i).toByte()
        return out
    }

    @Test fun ftdiStripsStatusAtEvery64BytePacketInOneBulkIn() {
        val chunk = packet(64, false, 0x10) + packet(64, false, 0x50)
        val ep = FakeEp(mutableListOf(chunk))
        val port = UsbSerialPort(ep, clock = { ep.now }, statusBytesPerPacket = 2, maxPacketSize = 64)
        assertArrayEquals(expectedData(64, 2, 0x10), port.read(124, 1000))
    }

    @Test fun ftdiStripsStatusOnFullPacketPlusShortLastPacket() {
        val short = ByteArray(40); short[0] = 1; short[1] = 96
        for (i in 2 until 40) short[i] = (0x80 + i).toByte()
        val chunk = packet(64, false, 0x10) + short
        val ep = FakeEp(mutableListOf(chunk))
        val port = UsbSerialPort(ep, clock = { ep.now }, statusBytesPerPacket = 2, maxPacketSize = 64)
        val expected = expectedData(64, 1, 0x10) + short.copyOfRange(2, 40)
        assertArrayEquals(expected, port.read(expected.size, 1000))
    }

    @Test fun ftdiFullPacketPlusStatusOnlyPacketKeepsFullPacketData() {
        val chunk = packet(64, false, 0x10) + packet(64, true, 0)
        val ep = FakeEp(mutableListOf(chunk))
        val port = UsbSerialPort(ep, clock = { ep.now }, statusBytesPerPacket = 2, maxPacketSize = 64)
        assertArrayEquals(expectedData(64, 1, 0x10), port.read(62, 1000))
    }

    @Test fun ftdiStripsStatusAtEvery512BytePacketInOneBulkIn() {
        val chunk = packet(512, false, 0x10) + packet(512, false, 0x210)
        val ep = FakeEp(mutableListOf(chunk))
        val port = UsbSerialPort(ep, clock = { ep.now }, statusBytesPerPacket = 2, maxPacketSize = 512)
        assertArrayEquals(expectedData(512, 2, 0x10), port.read(1020, 1000))
    }

    @Test fun readContinuesAfterNegativeBulkInUntilDeadline() {
        // Android bulkTransfer returns -1 on a timeout as well as on an error.
        val ep = FakeEp(mutableListOf(byteArrayOf(7)), failIns = 1)
        val port = UsbSerialPort(ep, clock = { ep.now })
        assertArrayEquals(byteArrayOf(7), port.read(1, 1000))
    }
}

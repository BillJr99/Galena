package com.billmongan.galena.flasher

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Test

class Dm32ProtocolTest {
    @Test fun crc16XmodemMatchesKnownVector() {
        // Standard CRC-16/XMODEM check value for ASCII "123456789" is 0x31C3.
        val crc = Dm32Protocol.crc16Xmodem("123456789".toByteArray(Charsets.US_ASCII))
        assertEquals(0x31C3, crc)
    }

    @Test fun headerPacketEncodesNameSizeAndBigEndianCrc() {
        val pkt = Dm32Protocol.buildHeaderPacket("galena.bin", 4096)
        // [0x00, 0xFF] + 128-byte payload + 2-byte CRC16 = 132 bytes.
        assertEquals(132, pkt.size)
        assertEquals(0x00.toByte(), pkt[0])
        assertEquals(0xFF.toByte(), pkt[1])
        val payload = pkt.copyOfRange(2, 130)
        val expectedPrefix = "galena.bin\u00004096\u0000".toByteArray(Charsets.US_ASCII)
        assertArrayEquals(expectedPrefix, payload.copyOfRange(0, expectedPrefix.size))
        val expectedCrc = Dm32Protocol.crc16Xmodem(payload)
        assertEquals(((expectedCrc ushr 8) and 0xFF).toByte(), pkt[130])
        assertEquals((expectedCrc and 0xFF).toByte(), pkt[131])
    }

    @Test fun dataBlockPacketPadsShortBlockWithZerosAndIncludesSeqComplement() {
        val shortData = byteArrayOf(0x11, 0x22, 0x33)
        val pkt = Dm32Protocol.buildDataBlockPacket(blockIndex = 0, payload = shortData)
        // [seq, 0xFF - seq] + 1024-byte zero-padded block + 2-byte CRC16 = 1028 bytes.
        assertEquals(1028, pkt.size)
        assertEquals(0x01.toByte(), pkt[0])
        assertEquals(0xFE.toByte(), pkt[1])
        assertEquals(0x11.toByte(), pkt[2])
        assertEquals(0x22.toByte(), pkt[3])
        assertEquals(0x33.toByte(), pkt[4])
        assertEquals(0x00.toByte(), pkt[5])
        assertEquals(0x00.toByte(), pkt[1025])
        val crc = Dm32Protocol.crc16Xmodem(pkt, 2, 1024)
        assertEquals(((crc ushr 8) and 0xFF).toByte(), pkt[1026])
        assertEquals((crc and 0xFF).toByte(), pkt[1027])
    }

    @Test fun readFrameAndResponseParsingUseLittleEndianAddressAndLength() {
        val req = Dm32Protocol.buildReadFrame(address = 0x012345, length = 0x0400)
        assertArrayEquals(
            byteArrayOf(0x52, 0x45, 0x23, 0x01, 0x00, 0x04),
            req,
        )
        val data = ByteArray(16) { it.toByte() }
        val resp = byteArrayOf(0x57, 0x00, 0x10, 0x00, 0x10, 0x00) + data
        val parsed = Dm32Protocol.parseReadResponse(resp, expectedAddress = 0x001000, expectedLength = 16)
        assertArrayEquals(data, parsed)
    }

    @Test fun restorePageFrameProtectsCalibrationPageByDefault() {
        val page = ByteArray(Dm32Protocol.PAGE_SIZE) { 0x5A }
        assertThrows(IllegalArgumentException::class.java) {
            Dm32Protocol.buildRestorePageFrame(address = 0x0000, pageData = page)
        }
        assertThrows(IllegalArgumentException::class.java) {
            Dm32Protocol.buildRestorePageFrame(address = 0xA7000, pageData = page)
        }
        val frame = Dm32Protocol.buildRestorePageFrame(address = 0x001000, pageData = page)
        assertEquals(6 + Dm32Protocol.PAGE_SIZE, frame.size)
        assertArrayEquals(byteArrayOf(0x57, 0x00, 0x10, 0x00, 0x00, 0x10), frame.copyOfRange(0, 6))
    }

    @Test fun restorePageFrameAllowsCalibrationPageOnlyWhenExplicit() {
        val page = ByteArray(Dm32Protocol.PAGE_SIZE) { 0x11 }
        val frame = Dm32Protocol.buildRestorePageFrame(address = 0x0000, pageData = page, allowCalibration = true)
        assertArrayEquals(byteArrayOf(0x57, 0x00, 0x00, 0x00, 0x00, 0x10), frame.copyOfRange(0, 6))
        val calFrame = Dm32Protocol.buildRestorePageFrame(address = 0xA7000, pageData = page, allowCalibration = true)
        assertArrayEquals(byteArrayOf(0x57, 0x00, 0x70, 0x0A, 0x00, 0x10), calFrame.copyOfRange(0, 6))
        assertThrows(IllegalArgumentException::class.java) {
            Dm32Protocol.buildRestorePageFrame(address = 0x0800, pageData = page, allowCalibration = true)
        }
    }
}

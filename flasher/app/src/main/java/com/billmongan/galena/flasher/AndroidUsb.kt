package com.billmongan.galena.flasher

import android.hardware.usb.UsbConstants
import android.hardware.usb.UsbDevice
import android.hardware.usb.UsbDeviceConnection
import android.hardware.usb.UsbEndpoint
import android.hardware.usb.UsbManager

/** Opens a CDC-ACM style USB serial adapter at 115200 8N1. Other chip families are not supported. */
object AndroidUsb {
    fun open(manager: UsbManager, device: UsbDevice): UsbSerialPort {
        val conn = manager.openDevice(device) ?: error("USB permission missing or device busy")
        var inEp: UsbEndpoint? = null
        var outEp: UsbEndpoint? = null
        for (i in 0 until device.interfaceCount) {
            val itf = device.getInterface(i)
            for (e in 0 until itf.endpointCount) {
                val ep = itf.getEndpoint(e)
                if (ep.type != UsbConstants.USB_ENDPOINT_XFER_BULK) continue
                if (ep.direction == UsbConstants.USB_DIR_IN) inEp = ep else outEp = ep
                conn.claimInterface(itf, true)
            }
        }
        val i = inEp ?: error("no bulk IN endpoint")
        val o = outEp ?: error("no bulk OUT endpoint")
        // CDC SET_LINE_CODING: 115200 baud, 1 stop bit, no parity, 8 data bits
        val coding = byteArrayOf(0x00, 0xC2.toByte(), 0x01, 0x00, 0, 0, 8)
        conn.controlTransfer(0x21, 0x20, 0, 0, coding, coding.size, 1000)
        return UsbSerialPort(Bulk(conn, i, o))
    }

    private class Bulk(val c: UsbDeviceConnection, val i: UsbEndpoint, val o: UsbEndpoint) : BulkEndpoints {
        override fun bulkIn(buffer: ByteArray, timeoutMs: Int) = c.bulkTransfer(i, buffer, buffer.size, timeoutMs)
        override fun close() { c.close() }
        override fun bulkOut(data: ByteArray, offset: Int, length: Int, timeoutMs: Int) =
            c.bulkTransfer(o, data.copyOfRange(offset, offset + length), length, timeoutMs)
    }
}

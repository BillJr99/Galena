package com.billmongan.galena.flasher

import android.hardware.usb.UsbConstants
import android.hardware.usb.UsbDevice
import android.hardware.usb.UsbDeviceConnection
import android.hardware.usb.UsbEndpoint
import android.hardware.usb.UsbManager

/** Opens a USB serial adapter at 115200 8N1, configuring the chip family the adapter uses. */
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
        val driver = UsbIdTable.driverForOrDefault(device.vendorId, device.productId)
        val steps = SerialDrivers.setupSteps(
            driver,
            baudRate = Dm32Protocol.BAUD_RATE,
            prolificHxn = UsbIdTable.isProlificHxn(device.productId),
        )
        for (step in steps) {
            val expected = step.payload?.size ?: 0
            val n = conn.controlTransfer(
                step.requestType,
                step.request,
                step.value,
                step.index,
                step.payload,
                expected,
                step.timeoutMs,
            )
            if (n != expected) error("USB setup failed for $driver: request 0x${Integer.toHexString(step.request)}")
        }
        return UsbSerialPort(Bulk(conn, i, o))
    }

    private class Bulk(val c: UsbDeviceConnection, val i: UsbEndpoint, val o: UsbEndpoint) : BulkEndpoints {
        override fun bulkIn(buffer: ByteArray, timeoutMs: Int) = c.bulkTransfer(i, buffer, buffer.size, timeoutMs)
        override fun bulkOut(data: ByteArray, offset: Int, length: Int, timeoutMs: Int) =
            c.bulkTransfer(o, data.copyOfRange(offset, offset + length), length, timeoutMs)
    }
}

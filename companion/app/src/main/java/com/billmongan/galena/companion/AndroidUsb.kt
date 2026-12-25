package com.billmongan.galena.companion

import android.hardware.usb.UsbConstants
import android.hardware.usb.UsbDevice
import android.hardware.usb.UsbDeviceConnection
import android.hardware.usb.UsbEndpoint
import android.hardware.usb.UsbInterface
import android.hardware.usb.UsbManager

/** Opens a USB serial adapter at 115200 8N1, configuring the chip family the adapter uses. */
object AndroidUsb {
    fun open(manager: UsbManager, device: UsbDevice): UsbSerialPort {
        val conn = manager.openDevice(device)
            ?: error(if (manager.hasPermission(device)) "USB device busy: another app is using the radio." else "USB permission refused.")
        try {
            var inEp: UsbEndpoint? = null
            var outEp: UsbEndpoint? = null
            var dataInterfaceId = 0
            var controlInterfaceId = -1
            var controlInterface: UsbInterface? = null
            for (i in 0 until device.interfaceCount) {
                val itf = device.getInterface(i)
                if (itf.interfaceClass == UsbConstants.USB_CLASS_COMM) {
                    controlInterfaceId = itf.id
                    controlInterface = itf
                }
            }
            for (i in 0 until device.interfaceCount) {
                val itf = device.getInterface(i)
                var foundIn: UsbEndpoint? = null
                var foundOut: UsbEndpoint? = null
                for (e in 0 until itf.endpointCount) {
                    val ep = itf.getEndpoint(e)
                    if (ep.type != UsbConstants.USB_ENDPOINT_XFER_BULK) continue
                    if (ep.direction == UsbConstants.USB_DIR_IN) foundIn = ep else foundOut = ep
                }
                if (foundIn != null && foundOut != null) {
                    inEp = foundIn
                    outEp = foundOut
                    dataInterfaceId = itf.id
                    conn.claimInterface(itf, true)
                    break
                }
            }
            // The CDC line coding goes to the control interface; claim it too, or a kernel
            // driver holding it can make the request fail.
            if (controlInterface != null && controlInterface.id != dataInterfaceId) {
                conn.claimInterface(controlInterface, true)
            }
            val i = inEp ?: error("no bulk IN endpoint")
            val o = outEp ?: error("no bulk OUT endpoint")
            if (controlInterfaceId < 0) controlInterfaceId = dataInterfaceId
            val driver = UsbIdTable.driverForOrDefault(device.vendorId, device.productId)
            val steps = SerialDrivers.setupSteps(
                driver,
                baudRate = Dm32Protocol.BAUD_RATE,
                prolificHxn = UsbIdTable.isProlificHxn(device.productId),
                ftdiHighSpeed = SerialDrivers.isFtdiHighSpeed(device.productId),
                controlInterface = controlInterfaceId,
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
                if (!SerialDrivers.setupResultOk(driver, n, expected)) {
                    error("USB setup failed for $driver: request 0x${Integer.toHexString(step.request)}")
                }
            }
            return UsbSerialPort(
                Bulk(conn, i, o),
                statusBytesPerPacket = if (driver == SerialDriver.FTDI) 2 else 0,
                maxPacketSize = i.maxPacketSize,
            )
        } catch (t: Throwable) {
            try {
                conn.close()
            } catch (_: Throwable) {
            }
            throw t
        }
    }

    private class Bulk(val c: UsbDeviceConnection, val i: UsbEndpoint, val o: UsbEndpoint) : BulkEndpoints {
        override fun bulkIn(buffer: ByteArray, timeoutMs: Int) = c.bulkTransfer(i, buffer, buffer.size, timeoutMs)
        override fun bulkOut(data: ByteArray, offset: Int, length: Int, timeoutMs: Int) =
            c.bulkTransfer(o, data.copyOfRange(offset, offset + length), length, timeoutMs)
        override fun close() { c.close() }
    }
}

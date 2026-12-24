package com.billmongan.galena.companion

/** Raw bulk endpoints of a USB serial adapter; the Android adapter and test fakes implement it. */
interface BulkEndpoints {
    /** Returns bytes read, 0 on timeout, or a negative value on error. */
    fun bulkIn(buffer: ByteArray, timeoutMs: Int): Int
    /** Returns bytes written or a negative value on error. */
    fun bulkOut(data: ByteArray, offset: Int, length: Int, timeoutMs: Int): Int
    /** Releases the endpoints. The default does nothing. */
    fun close() {}
}

/** [SerialPort] over bulk endpoints. */
class UsbSerialPort(
    private val ep: BulkEndpoints,
    private val clock: () -> Long = System::currentTimeMillis,
    private val statusBytesPerPacket: Int = 0,
    private val maxPacketSize: Int = 0,
) : SerialPort {
    private val buf = ByteArray(4096)
    private var pending = ByteArray(0)

    override fun write(data: ByteArray) {
        var off = 0
        while (off < data.size) {
            val n = ep.bulkOut(data, off, minOf(data.size - off, 512), 5000)
            check(n > 0) { "USB write failed" }
            off += n
        }
    }

    override fun read(count: Int, timeoutMs: Long): ByteArray {
        val end = clock() + timeoutMs
        while (pending.size < count) {
            val left = end - clock()
            if (left <= 0) break
            val n = ep.bulkIn(buf, minOf(left, 200L).toInt())
            // Android returns -1 for a timeout as well as an error; keep waiting until the deadline.
            if (n < 0) continue
            if (n == 0) continue
            appendPacket(n)
        }
        val take = minOf(count, pending.size)
        return pending.copyOfRange(0, take).also { pending = pending.copyOfRange(take, pending.size) }
    }

    private fun appendPacket(n: Int) {
        if (statusBytesPerPacket <= 0) {
            pending += buf.copyOfRange(0, n)
            return
        }
        if (maxPacketSize <= 0) {
            // No endpoint packet size: one packet per bulkIn, the old behaviour.
            if (n <= statusBytesPerPacket) return
            pending += buf.copyOfRange(statusBytesPerPacket, n)
            return
        }
        // One bulkIn can hold several full packets. Strip the status bytes at the start of each.
        var p = 0
        while (p < n) {
            val size = minOf(maxPacketSize, n - p)
            if (size > statusBytesPerPacket) {
                pending += buf.copyOfRange(p + statusBytesPerPacket, p + size)
            }
            p += maxPacketSize
        }
    }

    override fun drop() {
        pending = ByteArray(0)
        val end = clock() + 200
        while (clock() < end) {
            val n = ep.bulkIn(buf, 20)
            if (n < 0) break
            if (n == 0) continue
            // discard status-only or data packets
        }
    }

    override fun close() {
        ep.close()
    }
}

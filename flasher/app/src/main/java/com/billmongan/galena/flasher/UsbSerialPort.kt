package com.billmongan.galena.flasher

/** Raw bulk endpoints of a USB serial adapter; the Android adapter and test fakes implement it. */
interface BulkEndpoints {
    /** Returns bytes read, 0 on timeout, or a negative value on error. */
    fun bulkIn(buffer: ByteArray, timeoutMs: Int): Int
    /** Returns bytes written or a negative value on error. */
    fun bulkOut(data: ByteArray, offset: Int, length: Int, timeoutMs: Int): Int
}

/** [SerialPort] over bulk endpoints. */
class UsbSerialPort(
    private val ep: BulkEndpoints,
    private val clock: () -> Long = System::currentTimeMillis,
    private val statusBytesPerPacket: Int = 0,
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
            if (n < 0) break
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
        if (n <= statusBytesPerPacket) return
        pending += buf.copyOfRange(statusBytesPerPacket, n)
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
}

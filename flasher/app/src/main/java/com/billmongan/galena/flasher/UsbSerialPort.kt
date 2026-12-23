package com.billmongan.galena.flasher

/** Raw bulk endpoints of a USB serial adapter; the Android adapter and test fakes implement it. */
interface BulkEndpoints {
    /** Returns bytes read, 0 on timeout, or a negative value on error. */
    fun bulkIn(buffer: ByteArray, timeoutMs: Int): Int
    /** Returns bytes written or a negative value on error. */
    fun bulkOut(data: ByteArray, offset: Int, length: Int, timeoutMs: Int): Int
    /** Releases the endpoints. The default does nothing. */
    fun close() {}
}

/** [SerialPort] over bulk endpoints (CDC-ACM style adapters). */
class UsbSerialPort(
    private val ep: BulkEndpoints,
    private val clock: () -> Long = System::currentTimeMillis,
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
            if (n > 0) pending += buf.copyOfRange(0, n)
        }
        val take = minOf(count, pending.size)
        return pending.copyOfRange(0, take).also { pending = pending.copyOfRange(take, pending.size) }
    }

    override fun drop() {
        pending = ByteArray(0)
        while (ep.bulkIn(buf, 20) > 0) { /* discard */ }
    }

    override fun close() {
        drop()
        ep.close()
    }
}

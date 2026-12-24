package com.billmongan.galena.companion

/** Byte transport to the radio (USB serial, 115200 8N1). Android and test fakes implement it. */
interface SerialPort {
    fun write(data: ByteArray)
    /** Reads up to [count] bytes, returning fewer (or none) when [timeoutMs] runs out. */
    fun read(count: Int, timeoutMs: Long): ByteArray
    /** Discards anything received but not yet read. */
    fun drop()
    /** Releases the port. The default does nothing; the Android adapter closes its connection. */
    fun close() {}
}

package com.billmongan.galena.flasher

/**
 * The boot ROM path the codec loader uses: load the stub, check the radio is a DM-32, read the slot
 * and the radio's calibration ID, and write the slot. [BootRomStub] is the cable implementation; the
 * tests use a fake, so the controller depends on this rather than the stub.
 */
interface CodecPort {
    /** Loads the stub into the radio and checks its bootloader names it a DM-32. */
    fun start(): Boolean

    /** Reads [count] whole sectors from flash at [addr], an offset from 0x03000000. */
    fun readSectors(addr: Int, count: Int): ByteArray

    /** Writes whole sectors, each read back by the radio's own CRC. */
    fun writeProgram(data: ByteArray, start: Int): Int

    /** This radio's calibration ID, 0 when it can't be read. */
    fun radioId(): Long

    companion object { const val SECTOR = 4096 }
}

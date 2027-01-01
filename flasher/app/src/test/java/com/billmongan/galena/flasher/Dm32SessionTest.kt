package com.billmongan.galena.flasher

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Test

/** Scripted fake radio: every write is recorded and answered by [respond]. */
class FakeSerialPort(private val respond: (ByteArray) -> ByteArray) : SerialPort {
    val writes = mutableListOf<ByteArray>()
    private var pending = ByteArray(0)
    override fun write(data: ByteArray) { writes += data; pending += respond(data) }
    override fun read(count: Int, timeoutMs: Long): ByteArray {
        val n = minOf(count, pending.size)
        return pending.copyOfRange(0, n).also { pending = pending.copyOfRange(n, pending.size) }
    }
    override fun drop() { pending = ByteArray(0) }
}

/** Fake radio in programming mode serving [flash] for reads. */
private val ack = byteArrayOf(0x06)

fun programmingFake(flash: ByteArray, contacts: ByteArray = ByteArray(Dm32Protocol.CONTACTS_SIZE)): FakeSerialPort {
    return FakeSerialPort { w ->
            when {
                w.contentEquals("PSEARCH".toByteArray()) -> byteArrayOf(0x06) + "DP570UV".toByteArray()
                w.contentEquals("PASSSTA".toByteArray()) -> byteArrayOf(0x50, 0, 0)
                w.contentEquals("SYSINFO".toByteArray()) -> ack
                w[0] == 0x56.toByte() -> ByteArray(11)
                w.size == 12 && w[4] == 0x0C.toByte() -> ack
                w.size == 1 && w[0] == 0x02.toByte() -> ByteArray(8) { 0xFF.toByte() }
                w.contentEquals(ack) -> ack
                w.size == Dm32Protocol.PAGE_SIZE + 6 && w[0] == 0x57.toByte() -> ack
                w[0] == 0x52.toByte() && w.size == 6 -> {
                    val a = (w[1].toInt() and 0xFF) or ((w[2].toInt() and 0xFF) shl 8) or ((w[3].toInt() and 0xFF) shl 16)
                    val n = (w[4].toInt() and 0xFF) or ((w[5].toInt() and 0xFF) shl 8)
                    val src = if (a >= Dm32Protocol.CONTACTS_START) contacts else flash
                    val off = if (a >= Dm32Protocol.CONTACTS_START) a - Dm32Protocol.CONTACTS_START else a
                    if (off < 0 || off + n > src.size) ByteArray(0)
                    else w.copyOfRange(0, 6).also { it[0] = 0x57 } + src.copyOfRange(off, off + n)
                }
                else -> ByteArray(0)
            }
        }
}

class Dm32SessionTest {
    private val ack = byteArrayOf(0x06)
    private val ready = byteArrayOf(0x43)

    private fun image(): FirmwareImage.Verified {
        val header = ByteArray(Dm32Protocol.HEADER_SIZE) { 0xFF.toByte() }
        "BFUV32-V2".toByteArray(Charsets.US_ASCII).copyInto(header, 0)
        "END".toByteArray(Charsets.US_ASCII).copyInto(header, 0xFD)
        val full = header + ByteArray(2050) { 0x33 }
        return FirmwareImage.verifyBaofengImage(full, FirmwareImage.sha256Hex(full))
    }

    fun loader(blockAcks: MutableList<ByteArray> = mutableListOf()) = FakeSerialPort { w ->
        when {
            w.contentEquals(byteArrayOf(0x52)) -> ack
            w.contentEquals(byteArrayOf(0x4D, 0, 0, 0, 1)) -> byteArrayOf(0x4D, 1, 9)
            w.contentEquals(ack) -> "BFUV32-V2".toByteArray(Charsets.US_ASCII)
            w.contentEquals(byteArrayOf(0x45, 0, 0, 0, 0)) -> ack
            w.contentEquals(byteArrayOf(0x31)) || w.contentEquals(byteArrayOf(0x01)) || w.contentEquals(byteArrayOf(0x02)) -> ready
            w.size == 132 -> ack
            w.size == Dm32Protocol.BLOCK_SIZE + 4 -> if (blockAcks.isEmpty()) ack else blockAcks.removeAt(0)
            else -> ByteArray(0)
        }
    }

    private fun readyWorkflow(): FlashWorkflowState = FlashWorkflowState().also {
        it.completeBackup(ByteArray(Dm32Protocol.PAGE_SIZE))
        it.loadVerifiedImage(image())
    }

    @Test fun flashRefusesWithoutBackupAndWritesNothing() {
        val port = loader()
        val wf = FlashWorkflowState().also { it.loadVerifiedImage(image()) }
        assertThrows(IllegalStateException::class.java) { Dm32Session(port, wf) { }.flash("g.bin") }
        assertTrue(port.writes.isEmpty())
    }

    @Test fun flashSendsHeaderThenBlocksThenEot() {
        val port = loader()
        val wf = readyWorkflow()
        Dm32Session(port, wf) { }.flash("g.bin")
        val img = wf.verifiedImage!!
        assertArrayEquals(Dm32Protocol.buildHeaderPacket("g.bin", img.payload.size), port.writes.first { it.size == 132 })
        val blocks = port.writes.filter { it.size == Dm32Protocol.BLOCK_SIZE + 4 }
        assertEquals(img.blockCount, blocks.size)
        assertArrayEquals(
            Dm32Protocol.buildDataBlockPacket(2, img.payload.copyOfRange(2048, img.payload.size)),
            blocks.last(),
        )
        assertArrayEquals(byteArrayOf(0x04), port.writes.last())
        assertTrue(wf.phase is FlashWorkflowState.Phase.Complete)
    }

    @Test fun flashRetriesABlockThenFailsAfterThreeBadAcks() {
        val bad = byteArrayOf(0x15)
        val ok = loader(mutableListOf(bad, bad))
        Dm32Session(ok, readyWorkflow()) { }.flash("g.bin")
        assertEquals(5, ok.writes.count { it.size == Dm32Protocol.BLOCK_SIZE + 4 })

        val wf = readyWorkflow()
        val dead = loader(mutableListOf(bad, bad, bad))
        assertThrows(IllegalStateException::class.java) { Dm32Session(dead, wf) { }.flash("g.bin") }
        assertTrue(wf.phase is FlashWorkflowState.Phase.Failed)
    }

    @Test fun flashStopsWhenRadioIsNotADm32() {
        val port = FakeSerialPort { w ->
            if (w.contentEquals(ack)) "BFUV32-XX".toByteArray(Charsets.US_ASCII)
            else if (w.contentEquals(byteArrayOf(0x52))) ack
            else if (w.contentEquals(byteArrayOf(0x4D, 0, 0, 0, 1))) byteArrayOf(0x4D, 1, 9) else ByteArray(0)
        }
        assertThrows(IllegalStateException::class.java) { Dm32Session(port, readyWorkflow()) { }.flash("g.bin") }
        assertTrue(port.writes.none { it.size == 132 })
    }

    @Test fun backupReadsTheFlashInBlocksAndRecordsTheDigest() {
        val flash = ByteArray(2 * Dm32Protocol.PAGE_SIZE) { (it % 251).toByte() }
        val port = programmingFake(flash)
        val wf = FlashWorkflowState()
        val got = Dm32Session(port, wf) { }.let { it.enterProgram(); it.backup(flash.size) }
        assertArrayEquals(flash, got)
        assertEquals(FirmwareImage.sha256Hex(flash), wf.backupSha256)
    }

    @Test fun restoreWritesEachPageAndRetriesALostAck() {
        val data = ByteArray(2 * Dm32Protocol.PAGE_SIZE) { 7 }
        var first = true
        val port = FakeSerialPort { w ->
            when {
                w[0] == 0x52.toByte() && w.size == 6 -> {
                    val n = (w[4].toInt() and 0xFF) or ((w[5].toInt() and 0xFF) shl 8)
                    w.copyOfRange(0, 6).also { it[0] = 0x57 } + ByteArray(n) { 0x00 }
                }
                w.size == 6 + Dm32Protocol.PAGE_SIZE -> if (first) { first = false; ByteArray(0) } else ack
                else -> ByteArray(0)
            }
        }
        val wf = FlashWorkflowState()
        Dm32Session(port, wf) { }.restore(data, FirmwareImage.sha256Hex(data))
        val pageWrites = port.writes.filter { it.size == 6 + Dm32Protocol.PAGE_SIZE }
        // page 0 (calibration) is skipped; page 1 written twice (one lost ack)
        assertEquals(2, pageWrites.size)
        assertEquals(0x10, pageWrites[0][2].toInt() and 0xFF)
    }

    @Test fun restoreSkipsCalibrationPage0xA7000AndPageId2AndStopsOnCalibrationMismatch() {
        val size = 0xA9000
        val radioFlash = ByteArray(size) { 0x11 }
        // Mark page 0x2000 with ID byte 2 at 0x2FFF (calibration/protected page marker).
        radioFlash[0x2FFF] = 0x02
        // Distinct calibration data at 0xA7000.
        for (i in 0 until Dm32Protocol.PAGE_SIZE) radioFlash[0xA7000 + i] = ((i * 7) and 0xFF).toByte()

        val matchingBackup = radioFlash.copyOf()
        val writtenAddrs = mutableListOf<Int>()
        fun fakeRestoreRadio(flash: ByteArray) = FakeSerialPort { w ->
            when {
                w[0] == 0x52.toByte() && w.size == 6 -> {
                    val a = (w[1].toInt() and 0xFF) or ((w[2].toInt() and 0xFF) shl 8) or ((w[3].toInt() and 0xFF) shl 16)
                    val n = (w[4].toInt() and 0xFF) or ((w[5].toInt() and 0xFF) shl 8)
                    w.copyOfRange(0, 6).also { it[0] = 0x57 } + flash.copyOfRange(a, a + n)
                }
                w.size == 6 + Dm32Protocol.PAGE_SIZE -> {
                    val a = (w[1].toInt() and 0xFF) or ((w[2].toInt() and 0xFF) shl 8) or ((w[3].toInt() and 0xFF) shl 16)
                    writtenAddrs += a
                    ack
                }
                else -> ByteArray(0)
            }
        }

        Dm32Session(fakeRestoreRadio(radioFlash), FlashWorkflowState()) { }.restore(
            matchingBackup, FirmwareImage.sha256Hex(matchingBackup),
        )
        assertTrue("page 0 must be skipped", 0x0000 !in writtenAddrs)
        assertTrue("page with ID byte 2 at +0xFFF must be skipped", 0x2000 !in writtenAddrs)
        assertTrue("factory calibration page 0xA7000 must be skipped", 0xA7000 !in writtenAddrs)
        assertTrue("ordinary codeplug page must be written", 0x1000 in writtenAddrs)

        // Different radio calibration at 0xA7000: restore must stop before writing any page.
        val otherBackup = radioFlash.copyOf().also { it[0xA7000] = (it[0xA7000].toInt() xor 0xFF).toByte() }
        writtenAddrs.clear()
        assertThrows(IllegalStateException::class.java) {
            Dm32Session(fakeRestoreRadio(radioFlash), FlashWorkflowState()) { }.restore(
                otherBackup, FirmwareImage.sha256Hex(otherBackup),
            )
        }
        assertTrue("no page may be written on calibration mismatch", writtenAddrs.isEmpty())
    }

    @Test fun backupWithContactsAppendsBothSectors() {
        val flash = ByteArray(2 * Dm32Protocol.PAGE_SIZE)
        val contacts = ByteArray(Dm32Protocol.CONTACTS_SIZE) { (it % 251).toByte() }
        val port = FakeSerialPort { w ->
            when {
                w.contentEquals("PSEARCH".toByteArray()) -> byteArrayOf(0x06) + "DP570UV".toByteArray()
                w.contentEquals("PASSSTA".toByteArray()) -> byteArrayOf(0x50, 0, 0)
                w.contentEquals("SYSINFO".toByteArray()) -> ack
                w[0] == 0x56.toByte() -> ByteArray(11)
                w.size == 12 && w[4] == 0x0C.toByte() -> ack
                w.size == 1 && w[0] == 0x02.toByte() -> ByteArray(8) { 0xFF.toByte() }
                w.contentEquals(ack) -> ack
                w[0] == 0x52.toByte() && w.size == 6 -> {
                    val a = (w[1].toInt() and 0xFF) or ((w[2].toInt() and 0xFF) shl 8) or ((w[3].toInt() and 0xFF) shl 16)
                    val n = (w[4].toInt() and 0xFF) or ((w[5].toInt() and 0xFF) shl 8)
                    val src = if (a >= Dm32Protocol.CONTACTS_START) contacts else flash
                    val off = if (a >= Dm32Protocol.CONTACTS_START) a - Dm32Protocol.CONTACTS_START else a
                    w.copyOfRange(0, 6).also { it[0] = 0x57 } + src.copyOfRange(off, off + n)
                }
                else -> ByteArray(0)
            }
        }
        val got = Dm32Session(port, FlashWorkflowState()) { }.let { it.enterProgram(); it.backup(flash.size, includeContacts = true) }
        assertEquals(flash.size + Dm32Protocol.CONTACTS_SIZE, got.size)
        assertArrayEquals(contacts, got.copyOfRange(flash.size, got.size))
    }

    @Test fun restoreWritesBothContactSectorsAfterTheCodeplug() {
        val contacts = ByteArray(Dm32Protocol.CONTACTS_SIZE) { (it % 7).toByte() }
        val data = ByteArray(FlasherController.BACKUP_END) + contacts
        val written = mutableListOf<Pair<Int, ByteArray>>()
        val port = FakeSerialPort { w ->
            when {
                w[0] == 0x52.toByte() && w.size == 6 -> {
                    val n = (w[4].toInt() and 0xFF) or ((w[5].toInt() and 0xFF) shl 8)
                    w.copyOfRange(0, 6).also { it[0] = 0x57 } + ByteArray(n)
                }
                w.size == 6 + Dm32Protocol.PAGE_SIZE -> {
                    val a = (w[1].toInt() and 0xFF) or ((w[2].toInt() and 0xFF) shl 8) or ((w[3].toInt() and 0xFF) shl 16)
                    written += a to w.copyOfRange(6, w.size)
                    ack
                }
                else -> ByteArray(0)
            }
        }
        Dm32Session(port, FlashWorkflowState()) { }.restore(
            data, FirmwareImage.sha256Hex(data), allowCalibrationMismatch = true, contacts = true,
        )
        val addrs = written.map { it.first }
        assertTrue("the first contacts sector is written", Dm32Protocol.CONTACTS_START in addrs)
        assertTrue("the second contacts sector is written", Dm32Protocol.CONTACTS_START + Dm32Protocol.PAGE_SIZE in addrs)
        val contactPages = written.filter { it.first >= Dm32Protocol.CONTACTS_START }
        assertEquals(2, contactPages.size)
        assertArrayEquals(contacts.copyOfRange(0, Dm32Protocol.PAGE_SIZE), contactPages[0].second)
        assertArrayEquals(contacts.copyOfRange(Dm32Protocol.PAGE_SIZE, Dm32Protocol.CONTACTS_SIZE), contactPages[1].second)
    }
}

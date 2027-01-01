package com.billmongan.galena.flasher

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

/**
 * Drives the DM-32 loader (flash) and programming mode (backup, restore) over a [SerialPort],
 * following tools/flasher-template.html and tools/dm32-backup.html. Flashing is allowed only
 * when [workflow] holds a completed backup and a verified image.
 */
class Dm32Session(
    private val port: SerialPort,
    private val workflow: FlashWorkflowState,
    private val pause: (Long) -> Unit = { Thread.sleep(it) },
) {
    private fun exchange(send: ByteArray?, want: ByteArray, timeoutMs: Long): Boolean {
        port.drop()
        if (send != null) port.write(send)
        return port.read(want.size, timeoutMs).contentEquals(want)
    }

    private fun word(text: String, replyLen: Int): ByteArray {
        port.drop()
        port.write(text.toByteArray(Charsets.US_ASCII))
        return port.read(replyLen, 1000)
    }

    /** Puts a radio running Baofeng firmware into programming mode (needed before [backup] and [restore]). */
    fun enterProgram() {
        pause(400); port.drop(); pause(200)
        val search = word("PSEARCH", 8)
        check(search.isNotEmpty() && search[0] == Dm32Protocol.CMD_ACK) { "no radio answered" }
        pause(50)
        val pass = word("PASSSTA", 3)
        check(!(pass.size == 3 && pass[0] == 0x50.toByte() && (pass[1].toInt() != 0 || pass[2].toInt() != 0))) {
            "the radio has a programming password set"
        }
        pause(50)
        check(word("SYSINFO", 1).contentEquals(byteArrayOf(Dm32Protocol.CMD_ACK))) { "no system info answer" }
        pause(50)
        port.drop(); port.write(byteArrayOf(0x56, 0, 0, 0, 0x0A)); port.read(11, 800)
        pause(50)
        check(exchange(byteArrayOf(-1, -1, -1, -1, 0x0C) + "PROGRAM".toByteArray(Charsets.US_ASCII), byteArrayOf(Dm32Protocol.CMD_ACK), 1500)) {
            "the radio did not enter programming mode"
        }
        pause(50)
        port.drop(); port.write(byteArrayOf(0x02)); port.read(8, 1500)
        pause(50)
        check(exchange(byteArrayOf(Dm32Protocol.CMD_ACK), byteArrayOf(Dm32Protocol.CMD_ACK), 1500)) { "programming mode handshake failed" }
    }

    /** Reads the first [end] bytes of flash into a backup and records its SHA-256 in the workflow. With
     * [includeContacts] the two Galena contact sectors follow the codeplug image, so a restore can put them back. */
    fun backup(end: Int, readSize: Int = Dm32Protocol.BLOCK_SIZE, includeContacts: Boolean = false): ByteArray {
        val total = end + if (includeContacts) Dm32Protocol.CONTACTS_SIZE else 0
        val out = ByteArray(total)
        workflow.beginBackup(total)
        try {
            var addr = 0
            while (addr < end) {
                val n = minOf(readSize, end - addr)
                readBlock(addr, n).copyInto(out, addr)
                addr += n
                workflow.recordBackupProgress(addr, total)
            }
            if (includeContacts) {
                for (i in 0 until Dm32Protocol.CONTACTS_PAGES) {
                    val a = Dm32Protocol.CONTACTS_START + i * Dm32Protocol.PAGE_SIZE
                    readBlock(a, Dm32Protocol.PAGE_SIZE).copyInto(out, end + i * Dm32Protocol.PAGE_SIZE)
                    workflow.recordBackupProgress(end + (i + 1) * Dm32Protocol.PAGE_SIZE, total)
                }
            }
        } catch (e: RuntimeException) {
            workflow.fail(e.message ?: "backup failed")
            throw e
        }
        workflow.completeBackup(out)
        return out
    }

    private fun readBlock(addr: Int, n: Int): ByteArray {
        repeat(3) {
            port.drop()
            port.write(Dm32Protocol.buildReadFrame(addr, n))
            val r = port.read(n + 6, 3000L + n * 3)
            if (r.size == n + 6) {
                runCatching { return Dm32Protocol.parseReadResponse(r, addr, n) }
            }
            pause(300)
        }
        throw IllegalStateException("read failed at 0x${addr.toString(16)}")
    }

    /**
     * Writes the codeplug pages of [backup] back (never page 0, never the factory calibration page at
     * 0xA7000, and never any page whose ID byte at page+0xFFF is 2), 4 KB each.
     * When [backup] includes 0xA7000, compares the connected radio's calibration page against [backup]
     * and refuses if they differ unless [allowCalibrationMismatch] is true.
     * [expectedSha256] must match the backup bytes.
     */
    fun restore(backup: ByteArray, expectedSha256: String, allowCalibrationMismatch: Boolean = false, contacts: Boolean = false) {
        val total = workflow.startRestore(backup, expectedSha256)
        try {
            val calEnd = Dm32Protocol.CALIBRATION_PAGE_ADDR + Dm32Protocol.PAGE_SIZE
            if (!allowCalibrationMismatch && backup.size >= calEnd) {
                val liveCal = ByteArray(Dm32Protocol.PAGE_SIZE)
                var off = 0
                while (off < Dm32Protocol.PAGE_SIZE) {
                    readBlock(Dm32Protocol.CALIBRATION_PAGE_ADDR + off, Dm32Protocol.BLOCK_SIZE).copyInto(liveCal, off)
                    off += Dm32Protocol.BLOCK_SIZE
                }
                val backupCal = backup.copyOfRange(Dm32Protocol.CALIBRATION_PAGE_ADDR, calEnd)
                check(liveCal.contentEquals(backupCal)) {
                    "connected radio calibration does not match backup; refusing to restore"
                }
            }
            for (page in 1 until total) {
                val addr = page * Dm32Protocol.PAGE_SIZE
                if (addr >= Dm32Protocol.CODEPLUG_END) break
                if (addr == Dm32Protocol.CALIBRATION_PAGE_ADDR) continue
                val pageId = readBlock(addr + Dm32Protocol.PAGE_SIZE - 1, 1)[0]
                if (pageId == Dm32Protocol.CALIBRATION_PAGE_ID) continue
                writeRestorePage(addr, backup.copyOfRange(addr, addr + Dm32Protocol.PAGE_SIZE))
            }
            if (contacts) {
                val off = backup.size - Dm32Protocol.CONTACTS_SIZE
                for (i in 0 until Dm32Protocol.CONTACTS_PAGES) {
                    writeRestorePage(
                        Dm32Protocol.CONTACTS_START + i * Dm32Protocol.PAGE_SIZE,
                        backup.copyOfRange(off + i * Dm32Protocol.PAGE_SIZE, off + (i + 1) * Dm32Protocol.PAGE_SIZE),
                    )
                }
            }
        } catch (e: RuntimeException) {
            workflow.fail(e.message ?: "restore failed")
            throw e
        }
        workflow.reset()
    }

    /** Writes one 4 KB restore page, retrying a lost ACK three times. */
    private fun writeRestorePage(addr: Int, bytes: ByteArray) {
        val frame = Dm32Protocol.buildRestorePageFrame(addr, bytes)
        var ok = false
        for (t in 1..3) {
            port.drop(); port.write(frame)
            ok = port.read(1, 4000).contentEquals(byteArrayOf(Dm32Protocol.CMD_ACK))
            if (ok) break
            pause(300)
        }
        check(ok) { "the radio stopped taking pages at 0x${addr.toString(16)}" }
    }

    /** Flashes the verified image named [name] to a radio in update mode. Needs a completed backup first. */
    fun flash(name: String) {
        check(workflow.canFlash) { "Mandatory backup and a verified image are required before flashing" }
        val image = workflow.verifiedImage!!
        try {
            check(hello()) { "no radio in update mode answered" }
            check(exchange(byteArrayOf(0x4D, 0, 0, 0, 1), byteArrayOf(0x4D, 1, 9), 1500)) { "unexpected loader mode reply" }
            port.drop(); port.write(byteArrayOf(Dm32Protocol.CMD_ACK))
            check(String(port.read(9, 1500), Charsets.US_ASCII) == Dm32Protocol.MODEL_TAG) { "the radio is not a DM-32" }
            check(exchange(byteArrayOf(0x45, 0, 0, 0, 0), byteArrayOf(Dm32Protocol.CMD_ACK), 1500)) { "loader refused start" }
            check(exchange(byteArrayOf(0x31), byteArrayOf(Dm32Protocol.CMD_READY), 2000)) { "loader not ready" }
            check(exchange(byteArrayOf(0x01), byteArrayOf(Dm32Protocol.CMD_READY), 2000)) { "loader wants no header" }
            val total = workflow.startFlash()
            check(exchange(Dm32Protocol.buildHeaderPacket(name, image.payload.size), byteArrayOf(Dm32Protocol.CMD_ACK), 20000)) {
                "erase failed"
            }
            for (k in 0 until total) {
                val from = k * Dm32Protocol.BLOCK_SIZE
                val packet = Dm32Protocol.buildDataBlockPacket(
                    k, image.payload.copyOfRange(from, minOf(from + Dm32Protocol.BLOCK_SIZE, image.payload.size)),
                )
                var ok = false
                for (t in 1..3) {
                    if (!exchange(byteArrayOf(Dm32Protocol.CMD_DATA), byteArrayOf(Dm32Protocol.CMD_READY), 3000)) continue
                    ok = exchange(packet, byteArrayOf(Dm32Protocol.CMD_ACK), 5000)
                    if (ok) break
                }
                check(ok) { "block ${k + 1} was not accepted" }
                workflow.recordFlashBlock(k + 1)
            }
            port.drop(); port.write(byteArrayOf(Dm32Protocol.CMD_EOT))
            workflow.completeFlash()
        } catch (e: RuntimeException) {
            workflow.fail(e.message ?: "flash failed")
            throw e
        }
    }

    private fun hello(): Boolean {
        pause(400); port.drop(); port.write(byteArrayOf(Dm32Protocol.CMD_HELLO))
        repeat(8) {
            val r = port.read(1, 1500)
            if (r.isEmpty()) return false
            if (r[0] == Dm32Protocol.CMD_ACK) return true
        }
        return false
    }
}

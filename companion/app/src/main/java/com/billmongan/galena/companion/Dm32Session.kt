package com.billmongan.galena.companion

/** The radio stopped answering a flash read: the cable is out or the radio left programming mode. */
class CableUnpluggedException : IllegalStateException(BackupController.CABLE_UNPLUGGED)

/** The radio answered a flash read with something that is not its response. */
class UnexpectedAnswerException : IllegalStateException(BackupController.UNEXPECTED_ANSWER)

/**
 * Drives the DM-32 programming mode over a [SerialPort], read only.
 *
 * This class deliberately has no restore, flash or page-write path: it only puts the radio into
 * programming mode and reads flash. The flasher app owns every write path.
 */
class Dm32Session(
    private val port: SerialPort,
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

    /** Puts a radio running Baofeng firmware into programming mode (needed before [backup]). */
    fun enterProgram() {
        pause(400); port.drop(); pause(200)
        val search = word("PSEARCH", 8)
        check(search.size == 8 && search[0] == Dm32Protocol.CMD_ACK) { "no radio answered" }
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

    /**
     * Reads the first [end] bytes of flash into a backup and reports progress as (done, total).
     * Read only: the only frames this sends are the programming-mode handshake and flash reads.
     */
    fun backup(
        end: Int,
        readSize: Int = Dm32Protocol.BLOCK_SIZE,
        onProgress: (done: Int, total: Int) -> Unit = { _, _ -> },
    ): ByteArray = backupFrom(0, end, readSize, onProgress)

    /** Reads `len` bytes from `addr`, in blocks, and reports progress as (done, total). */
    fun backupFrom(
        addr: Int,
        len: Int,
        readSize: Int = Dm32Protocol.BLOCK_SIZE,
        onProgress: (done: Int, total: Int) -> Unit = { _, _ -> },
    ): ByteArray {
        val out = ByteArray(len)
        var at = 0
        while (at < len) {
            val n = minOf(readSize, len - at)
            readBlock(addr + at, n).copyInto(out, at)
            at += n
            onProgress(at, len)
        }
        return out
    }

    private fun readBlock(addr: Int, n: Int): ByteArray {
        var sawBytes = false
        repeat(3) {
            port.drop()
            port.write(Dm32Protocol.buildReadFrame(addr, n))
            val r = port.read(n + 6, 3000L + n * 3)
            if (r.isNotEmpty()) sawBytes = true
            if (r.size == n + 6) {
                runCatching { return Dm32Protocol.parseReadResponse(r, addr, n) }
                    .onFailure { throw UnexpectedAnswerException() }
            }
            pause(300)
        }
        throw if (sawBytes) UnexpectedAnswerException() else CableUnpluggedException()
    }
}

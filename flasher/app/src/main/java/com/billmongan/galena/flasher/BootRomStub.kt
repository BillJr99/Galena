package com.billmongan.galena.flasher

import android.util.Base64
import java.security.MessageDigest

/**
 * The codec slot's boot ROM path, ported from tools/flasher-template.html's NoKeys. It loads a small
 * stub into the radio's RAM through the chip's serial boot ROM and writes only the codec slot, so a
 * codec can be side loaded without the PTT + SK1 update mode. The stub is RadioFoundry's universal
 * one, the same bytes the web page carries.
 */
class BootRomStub(private val port: SerialPort, private val pause: (Long) -> Unit = { Thread.sleep(it) }) : CodecPort {
    class NkError(message: String, val code: String = "nk") : IllegalStateException(message)

    private val s = Stream(port)
    private var retries = 6
    private var echo = false
    private var sectorOp = false
    private var v6: Hello? = null

    class Hello(val version: Int, val maxPayload: Int, val load: Int, val board: Int, val flags: Int)

    private fun log(t: String) {}

    private fun hex(b: ByteArray): String = b.joinToString("") { "%02x".format(it) }

    private fun sum8(b: ByteArray): Int = b.fold(0) { a, x -> (a + (x.toInt() and 0xFF)) and 0xFF }

    private fun be32(n: Int) = byteArrayOf(((n ushr 24) and 255).toByte(), ((n ushr 16) and 255).toByte(), ((n ushr 8) and 255).toByte(), (n and 255).toByte())
    private fun le32(n: Int) = byteArrayOf((n and 255).toByte(), ((n ushr 8) and 255).toByte(), ((n ushr 16) and 255).toByte(), ((n ushr 24) and 255).toByte())
    private fun be16(n: Int) = byteArrayOf(((n shr 8) and 255).toByte(), (n and 255).toByte())
    private fun u32le(b: ByteArray, o: Int): Long = ((b[o].toLong() and 255) or ((b[o + 1].toLong() and 255) shl 8) or ((b[o + 2].toLong() and 255) shl 16) or ((b[o + 3].toLong() and 255) shl 24)) and 0xFFFFFFFFL
    private fun u32be(b: ByteArray, o: Int): Long = (((b[o].toLong() and 255) shl 24) or ((b[o + 1].toLong() and 255) shl 16) or ((b[o + 2].toLong() and 255) shl 8) or (b[o + 3].toLong() and 255)) and 0xFFFFFFFFL
    private fun concat(vararg p: ByteArray): ByteArray { var n = 0; for (x in p) n += x.size; val o = ByteArray(n); var k = 0; for (x in p) { x.copyInto(o, k); k += x.size }; return o }
    private fun find(b: ByteArray, pat: ByteArray): Int { outer@ for (i in 0..b.size - pat.size) { for (k in pat.indices) if (b[i + k] != pat[k]) continue@outer; return i }; return -1 }
    private fun gaveUp(b: ByteArray, sent: ByteArray? = null): Boolean {
        // the boot ROM's sign-off: 00 10 00 03 (Baofeng's bootloader address)
        if (b.size >= 4 && b[b.size - 4] == 0x00.toByte() && b[b.size - 3] == 0x10.toByte() && b[b.size - 2] == 0x00.toByte() && b[b.size - 1] == 0x03.toByte()) return true
        return false
    }

    /** Reads up to n bytes, waiting until n or the timeout. */
    private fun readExact(n: Int, timeout: Long): ByteArray {
        val until = System.currentTimeMillis() + timeout
        while (s.buf.size < n && System.currentTimeMillis() < until) pause(1)
        return s.take(minOf(n, s.buf.size))
    }

    /** Sends the reply that keeps the boot ROM waiting, and waits for its greeting. */
    fun waitForRom(timeout: Long): Boolean {
        val until = System.currentTimeMillis() + timeout
        s.clear()
        var next = 0L
        var heard = 0L
        while (System.currentTimeMillis() < until) {
            if (System.currentTimeMillis() >= next) { next = System.currentTimeMillis() + ROM_REPEAT; s.write(ROM_REPLY) }
            val b = s.buf
            val at = find(b, ROM_HELLO)
            if (at >= 0) { s.take(at + ROM_HELLO.size); heard = System.currentTimeMillis(); pause(1); continue }
            if (find(b, ROM_NAK) >= 0 || (heard > 0L && System.currentTimeMillis() - heard >= ROM_REPEAT_AFTER)) { s.take(b.size); return true }
            if (heard == 0L && b.size >= 4 && gaveUp(b)) { s.take(b.size); throw NkError("the radio started its firmware", "rom-booted") }
            if (b.size > 64) s.take(b.size - 3)
            pause(1)
        }
        throw NkError("the radio wasn't switched on, or its boot ROM didn't answer", "rom-none")
    }

    private fun romAck(sent: ByteArray, timeout: Long): Boolean {
        val until = System.currentTimeMillis() + timeout
        while (true) {
            val b = s.buf
            val n = minOf(b.size, sent.size)
            var echo = n > 0
            for (k in 0 until n) if (b[k] != sent[k]) { echo = false; break }
            if (echo && b.size >= sent.size && !(b.size >= 4 && ROM_ACK.indices.all { b[it] == ROM_ACK[it] })) { s.take(sent.size); this.echo = true; continue }
            val ends = { pat: ByteArray -> b.size >= 4 && (0..3).all { b[b.size - 4 + it] == pat[it] } }
            if (ends(ROM_ACK) && !(echo && b.size < sent.size)) { s.take(b.size); return true }
            if (!echo && gaveUp(b, sent)) { s.take(minOf(16, b.size)); return false }
            if (!echo && ends(ROM_NAK)) { s.take(minOf(16, b.size)); return false }
            if (System.currentTimeMillis() >= until) { s.take(minOf(16, b.size)); return false }
            pause(1)
        }
    }

    /** The stub image, checked against its SHA-256. */
    fun stubImage(): ByteArray {
        val b = Base64.decode(STUB_B64, Base64.DEFAULT)
        val sha = MessageDigest.getInstance("SHA-256").digest(b).joinToString("") { "%02x".format(it) }
        if (sha != STUB_SHA) throw NkError("the loader in this app is damaged")
        return b
    }

    /** Loads the stub through the boot ROM and starts it. */
    fun loadThroughRom(img: ByteArray, load: Int) {
        s.write(ROM_REPLY)
        pause(50)
        var reply = s.take(s.buf.size)
        var quiet = 0
        val until = System.currentTimeMillis() + 1500
        while (quiet < 100 && System.currentTimeMillis() < until) { pause(10); if (s.buf.size > 0) { reply = concat(reply, s.take(s.buf.size)); quiet = -10 }; quiet += 10 }
        if (gaveUp(reply)) throw NkError("the radio's boot ROM stopped waiting", "rom-late")
        val padded = ByteArray(((img.size + ROM_BLOCK - 1) / ROM_BLOCK) * ROM_BLOCK).also { it.fill(0xFF.toByte()) }
        img.copyInto(padded, 0)
        val blocks = padded.size / ROM_BLOCK
        for (i in 0 until blocks) {
            val payload = concat(be32(load + i * ROM_BLOCK), byteArrayOf(0, 0, 0, 0x40), padded.copyOfRange(i * ROM_BLOCK, (i + 1) * ROM_BLOCK))
            var ok = false
            for (attempt in 0 until 3) {
                s.clear(); val frame = romCmd(0x18, payload); s.write(frame)
                ok = romAck(frame, 1000)
                if (ok) break
            }
            if (!ok) throw NkError("the boot ROM didn't take the loader (block $i)", "rom-block")
        }
        s.clear(); val go = romCmd(0x1B, be32(load)); s.write(go)
        if (!romAck(go, 1000)) throw NkError("the boot ROM didn't start the loader", "rom-block")
        helloWithin(3000)
    }

    private fun romCmd(op: Int, payload: ByteArray): ByteArray =
        concat(byteArrayOf(0x02, op.toByte(), (payload.size shr 8).toByte(), (payload.size and 255).toByte(), sum8(payload).toByte(), 0x03), payload)

    /** One stub request: 02 op len(2) chk 03 payload -> 02 OK len(2) chk 03 body. */
    private fun request(op: Int, payload: ByteArray = ByteArray(0), timeout: Long = 1000): ByteArray {
        val frame = romCmd(op, payload)
        var why = ""
        for (attempt in 0..retries) {
            s.clear(); s.write(frame)
            val hdr = readExact(6, timeout)
            if (hdr.size != 6 || hdr[0] != 0x02.toByte() || hdr[5] != 0x03.toByte()) why = "no or malformed reply"
            else {
                val n = ((hdr[2].toInt() and 255) shl 8) or (hdr[3].toInt() and 255)
                val body = readExact(n, 500 + n * 0.2.toLong())
                if (body.size != n) why = "short reply"
                else if (sum8(body) != hdr[4].toInt() and 0xFF) why = "reply checksum"
                else if ((hdr[1].toInt() and 0xFF) == OK) return body
                else if ((hdr[1].toInt() and 0xFF) == BADSUM) why = "the radio saw a bad checksum"
                else throw NkError("loader op 0x${op.toString(16)} refused: status 0x${(hdr[1].toInt() and 0xFF).toString(16)}")
            }
            if (attempt < retries) pause(20)
        }
        throw NkError("op 0x${op.toString(16)}: no clean reply ($why)")
    }

    private fun sendNoReply(op: Int, payload: ByteArray) {
        s.clear(); s.write(romCmd(op, payload)); pause(50)
    }

    private fun hello(): Hello {
        val r = request(0x01, ByteArray(0))
        if (String(r, 0, 6) != "C7STUB") throw NkError("unexpected hello")
        val version = r[6].toInt() and 0xFF
        val maxPayload = ((r[7].toInt() and 255) shl 8) or (r[8].toInt() and 255)
        sectorOp = version >= WRITE_VERSION
        val v = if (r.size >= 43 && version >= 6) Hello(version, maxPayload, u32be(r, 9).toInt(), r[17].toInt() and 0xFF, r[18].toInt() and 0xFF) else null
        v6 = v
        return Hello(version, maxPayload, v?.load ?: 0, v?.board ?: 0, v?.flags ?: 0)
    }

    private fun helloWithin(ms: Long) {
        val until = System.currentTimeMillis() + ms
        while (true) { try { hello(); return } catch (e: Exception) { if (System.currentTimeMillis() > until) throw NkError("the loader started but doesn't answer") } }
    }

    private fun peek(addr: Int, n: Int): ByteArray = request(0x02, concat(be32(addr), be16(n)))
    private fun poke(addr: Int, data: ByteArray): ByteArray = request(0x03, concat(be32(addr), data))

    /** The board profile; the stub writes nothing before this. */
    fun configure() {
        val v = v6 ?: throw NkError("an older loader: not used")
        val t0 = System.currentTimeMillis(); val v0 = u32le(peek(TIMER2_VALUE, 4), 0); pause(300)
        val t1 = System.currentTimeMillis(); val v1 = u32le(peek(TIMER2_VALUE, 4), 0)
        var hz = ((v0 - v1) and 0xFFFFFFFFL) / (t1 - t0) * 1000
        if (hz <= 1_000_000 || hz >= 400_000_000) throw NkError("the radio's timer rate can't be right: nothing written")
        hz = (hz / 1_000_000) * 1_000_000
        request(0x0D, concat(be32(hz.toInt()), be32(hz.toInt()), byteArrayOf(255.toByte(), 255.toByte(), 33, 32, BOARD_ID.toByte(), 0, 3, 0)))
        helloWithin(3000)
    }

    /** The bootloader's model string, read from the first 48 KB. */
    fun model(): Boolean {
        val want = "BFUV32-V2".toByteArray(Charsets.US_ASCII)
        var tail = ByteArray(0)
        var a = 0
        while (a < APP_START) {
            val b = concat(tail, spi(byteArrayOf(0x03, ((a shr 16) and 255).toByte(), ((a shr 8) and 255).toByte(), (a and 255).toByte()), 1024))
            val at = find(b, want)
            if (at >= 0) return true
            tail = b.copyOfRange(b.size - (want.size - 1), b.size)
            a += 1024
        }
        return false
    }

    private fun spi(tx: ByteArray, rxLen: Int): ByteArray {
        val r = request(0x05, concat(be32(SSI_PROG), byteArrayOf(1, 0), be16(tx.size), be16(rxLen), tx))
        if (r.size != rxLen) throw NkError("SPI reply length")
        return r
    }

    private fun isBlank(b: ByteArray): Boolean = b.all { it == 0xFF.toByte() }

    private fun crc32(b: ByteArray): Long {
        var c = 0xFFFFFFFFL
        for (x in b) { c = (c xor (x.toLong() and 0xFF)) and 0xFFFFFFFFL; repeat(8) { c = if ((c and 1L) != 0L) (c shr 1) xor 0xEDB88320L else c shr 1 } }
        return (c.inv() and 0xFFFFFFFFL)
    }

    private fun sums(addr: Int, count: Int): List<Long> {
        val r = request(0x07, concat(be32(SSI_PROG), byteArrayOf(1, 0), be32(addr), be16(count)), (1000 + count * 150).toLong())
        if (r.size != count * 5) throw NkError("sector sums reply length")
        return (0 until count).map { u32le(r, it * 5) }
    }

    /** The sector addresses where the flash differs from data, by the radio's own CRC-32s. */
    private fun verify(data: ByteArray, start: Int): List<Int> {
        val bad = mutableListOf<Int>()
        var w = start
        while (w < start + data.size) {
            val count = minOf(WINDOW, (start + data.size - w) / SECTOR)
            val s = sums(w, count)
            for (i in 0 until count) {
                val off = w + i * SECTOR - start
                if (crc32(data.copyOfRange(off, off + SECTOR)) != s[i]) bad.add(w + i * SECTOR)
            }
            w += WINDOW * SECTOR
        }
        return bad
    }

    private fun writeSector(addr: Int, data: ByteArray) {
        if (!sectorOp) throw NkError("an older loader: not used")
        val payload = concat(be32(SSI_PROG), byteArrayOf(1, 0), be32(addr), if (isBlank(data)) ByteArray(0) else data)
        request(0x0E, payload, (4000 + payload.size * 10 * 1000 / 115200).toLong())
    }

    /** Writes whole sectors, each read back by CRC, and a CRC pass over everything at the end. */
    override fun writeProgram(data: ByteArray, start: Int): Int {
        require(start % SECTOR == 0 && data.size % SECTOR == 0 && data.isNotEmpty()) { "writes are whole 4 KB sectors" }
        if (start < APP_START || start + data.size > APP_END) throw NkError("refusing to write outside the application area")
        val todo = verify(data, start).toMutableList()
        val order = todo.filter { it != APP_START }.toMutableList()
        if (todo.contains(APP_START)) order.add(APP_START)
        var done = 0
        for (a in order) {
            val sec = data.copyOfRange(a - start, a - start + SECTOR)
            var ok = false
            for (attempt in 1..3) {
                writeSector(a, sec)
                val crc = sums(a, 1)[0]
                if (crc == crc32(sec)) { ok = true; break }
            }
            if (!ok) throw NkError("0x${a.toString(16)}: the sector reads back wrong after 3 writes")
            done++
        }
        return done
    }

    fun resetChip() {
        poke(WDT_LOCK, be32(WDT_KEY)); poke(WDT_EN, le32(0)); poke(WDT_LOCK, le32(0))
        poke(QUAD_ENABLE, le32(0)); poke(LCSFC_BAUDR, le32(4))
        sendNoReply(0x03, concat(be32(SYS_SOFT_RSTN), le32(0)))
    }

    /** Loads the stub and checks the radio is a DM-32. */
    override fun start(): Boolean {
        waitForRom(90000)
        loadThroughRom(stubImage(), LOAD)
        configure()
        return model()
    }

    override fun readSectors(addr: Int, count: Int): ByteArray {
        val out = ByteArray(count * SECTOR)
        for (i in 0 until count) {
            val a = addr + i * SECTOR
            val r = spi(byteArrayOf(0x03, ((a shr 16) and 255).toByte(), ((a shr 8) and 255).toByte(), (a and 255).toByte()), SECTOR)
            r.copyInto(out, i * SECTOR)
        }
        return out
    }

    /** This radio's calibration ID, read from the factory page through the stub. 0 when it can't be read. */
    override fun radioId(): Long = CodecModule.radioId(readSectors(CodecModule.CAL_PAGE, 1))

    companion object {
        const val SECTOR = 4096
        const val PAGE = 256
        const val WINDOW = 16
        const val ROM_BLOCK = 256
        const val OK = 0x05
        const val BADSUM = 0x0A
        const val WRITE_VERSION = 7
        const val SSI_PROG = 0x04000000
        const val QUAD_ENABLE = 0x1100005C
        const val LCSFC_BAUDR = 0x11000030
        const val SYS_SOFT_RSTN = 0x11000000
        const val TIMER2_VALUE = 0x14000018
        const val WDT_LOCK = 0x14010000
        const val WDT_EN = 0x14010010
        const val WDT_KEY = 0x5ADA7200
        const val APP_START = 0xC000
        const val APP_END = 0x100000
        const val LOAD = 0x10000
        const val BOARD_ID = 1
        val ROM_HELLO = byteArrayOf(0x02, 0x24, 0x00, 0x03)
        val ROM_ACK = byteArrayOf(0x02, 0x05, 0x00, 0x03)
        val ROM_REPLY = byteArrayOf(0x02, 0x14, 0x00, 0x03)
        val ROM_NAK = byteArrayOf(0x02, 0x0A, 0x00, 0x03)
        const val ROM_REPEAT = 30L
        const val ROM_REPEAT_AFTER = 150L
        const val STUB_SHA = "eae5b98615d67ba465061c84a5fb209a902333dc700671ce4ca69a05eb4aaee9"
        val STUB_B64 = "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"
    }
}

/** The cable as the stub reads it: a buffer of what came back, take(n), clear() and write(bytes). */
private class Stream(private val port: SerialPort) {
    var buf: ByteArray = ByteArray(0)
    fun take(n: Int): ByteArray {
        val more = port.read(4096, 20)
        if (more.isNotEmpty()) buf = buf + more
        val out = buf.copyOfRange(0, minOf(n, buf.size))
        buf = buf.copyOfRange(out.size, buf.size)
        return out
    }
    fun clear() { port.drop(); buf = ByteArray(0) }
    fun write(d: ByteArray) { port.write(d) }
}

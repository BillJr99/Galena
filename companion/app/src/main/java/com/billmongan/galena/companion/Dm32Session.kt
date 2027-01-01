package com.billmongan.galena.companion

/** The radio stopped answering a flash read: the cable is out or the radio left programming mode. */
class CableUnpluggedException : IllegalStateException(BackupController.CABLE_UNPLUGGED)

/** The radio answered a flash read with something that is not its response. */
class UnexpectedAnswerException : IllegalStateException(BackupController.UNEXPECTED_ANSWER)

/** A street-map read the person cancelled from the screen. */
class MapReadCancelledException : RuntimeException("the street-map read was cancelled")

/**
 * A PC-link answer that does not fit the screen that asked. [screen] is in every message, so a short,
 * stalled or refused read is told apart by name rather than as a generic failure.
 */
class RadioReadException(val screen: String, message: String) : IllegalStateException(message)

/** Longest payload a PC-link request may carry (`src/port.c` `pc_byte`). */
internal const val PC_MAX_PAYLOAD = 1090

/** Longest payload the radio's `reply()` puts in a PC-link answer (`src/port.c`). */
internal const val PC_MAX_REPLY = 1030

/** `sizeof(saved_t)`, the settings block the `R` command reads (`src/settings.h`). */
internal const val SETTINGS_BYTES = 2120

/** Sectors each `r` area has, keyed by the area id in `src/pcread.h`. */
internal val PC_AREA_SECTORS = mapOf(0 to 40, 1 to 1912, 2 to 48, 3 to 1, 4 to 176)

/** N6: the map image cap (sectors 0..174) and the whole saved area (mark sector included). */
internal const val MAP_MAX = 0xAF000
internal const val MAP_SAVE_MAX = 0xB0000
internal const val MAP_FLAG_SECTOR = MAP_SAVE_MAX / 4096 - 1

/** Sectors in the channel area, the only area `h` answers for (`src/flash.h`). */
internal const val CH_SECTORS = 48

/** The model string a DM-32UV's `PSEARCH` answer carries after its ACK (`tools/dm32-backup.html`). */
internal const val RADIO_MODEL = "DP570UV"

/** Payloads of the fixed-length PC-link answers (`src/port.c`). */
internal const val IDENTITY_BYTES = 40
internal const val STATUS_BYTES = 64
internal const val HOLDS_BYTES = 16
internal const val PART_BYTES = 1024

/** Longest settings read the firmware accepts, and the longest `k`/`c` answer it sends. */
internal const val SETTINGS_MAX_READ = 512
internal const val ZONES_MAX_BYTES = 3 + 22 * 46
internal const val CHANNELS_MAX_BYTES = 4 + 40 * 25

/** The `h` answer for the channel area: a zero byte, the sector count, then a CRC-32 each. */
internal const val CRCS_BYTES = 2 + 4 * CH_SECTORS

/** The `v` bench telemetry record (`src/bench.h`, docs/BENCH-TELEMETRY.md). */
internal const val BENCH_TELEMETRY_BYTES = 16

/**
 * Drives the DM-32 programming mode over a [SerialPort]. Read only: it puts the radio into programming
 * mode and reads flash and the nine PC-link areas, including the N6 street-map area. It deliberately has
 * no loader, page-write, restore or map-write frame; the flasher and the offline web page own writes.
 */
class Dm32Session(
    private val port: SerialPort,
    private val pause: (Long) -> Unit = { Thread.sleep(it) },
) {
    /**
     * True only inside a confirmed map load ([mapWrite] / [mapPutBack]). The PC-link allowlist in
     * [pcAsk] admits `n`/`m`/`p` just then, so a write command cannot leave the session any other way.
     */
    private var mapArmed = false

    /** Runs [block] with the map write commands admitted. */
    private fun <T> mapConfirmed(block: () -> T): T {
        val was = mapArmed
        mapArmed = true
        try {
            return block()
        } finally {
            mapArmed = was
        }
    }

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

    /** A PC-link request frame: `AB CD cmd len(2, LE) payload sum`, the checksum over bytes 2..payload. */
    internal fun buildPcFrame(cmd: Char, payload: ByteArray): ByteArray {
        require(payload.size <= PC_MAX_PAYLOAD) { "PC-link payload is too long" }
        val out = ByteArray(6 + payload.size)
        out[0] = 0xAB.toByte(); out[1] = 0xCD.toByte(); out[2] = cmd.code.toByte()
        out[3] = (payload.size and 0xFF).toByte(); out[4] = (payload.size shr 8 and 0xFF).toByte()
        payload.copyInto(out, 5)
        var sum = (out[2].toInt() and 0xFF) + (out[3].toInt() and 0xFF) + (out[4].toInt() and 0xFF)
        for (b in payload) sum += b.toInt() and 0xFF
        out[5 + payload.size] = (sum and 0xFF).toByte()
        return out
    }

    /**
     * Sends one read-only PC-link request and checks its answer (`src/port.c` `pc_byte`/`reply`). [screen]
     * names the screen in every failure. With [expectLen] the payload must be exactly that long; without it,
     * [maxLen] caps a variable answer. Returns the payload, never the framing.
     */
    internal fun pcAsk(
        screen: String,
        cmd: Char,
        payload: ByteArray = ByteArray(0),
        expectLen: Int? = null,
        maxLen: Int = PC_MAX_REPLY,
        timeoutMs: Long = 3000,
    ): ByteArray {
        // The read-only invariant, enforced at runtime: the nine read commands plus the bench telemetry
        // record, and the map write commands only while a confirmed load has armed them (`docs/APRS-MAP.md`).
        require(cmd in "ISRNkcLrhv" || (mapArmed && cmd in "nmp")) { "the companion never sends the $cmd command" }
        if (cmd == 'v') require(payload.isEmpty()) { "v takes no payload" }
        port.drop()
        port.write(buildPcFrame(cmd, payload))
        // The answer header is five bytes (`src/port.c` reply): AB CD cmd|0x80 len(2, LE), then the
        // payload and one checksum byte. Reading six here would swallow the first payload byte.
        val head = port.read(5, timeoutMs)
        if (head.size < 5) {
            throw RadioReadException(screen, "$screen answer was ${head.size} bytes, expected ${expectLen ?: "at most $maxLen"}")
        }
        if ((head[0].toInt() and 0xFF) != 0xAB || (head[1].toInt() and 0xFF) != 0xCD) {
            throw RadioReadException(screen, "$screen answer was not a PC-link answer")
        }
        if (head[2] != (cmd.code or 0x80).toByte()) {
            throw RadioReadException(screen, "$screen answer was for a different command")
        }
        val len = (head[3].toInt() and 0xFF) or ((head[4].toInt() and 0xFF) shl 8)
        // A refusal is one byte, 0. [expectLen] is compared after the body is read, so that a refusal is
        // named as a refusal and not as a wrong length; here the length is only bounded, before it is used.
        val cap = maxOf(maxLen, expectLen ?: 0)
        if (len < 1 || len > cap) {
            throw RadioReadException(screen, "$screen answer was $len bytes, expected at most $cap")
        }
        val body = port.read(len, timeoutMs)
        if (body.size != len) {
            throw RadioReadException(screen, "$screen answer was $len bytes, expected ${expectLen ?: "at most $maxLen"}")
        }
        if (len == 1 && expectLen != 1 && body[0] == 0.toByte()) {
            throw RadioReadException(screen, "$screen was refused by the radio")
        }
        if (expectLen != null && len != expectLen) {
            throw RadioReadException(screen, "$screen answer was $len bytes, expected $expectLen")
        }
        val sum = (head[2].toInt() and 0xFF) + (head[3].toInt() and 0xFF) + (head[4].toInt() and 0xFF) +
            body.sumOf { it.toInt() and 0xFF }
        val tail = port.read(1, timeoutMs)
        if (tail.size < 1) {
            throw RadioReadException(screen, "$screen answer had no checksum")
        }
        if ((sum and 0xFF) != (tail[0].toInt() and 0xFF)) {
            throw RadioReadException(screen, "$screen answer checksum did not match")
        }
        return body
    }

    /** Puts a radio running Baofeng firmware into programming mode (needed before [backup]). */
    fun enterProgram() {
        pause(400); port.drop(); pause(200)
        val search = word("PSEARCH", 8)
        check(search.size == 8 && search[0] == Dm32Protocol.CMD_ACK) { "no radio answered" }
        val model = String(search, 1, 7, Charsets.US_ASCII).filter { it in ' '..'~' }.ifEmpty { "unknown" }
        check(model == RADIO_MODEL) { "the radio is a $model, not a $RADIO_MODEL" }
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

    /** `I`: who the radio says it is, 40 bytes (`src/port.c`). Read only. */
    fun identity(): ByteArray = pcAsk("Identity", 'I', expectLen = IDENTITY_BYTES)

    /** `S`: the live status fields, 64 bytes (`src/port.c`). Read only. */
    fun status(): ByteArray = pcAsk("Status", 'S', expectLen = STATUS_BYTES)

    /**
     * `v`: the 16-byte bench telemetry record (`src/bench.h`, docs/BENCH-TELEMETRY.md). Read only, with
     * no payload, so the clear argument is never sent. Returns null when the firmware does not answer
     * with exactly 16 bytes, so an older firmware is told apart from a record that does not parse.
     */
    fun benchTelemetry(): ByteArray? {
        val b = try {
            pcAsk("Bench telemetry", 'v')
        } catch (e: RadioReadException) {
            if (e.message?.contains("refused") == true) return null
            throw e
        }
        return if (b.size == BENCH_TELEMETRY_BYTES) b else null
    }

    /** `R`: [len] bytes of the settings block at [offset]. The radio caps one read at 512 bytes. */
    fun settings(offset: Int, len: Int): ByteArray {
        // `offset <= SETTINGS_BYTES - len`, not `offset + len <= SETTINGS_BYTES`: the sum overflows for a
        // huge offset and would pass, sending the truncated low bytes instead of refusing.
        require(offset >= 0 && len > 0 && len <= SETTINGS_MAX_READ && offset <= SETTINGS_BYTES - len) {
            "that settings range is outside the block"
        }
        val payload = byteArrayOf(
            (offset and 0xFF).toByte(), (offset shr 8 and 0xFF).toByte(),
            (len and 0xFF).toByte(), (len shr 8 and 0xFF).toByte(),
        )
        return pcAsk("Settings block", 'R', payload, len)
    }

    /** `N`: what the radio holds, 16 bytes (`src/port.c`). Read only. */
    fun holds(): ByteArray = pcAsk("What the radio holds", 'N', expectLen = HOLDS_BYTES)

    /** `k`: the zones from [first] on; the radio decides how many fit one answer (`src/pcread.c`). */
    fun zones(first: Int): ByteArray {
        require(first >= 0) { "the first zone is negative" }
        // The frame carries the first zone in one byte; 300 would silently read zone 44.
        require(first <= 255) { "the first zone is outside 0..255" }
        return pcAsk("Zones", 'k', byteArrayOf((first and 0xFF).toByte()), maxLen = ZONES_MAX_BYTES)
    }

    /** `c`: a zone's channels from [first] on; the radio decides how many fit (`src/pcread.c`). */
    fun zoneChannels(zone: Int, first: Int): ByteArray {
        require(zone >= 0 && first >= 0) { "the zone or first channel is negative" }
        // The frame carries the zone in one byte; 256 would silently read zone 0, as `zones` says.
        require(zone <= 255) { "the zone is outside 0..255" }
        val payload = byteArrayOf(
            (zone and 0xFF).toByte(), (first and 0xFF).toByte(), (first shr 8 and 0xFF).toByte(),
        )
        return pcAsk("Zone channels", 'c', payload, maxLen = CHANNELS_MAX_BYTES)
    }

    /** `L`: 1024 bytes of the channel area at [sector], [part] 0..3 (`src/port.c`). */
    fun channelSector(sector: Int, part: Int): ByteArray {
        require(sector in 0 until CH_SECTORS && part in 0..3) { "that channel sector or part is outside the area" }
        val payload = byteArrayOf(
            (sector and 0xFF).toByte(), (sector shr 8 and 0xFF).toByte(), part.toByte(),
        )
        return pcAsk("Channels back", 'L', payload, PART_BYTES)
    }

    /** `r`: 1024 bytes of a read-back area, [area] on the fixed list in `src/pcread.h`. */
    fun areaReadback(area: Int, sector: Int, part: Int): ByteArray {
        val sectors = PC_AREA_SECTORS[area] ?: error("that area is not on the read-back list")
        require(part in 0..3) { "the part is outside 0..3" }
        require(sector in 0 until sectors) { "that sector is outside the area" }
        val payload = byteArrayOf(
            area.toByte(), (sector and 0xFF).toByte(), (sector shr 8 and 0xFF).toByte(), part.toByte(),
        )
        return pcAsk("Area readback", 'r', payload, PART_BYTES)
    }

    /**
     * N6 street map: the whole saved area, mark sector included, read through the nine read commands
     * (`r`). Read only: the companion never sends `n`, `m` or `p`; the offline web page writes a map.
     * [onProgress] is called per 1 KB part with byte counts; [shouldStop] lets the screen cancel.
     */
    fun mapArea(
        onProgress: (doneBytes: Int, totalBytes: Int) -> Unit = { _, _ -> },
        shouldStop: () -> Boolean = { false },
    ): ByteArray {
        val out = ByteArray(MAP_SAVE_MAX)
        var done = 0
        for (sector in 0 until MAP_SAVE_MAX / 4096)
            for (part in 0 until 4) {
                if (shouldStop()) throw MapReadCancelledException()
                val b = areaReadback(4, sector, part)
                check(b.size == PART_BYTES) { "short map read at sector $sector part $part" }
                b.copyInto(out, sector * 4096 + part * 1024)
                done += PART_BYTES
                onProgress(done, MAP_SAVE_MAX)
            }
        return out
    }

    /** `n`: start one load or restore. The radio blanks its mark first, so a stopped load is no map. */
    private fun mapBegin(): Boolean =
        mapConfirmed { pcAsk("Start map load", 'n', expectLen = 1)[0] == 1.toByte() }

    private fun mapSector(
        cmd: Char,
        sector: Int,
        data: ByteArray,
        shouldStop: () -> Boolean,
        onProgress: (Int) -> Unit,
        done: IntRef,
    ) {
        require(data.size == 4096) { "one map sector is 4096 bytes" }
        for (part in 0 until 4) {
            if (shouldStop()) throw MapReadCancelledException()
            val payload = ByteArray(4 + 1024)
            payload[0] = 1
            payload[1] = (sector and 0xFF).toByte(); payload[2] = (sector shr 8 and 0xFF).toByte()
            payload[3] = part.toByte()
            data.copyInto(payload, 4, part * 1024, part * 1024 + 1024)
            val r = mapConfirmed { pcAsk("Map sector $cmd", cmd, payload, expectLen = 1) }
            check(r[0] == 1.toByte()) { "the radio refused ${cmd} sector $sector part $part" }
            done.value += PART_BYTES
            onProgress(done.value)
        }
    }

    /** A mutable int for a local counter inside a lambda. */
    private class IntRef(var value: Int)

    /**
     * Writes [image] as the street map: the header sector goes last, so a cut transfer is not a map.
     * [image] must be a whole number of 4096-byte sectors and no more than [MAP_MAX]. Only
     * `0x748000..0x7F7FFF` is touched. Returns the number of sectors written.
     */
    fun mapWrite(
        image: ByteArray,
        onProgress: (doneBytes: Int, totalBytes: Int) -> Unit = { _, _ -> },
        shouldStop: () -> Boolean = { false },
    ): Int {
        require(image.isNotEmpty() && image.size <= MAP_MAX && image.size % 4096 == 0) {
            "that is not a sector-sized street map"
        }
        return mapConfirmed {
            require(mapBegin()) { "the radio would not start a map load" }
            val done = IntRef(0)
            val sectors = image.size / 4096
            for (sector in 1 until sectors)
                mapSector('m', sector, image.copyOfRange(sector * 4096, sector * 4096 + 4096), shouldStop, { d -> onProgress(d, image.size) }, done)
            mapSector('m', 0, image.copyOfRange(0, 4096), shouldStop, { d -> onProgress(d, image.size) }, done)
            sectors
        }
    }

    /** Puts a saved area back, byte for byte, mark sector last. Only the map area is touched. */
    fun mapPutBack(
        saved: ByteArray,
        onProgress: (doneBytes: Int, totalBytes: Int) -> Unit = { _, _ -> },
        shouldStop: () -> Boolean = { false },
    ) {
        require(saved.size == MAP_SAVE_MAX) { "saved area is ${saved.size} bytes, want $MAP_SAVE_MAX" }
        mapConfirmed {
            require(mapBegin()) { "the radio would not start an area restore" }
            val done = IntRef(0)
            for (sector in 1 until MAP_SAVE_MAX / 4096 - 1)
                mapSector('p', sector, saved.copyOfRange(sector * 4096, sector * 4096 + 4096), shouldStop, { d -> onProgress(d, MAP_SAVE_MAX) }, done)
            mapSector('p', 0, saved.copyOfRange(0, 4096), shouldStop, { d -> onProgress(d, MAP_SAVE_MAX) }, done)
            mapSector('p', MAP_SAVE_MAX / 4096 - 1, saved.copyOfRange(MAP_SAVE_MAX - 4096, MAP_SAVE_MAX), shouldStop, { d -> onProgress(d, MAP_SAVE_MAX) }, done)
        }
    }

    /** `h`: a CRC-32 per channel-area sector; only area 0 answers (`src/pcread.c`). */
    fun sectorCrcs(area: Int): ByteArray {
        require(area == 0) { "only area 0 has sector CRCs" }
        return pcAsk("Sector CRCs", 'h', byteArrayOf(area.toByte()), CRCS_BYTES)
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

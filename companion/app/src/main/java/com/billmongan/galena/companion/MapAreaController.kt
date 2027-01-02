package com.billmongan.galena.companion

import java.io.File
import java.util.zip.CRC32

/** The saved street-map area beside the backup: the whole area, mark sector included. */
const val MAP_AREA_FILE_NAME = "galena-street-area.bin"

/**
 * Saved copies, oldest first. The names are compared without ".bin": with it, "...-005735-2.bin" sorts
 * before "...-005735.bin", and the first copy was deleted as one from the middle.
 */
internal fun oldestFirst(copies: List<java.io.File>): List<java.io.File> = copies.sortedBy { it.name.removeSuffix(".bin") }

/** What the N2MP header in an area says, read only. */
sealed interface MapAreaState {
    /** No map: every byte is 0xFF. */
    object Empty : MapAreaState

    /** A CRC-clean N2MP map image: its name, its size and the stored CRC32. */
    data class Valid(val name: String, val size: Int, val crc: Long) : MapAreaState

    /** The area holds something, but it is not a clean N2MP map. */
    data class Damaged(val reason: String) : MapAreaState
}

/** What the chosen `.n2map` file check says. */
sealed interface ImageCheck {
    data class Ok(val size: Int) : ImageCheck
    data class Bad(val reason: String) : ImageCheck
}

/**
 * Reads the N6 street-map area (`src/port.c` read-back area 4), keeps the exact bytes as a file the
 * offline web page can take back, and loads a checked `.n2map` into it after a confirmed save.
 */
class MapAreaController(
    private val newSession: () -> Dm32Session,
    private val savedAreaFile: () -> File,
) {
    var status: String = "Connect the radio, then read the street-map area."
        private set

    /** True when the saved area file exists with the exact area length. */
    var hasSavedArea: Boolean = false
        private set

    private val stop = java.util.concurrent.atomic.AtomicBoolean(false)

    /** The rename used by [moveAside]; a test can make it fail on purpose. */
    internal var renameOp: (java.io.File, java.io.File) -> Boolean = { from, to -> from.renameTo(to) }

    /** Stops the next part of a running read or write. Safe to call from any thread. */
    fun cancel() {
        stop.set(true)
    }

    /** What a running operation is doing, so a cancel can be worded honestly. */
    var phase: String = "idle"
        private set

    /** The write path's OK mark (`APRS_MAP_FLAG`, src/aprs_map.h) in the last sector, little endian. */
    private fun hasGoodMark(area: ByteArray): Boolean {
        val at = MAP_SAVE_MAX - 4096
        return area[at] == 0x4E.toByte() && area[at + 1] == 0x32.toByte() &&
            area[at + 2] == 0x4F.toByte() && area[at + 3] == 0x4B.toByte()
    }

    /**
     * Keeps the old area so a failed or replaced map never destroys the good copy.
     *
     * No saved copy yet: [old] becomes it. Same bytes: nothing to do. [old] is not a clean image with
     * its OK mark (empty, damaged or the mark was blanked by a stopped load): leave the saved copy
     * alone and say so. Otherwise move the saved copy to a dated name that does not exist yet, then
     * write [old]. A failed move throws before anything reaches the radio.
     */
    private fun keepArea(old: ByteArray): String {
        val file = savedAreaFile()
        val saved = savedArea()
        if (saved == null) {
            writeDurable(file, old)
            return "The current area was saved as ${file.name}, the first copy."
        }
        if (saved.contentEquals(old)) return "${file.name} already holds these bytes; nothing was written."
        val state = describe(old)
        if (state !is MapAreaState.Valid || !hasGoodMark(old)) {
            return "The radio reads ${text(state)} with no good mark, so ${file.name} was kept."
        }
        val moved = moveAside(file)
        writeDurable(file, old)
        return "The saved copy was moved to ${moved.name}; the new area is ${file.name}."
    }

    /** Renames [file] to a dated name that does not exist, and keeps the oldest plus newest four. */
    private fun moveAside(file: File): File {
        val stamp = java.text.SimpleDateFormat("yyyyMMdd-HHmmss", java.util.Locale.US).format(java.util.Date())
        var target = File(file.parentFile, "galena-street-area-$stamp.bin")
        var n = 1
        while (target.exists()) { n++; target = File(file.parentFile, "galena-street-area-$stamp-$n.bin") }
        if (!renameOp(file, target)) throw IllegalStateException("could not keep the old copy: renaming ${file.name} failed")
        val copies = oldestFirst(file.parentFile?.listFiles { f ->
            f.name.startsWith("galena-street-area-") && f.name.endsWith(".bin")
        }?.toList() ?: emptyList())
        // Always keep the oldest by name, and the newest four; drop the middle.
        copies.drop(1).dropLast(4).forEach { it.delete() }
        return target
    }

    /** The saved area's bytes, or null when none was saved. */
    fun savedArea(): ByteArray? = try {
        savedAreaFile().takeIf { it.exists() }?.readBytes()?.takeIf { it.size == MAP_SAVE_MAX }
    } catch (_: RuntimeException) {
        null
    }

    /**
     * Reads the whole area once, reporting progress, and keeps it. The exact bytes go to the app's
     * file so the offline web page's put-back accepts them; a person can cancel mid-read. It does not
     * read twice: the old second full pass only guarded against an area that moved while copying,
     * and the web page still reads and compares before it writes anything. A saved file from an
     * earlier run is compared here so a changed area is said apart from an unchanged one.
     */
    fun saveArea(
        onProgress: (doneBytes: Int, totalBytes: Int) -> Unit = { _, _ -> },
    ): String {
        status = try {
            stop.set(false); phase = "reading"
            val s = newSession().also { it.enterProgram() }
            val first = s.mapArea(onProgress, { stop.get() })
            hasSavedArea = true
            "Street-map area read (${first.size} bytes): ${text(describe(first))}. ${keepArea(first)}"
        } catch (e: MapReadCancelledException) {
            "Cancelled while reading. Nothing was written to the file or the radio."
        } catch (e: RuntimeException) {
            e.message ?: "failed"
        }
        phase = "idle"
        return status
    }

    /**
     * Loads a picked `.n2map` the way the web page does: check the file, read the current area once,
     * keep the old bytes (a dated copy when a saved copy already exists), write only the map area
     * header-last, then read it back and compare. The screen shows its own confirmation before calling.
     */
    fun loadMap(
        file: ByteArray,
        onProgress: (doneBytes: Int, totalBytes: Int) -> Unit = { _, _ -> },
    ): String {
        val image = when (val c = checkImage(file)) {
            is ImageCheck.Bad -> { status = "That file was not loaded: ${c.reason}."; return status }
            is ImageCheck.Ok -> file.copyOf(c.size)
        }
        var wrote = false
        status = try {
            stop.set(false); phase = "reading"
            val s = newSession().also { it.enterProgram() }
            val old = s.mapArea(onProgress, { stop.get() })
            val sectors = (image.size + 4095) / 4096
            val padded = image.copyOf(sectors * 4096)
            for (i in image.size until padded.size) padded[i] = 0xFF.toByte()
            val kept = keepArea(old)
            hasSavedArea = true
            wrote = true
            phase = "writing"
            s.mapWrite(padded, onProgress, { stop.get() })
            phase = "verifying"
            val back = s.mapArea(onProgress, { stop.get() })
            val expected = old.copyOf()
            padded.copyInto(expected)
            val flag = 0x4B4F324Eu
            val markAt = MAP_SAVE_MAX - 4096
            expected[markAt] = flag.toByte(); expected[markAt + 1] = (flag shr 8).toByte()
            expected[markAt + 2] = (flag shr 16).toByte(); expected[markAt + 3] = (flag shr 24).toByte()
            if (!back.contentEquals(expected)) {
                "The map was written, but the area read back differently. Put the saved copy back."
            } else {
                "$kept Street map loaded. Open the APRS map at 1 km and 5 km."
            }
        } catch (e: MapReadCancelledException) {
            if (wrote) {
                "Cancelled while the radio was written. Its old mark is gone, so it shows no map until a load or Put back finishes. The saved copy is unchanged."
            } else {
                "Cancelled while reading. Nothing was written to the radio or the file."
            }
        } catch (e: RuntimeException) {
            if (wrote) {
                "The load stopped partway (${e.message}). The radio's old mark is gone, so it shows no map until a load or Put back finishes. The saved copy is unchanged."
            } else {
                e.message ?: "failed"
            }
        }
        phase = "idle"
        return status
    }

    /** Writes the saved area back byte for byte, then reads it back and compares. */
    fun restoreArea(
        saved: ByteArray,
        onProgress: (doneBytes: Int, totalBytes: Int) -> Unit = { _, _ -> },
    ): String {
        var wrote = false
        status = try {
            stop.set(false); phase = "writing"
            val s = newSession().also { it.enterProgram() }
            s.mapPutBack(saved, onProgress, { stop.get() })
            wrote = true
            phase = "verifying"
            val back = s.mapArea(onProgress, { stop.get() })
            if (!back.contentEquals(saved)) {
                "The saved area did not read back the same. Try again."
            } else {
                "Old street-map area restored byte for byte (mark sector included)."
            }
        } catch (e: MapReadCancelledException) {
            if (wrote) "Cancelled while verifying. Nothing more was written; the saved copy is unchanged."
            else "Cancelled while the radio was written. It may show no map until a load or Put back finishes. The saved copy is unchanged."
        } catch (e: RuntimeException) {
            if (wrote) e.message ?: "failed"
            else "The put-back stopped partway (${e.message}). The radio may show no map until a load or Put back finishes. The saved copy is unchanged."
        }
        phase = "idle"
        return status
    }

    companion object {
        /**
         * Checks a picked map file the way the web page does: N2MP v1, header length 256, a level table
         * that fits the header, a size inside the area and a CRC32 over everything after the header.
         */
        fun checkImage(bytes: ByteArray): ImageCheck {
            if (bytes.size < 256) return ImageCheck.Bad("the file is shorter than an N2MP header")
            if (!(bytes[0] == 'N'.code.toByte() && bytes[1] == '2'.code.toByte() &&
                    bytes[2] == 'M'.code.toByte() && bytes[3] == 'P'.code.toByte())
            ) return ImageCheck.Bad("that is not an N2MP map file")
            if (bytes[4].toInt() and 0xFF != 1) return ImageCheck.Bad("unknown N2MP version")
            val hlen = (bytes[6].toInt() and 0xFF) or ((bytes[7].toInt() and 0xFF) shl 8)
            if (hlen != 256) return ImageCheck.Bad("bad N2MP header length")
            val levels = bytes[5].toInt() and 0xFF
            if (levels < 1 || levels > 8 || 64 + levels * 16 > 256) return ImageCheck.Bad("bad N2MP level table")
            val size = le32(bytes, 8)
            if (size < 256 || size > MAP_MAX) return ImageCheck.Bad("the map size does not fit the area")
            if (size > bytes.size) return ImageCheck.Bad("the file ends before its header size")
            val stored = le32(bytes, 12)
            val crc = CRC32().apply { update(bytes, 256, size - 256) }.value
            if (crc != (stored.toLong() and 0xFFFFFFFFL)) return ImageCheck.Bad("the map CRC does not match")
            return ImageCheck.Ok(size)
        }

        /** Reads the area and names what it holds: no map, a valid map with its name/size/CRC, or damaged. */
        fun describe(bytes: ByteArray): MapAreaState {
            if (bytes.size != MAP_SAVE_MAX) return MapAreaState.Damaged("not the whole saved area")
            var used = 0
            for (b in bytes) if (b.toInt() and 0xFF != 0xFF) used++
            if (used == 0) return MapAreaState.Empty
            if (!(bytes[0] == 'N'.code.toByte() && bytes[1] == '2'.code.toByte() &&
                    bytes[2] == 'M'.code.toByte() && bytes[3] == 'P'.code.toByte())
            ) {
                return MapAreaState.Damaged("not an N2MP map")
            }
            if (bytes[4].toInt() and 0xFF != 1) return MapAreaState.Damaged("unknown N2MP version")
            val hlen = (bytes[6].toInt() and 0xFF) or ((bytes[7].toInt() and 0xFF) shl 8)
            if (hlen != 256) return MapAreaState.Damaged("bad N2MP header length")
            val levels = bytes[5].toInt() and 0xFF
            if (levels < 1 || levels > 8 || 64 + levels * 16 > 256) {
                return MapAreaState.Damaged("bad N2MP level table")
            }
            val size = le32(bytes, 8)
            if (size < 256 || size > MAP_MAX || size > bytes.size) {
                return MapAreaState.Damaged("map size does not fit the area")
            }
            val stored = le32(bytes, 12)
            val crc = CRC32().apply { update(bytes, 256, size - 256) }.value
            if (crc != (stored.toLong() and 0xFFFFFFFFL)) return MapAreaState.Damaged("header CRC does not match")
            return MapAreaState.Valid(name(bytes), size, stored.toLong() and 0xFFFFFFFFL)
        }

        /** The header's NUL-terminated printable name at bytes 16..39. */
        private fun name(bytes: ByteArray): String {
            val out = StringBuilder()
            for (i in 16 until 40) {
                val c = bytes[i].toInt() and 0xFF
                if (c == 0) break
                if (c in 32..126) out.append(c.toChar())
            }
            return out.toString()
        }

        /** One plain-language line for [describe]'s result, shown on the screen. */
        fun text(state: MapAreaState): String = when (state) {
            MapAreaState.Empty -> "nothing (all 0xFF)"
            is MapAreaState.Valid -> {
                "a street map (" + (state.name.ifEmpty { "unnamed" }) + ", ${state.size} bytes, CRC ${state.crc})"
            }
            is MapAreaState.Damaged -> state.reason
        }

        private fun le32(b: ByteArray, at: Int): Int =
            (b[at].toInt() and 0xFF) or ((b[at + 1].toInt() and 0xFF) shl 8) or
                ((b[at + 2].toInt() and 0xFF) shl 16) or ((b[at + 3].toInt() and 0xFF) shl 24)
    }
}

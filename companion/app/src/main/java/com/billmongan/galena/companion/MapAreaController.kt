package com.billmongan.galena.companion

import java.io.File
import java.util.zip.CRC32

/** The saved street-map area beside the backup: the whole area, mark sector included. */
const val MAP_AREA_FILE_NAME = "galena-street-area.bin"

/** What the N2MP header in an area says, read only. */
sealed interface MapAreaState {
    /** No map: every byte is 0xFF. */
    object Empty : MapAreaState

    /** A CRC-clean N2MP map image: its name, its size and the stored CRC32. */
    data class Valid(val name: String, val size: Int, val crc: Long) : MapAreaState

    /** The area holds something, but it is not a clean N2MP map. */
    data class Damaged(val reason: String) : MapAreaState
}

/**
 * Reads the N6 street-map area (`src/port.c` read-back area 4) and keeps the exact bytes as a file the
 * offline web page takes for its **Put the saved area back** action. This class never writes the radio:
 * the companion has no map write path, and only the web page sends `n`/`m`/`p` (`docs/APRS-MAP.md`).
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

    /** Stops the next part of a running read or write. Safe to call from any thread. */
    fun cancel() {
        stop.set(true)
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
            stop.set(false)
            val s = newSession().also { it.enterProgram() }
            val first = s.mapArea(onProgress, { stop.get() })
            val previous = savedArea()
            if (previous != null && previous.contentEquals(first)) {
                hasSavedArea = true
                "The street-map area is unchanged from the saved file: ${text(describe(first))}."
            } else {
                writeDurable(savedAreaFile(), first)
                hasSavedArea = true
                "Saved the street-map area (${first.size} bytes): ${text(describe(first))}."
            }
        } catch (e: MapReadCancelledException) {
            hasSavedArea = savedArea() != null
            "Cancelled. Nothing was written to the file or the radio."
        } catch (e: RuntimeException) {
            e.message ?: "failed"
        }
        return status
    }

    companion object {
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

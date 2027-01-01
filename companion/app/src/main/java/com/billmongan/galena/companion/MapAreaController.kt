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

    /** The saved area's bytes, or null when none was saved. */
    fun savedArea(): ByteArray? = try {
        savedAreaFile().takeIf { it.exists() }?.readBytes()?.takeIf { it.size == MAP_SAVE_MAX }
    } catch (_: RuntimeException) {
        null
    }

    /**
     * Reads the whole area twice and keeps the first copy. The file is the same raw area the web page
     * saves, so the page's put-back accepts it byte for byte; nothing on the radio changes.
     */
    fun saveArea(): String {
        status = try {
            val s = newSession().also { it.enterProgram() }
            val first = s.mapArea()
            val again = s.mapArea()
            if (!first.contentEquals(again)) {
                "The street-map area changed while it was read; try again."
            } else {
                writeDurable(savedAreaFile(), first)
                hasSavedArea = true
                "Saved the street-map area (${first.size} bytes): ${text(describe(first))}."
            }
        } catch (e: RuntimeException) {
            e.message ?: "failed"
        }
        return status
    }

    companion object {
        /** Reads the area and names what it holds: no map, a valid map with its name/size/CRC, or damaged. */
        fun describe(bytes: ByteArray): MapAreaState {
            if (bytes.isEmpty()) return MapAreaState.Empty
            var used = 0
            for (b in bytes) if (b.toInt() and 0xFF != 0xFF) used++
            if (used == 0) return MapAreaState.Empty
            if (bytes.size < 256) return MapAreaState.Damaged("too short for an N2MP header")
            if (!(bytes[0] == 'N'.code.toByte() && bytes[1] == '2'.code.toByte() &&
                    bytes[2] == 'M'.code.toByte() && bytes[3] == 'P'.code.toByte())
            ) {
                return MapAreaState.Damaged("not an N2MP map")
            }
            if (bytes[4].toInt() and 0xFF != 1) return MapAreaState.Damaged("unknown N2MP version")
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

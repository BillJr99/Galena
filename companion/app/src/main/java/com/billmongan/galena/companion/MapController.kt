package com.billmongan.galena.companion

import java.io.File

/** The saved street-map area beside the backup: the whole area, mark sector included. */
const val MAP_AREA_FILE_NAME = "galena-street-area.bin"

/**
 * UI-facing N6 street-map flow (`src/port.c` n/m/p, docs/APRS-MAP.md). Every action returns a status line and
 * never throws, so the screen only shows [status]. The area is read twice before anything is written, and the
 * first copy is kept, so a load can be undone byte for byte.
 *
 * The class writes the radio, unlike the rest of the companion: loading a street map is the one write this app
 * performs, and only after the caller shows the confirmation and says yes.
 */
class MapController(
    private val newSession: () -> Dm32Session,
    private val savedAreaFile: () -> File,
) {
    var status: String = "Connect the radio, then save or load the street-map area."
        private set

    /** True when a saved area is on disk, so **Put back** has bytes to write. */
    var hasSavedArea: Boolean = false
        private set

    /** The saved area's bytes, or null when none was saved. */
    fun savedArea(): ByteArray? = try {
        savedAreaFile().takeIf { it.exists() }?.readBytes()?.takeIf { it.size == MAP_SAVE_MAX }
    } catch (_: RuntimeException) {
        null
    }

    /**
     * Reads the whole area twice, keeps the first copy and refuses when the two reads differ. Nothing on the
     * radio changes: this only writes the saved copy the caller can put back later.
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
                "Saved the street-map area ($first.size bytes). Nothing was written to the radio."
            }
        } catch (e: RuntimeException) {
            e.message ?: "failed"
        }
        return status
    }

    /**
     * Loads [bytes] as the street map. The current area is read twice and saved first, exactly as the web page
     * does; [bytes] must be a whole number of sectors and no more than the image cap.
     */
    fun loadMap(bytes: ByteArray): String {
        status = try {
            require(bytes.isNotEmpty() && bytes.size <= MAP_MAX && bytes.size % 4096 == 0) {
                "that is not a sector-sized street map (at most $MAP_MAX bytes)"
            }
            val s = newSession().also { it.enterProgram() }
            val old = s.mapArea()
            val oldAgain = s.mapArea()
            if (!old.contentEquals(oldAgain)) {
                "The street-map area changed while it was read; try again."
            } else {
                writeDurable(savedAreaFile(), old)
                hasSavedArea = true
                s.mapWrite(bytes)
                "Street map loaded. Open the APRS map at 1 km and 5 km."
            }
        } catch (e: RuntimeException) {
            e.message ?: "failed"
        }
        return status
    }

    /**
     * Writes a saved area back, byte for byte. A backup without a map part passes null and sends nothing at all:
     * an old area is never cleared by a restore that holds no map.
     */
    fun putBack(saved: ByteArray?): String {
        status = try {
            if (saved == null) {
                "That backup holds no street-map area; nothing was written."
            } else {
                val s = newSession().also { it.enterProgram() }
                s.mapPutBack(saved)
                hasSavedArea = false
                "Old street-map area restored byte for byte (mark sector included)."
            }
        } catch (e: RuntimeException) {
            e.message ?: "failed"
        }
        return status
    }
}

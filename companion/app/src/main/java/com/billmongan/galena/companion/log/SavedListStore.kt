package com.billmongan.galena.companion.log

import org.json.JSONArray
import org.json.JSONObject
import java.io.File

/**
 * The saved-file rules every list in this app shares: read on open, write to a temp file and rename it over,
 * copy an unreadable file aside under a numbered name, refuse to save until that copy is there, and guard
 * every change with one lock.
 *
 * [load] reads the rows as JSON objects and [toJson] writes one back, so a subclass only decides what a row
 * is. Nothing here knows about contacts or nets.
 */
abstract class SavedListStore internal constructor(internal val file: File) {

    /** Why the saved file could not be read, for the screen; null when it reads. */
    var damaged: String? = null
        internal set

    /** The copy aside made for the damaged file, when there is one. */
    var damagedCopy: File? = null
        internal set

    private var rows: List<JSONObject> = load()

    /** True while the saved file cannot be read and its copy is not beside it, so [save] must refuse. */
    val needsDamagedCopy: Boolean
        get() {
            if (damaged == null) return false
            val copy = damagedCopy ?: return true
            // A file in a removed folder still reports that it exists, so the folder is asked as well.
            return !copy.exists() || !(copy.parentFile?.isDirectory ?: false)
        }

    /** The rows as they were loaded, for a subclass to turn into its own type. */
    protected fun loadedRows(): List<JSONObject> = rows

    /** Replaces the rows and writes them; throws when the phone cannot write. */
    protected fun store(next: List<JSONObject>) {
        save(next)
        rows = next
    }

    /**
     * Reads the saved file. An empty or missing file is no rows at all; anything else goes to [readRows],
     * whose failure marks the file damaged rather than yielding a half-read list.
     */
    private fun load(): List<JSONObject> {
        if (!file.exists()) return emptyList()
        val text = runCatching { file.readText() }.getOrElse { markDamaged(); return emptyList() }
        if (text.isBlank()) return emptyList()
        return try {
            readRows(JSONArray(text))
        } catch (e: Exception) {
            markDamaged()
            emptyList()
        }
    }

    /** Turns the file's array into rows, skipping an element that is not an object; throws on any other failure. */
    private fun readRows(array: JSONArray): List<JSONObject> =
        (0 until array.length()).mapNotNull { array.optJSONObject(it) }

    /** Copies the damaged file aside under a numbered name and records why, before anything is forgotten. */
    private fun markDamaged() {
        val copy = copyAside(file)
        damagedCopy = copy
        damaged = if (copy != null) {
            "The saved file could not be read, so nothing was changed. It was copied to ${copy.name}."
        } else {
            "The saved file could not be read, so nothing was changed, but a copy aside could not be made, so " +
                "saving stays refused until that is put right."
        }
    }

    /** The damaged file under `name.N.bak`, the lowest N that is free; null when none could be made. */
    private fun copyAside(target: File): File? {
        for (n in 1..99) {
            val copy = File(target.parentFile, target.name + ".$n.bak")
            if (copy.exists()) continue
            val done = runCatching { copy.writeBytes(target.readBytes()) }.isSuccess
            return if (done) copy else null
        }
        return null
    }

    /**
     * Writes [next] over the file. While the file cannot be read it refuses unless its copy is beside it, so
     * an unreadable file is never replaced by a fresh one; a copy that could not be made at first is tried
     * once more here, so the person is not stuck as soon as there is room again.
     */
    private fun save(next: List<JSONObject>) {
        if (needsDamagedCopy) {
            val retry = copyAside(file)
            if (retry == null) {
                error(
                    "the saved file is damaged and its copy is missing, so saving is refused until the copy " +
                        "can be put beside it",
                )
            }
            damagedCopy = retry
            damaged = "The saved file could not be read, so nothing was changed. It was copied to ${retry.name}."
        }
        val old = runCatching { file.readText() }.getOrNull()
        val tmp = File(file.parentFile, file.name + ".tmp")
        runCatching { tmp.writeText(JSONArray().apply { next.forEach { put(it) } }.toString()) }
            .getOrElse { throw it }
        val moved = runCatching { tmp.renameTo(file) }.getOrElse { false }
        if (!moved) {
            // A rename over an existing file can fail where a delete does not: replace through the temp.
            if (!file.delete() || !tmp.renameTo(file)) {
                if (old != null) runCatching { file.writeText(old) }
                tmp.delete()
                error("the file could not be saved")
            }
        }
        tmp.delete()
        damaged = null
        damagedCopy = null
    }

    /** The one lock every change to the rows is made under. */
    protected val writeLock = Any()
}

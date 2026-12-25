package com.billmongan.galena.companion.channels

import org.json.JSONArray
import org.json.JSONObject

/** Which written form a file is in. The editor reads both and writes back the one it opened. */
enum class FileFormat { CHANNELS, CHIRP }

/** Where a save goes. The store keeps the old file until the new one is written whole, so a half-written file is
 *  never what the person sees. */
interface SaveTarget {
    /** When the target last changed, as the store reports it. A value later than at open means someone else wrote. */
    fun lastModified(): Long

    /** Writes [text] over the target only once it is complete. */
    fun write(text: String)
}

/** Why a save did not happen. */
sealed interface SaveResult {
    data object Saved : SaveResult
    data class Refused(val reason: String) : SaveResult
}

/**
 * The codeplug editor: it opens a channel file or CHIRP CSV, holds the parsed channels, lets the person edit them,
 * and saves only a clean file to a person-picked place. It never touches a radio and never writes on its own.
 *
 * Opening a file does not change it. A save refuses a file with problems and a file that changed since it was
 * opened, so an older copy cannot replace a newer one.
 */
class ChannelEditViewModel(
    private val limits: Limits = Limits.DM32,
) {

    var file: JSONObject? = null
        private set
    var format: FileFormat = FileFormat.CHANNELS
        private set
    var problems: List<Problem> = emptyList()
        private set

    private var openedModified: Long = 0L
    private var open = false

    /**
     * Reads [text] into channels and checks it against the radio's limits. [storedModified] is when the store says
     * the file last changed, used to refuse a save over a newer file. Nothing is written here.
     */
    fun open(text: String, storedModified: Long = 0L): List<Problem> {
        val channelsForm = looksLikeChannels(text)
        format = if (channelsForm) FileFormat.CHANNELS else FileFormat.CHIRP
        val parsed = if (channelsForm) readChannels(text) else readChirp(text)
        openedModified = storedModified
        file = parsed
        problems = ChannelFile.check(parsed, limits)
        open = true
        return problems
    }

    /** The channels in the open file, for listing. */
    fun channels(): List<JSONObject> {
        val f = file ?: return emptyList()
        val array = f.optJSONArray("channels") ?: return emptyList()
        return (0 until array.length()).mapNotNull { array.optJSONObject(it) }
    }

    /** The zones in the open file, with their members. */
    fun zones(): List<Pair<String, List<String>>> {
        val f = file ?: return emptyList()
        val array = f.optJSONArray("zones") ?: return emptyList()
        return (0 until array.length()).mapNotNull { i ->
            val z = array.optJSONObject(i) ?: return@mapNotNull null
            val members = z.optJSONArray("members") ?: JSONArray()
            (z.optString("name") to (0 until members.length()).mapNotNull { members.opt(it) as? String })
        }
    }

    fun rename(id: String, name: String) = edit(id) { it.put("name", name) }

    /** Sets the receive frequency, and the transmit too when [txText] is given. Text is the file's hertz. */
    fun setFrequency(id: String, rxText: String, txText: String?) {
        val rx = hertz(rxText) ?: throw IllegalArgumentException("receive $rxText is not whole hertz")
        edit(id) { c ->
            c.put("rxHz", rx)
            if (txText == null) c.put("txHz", JSONObject.NULL)
            else c.put("txHz", hertz(txText) ?: throw IllegalArgumentException("transmit $txText is not whole hertz"))
        }
    }

    fun setMode(id: String, mode: String) {
        if (!MODES.contains(mode)) throw IllegalArgumentException("mode $mode is not allowed")
        edit(id) { it.put("mode", mode) }
    }

    fun setPower(id: String, power: String) {
        if (!POWER.contains(power)) throw IllegalArgumentException("power $power must be radio, low, mid or high")
        edit(id) { it.put("power", power) }
    }

    fun setScan(id: String, scan: Boolean) = edit(id) { it.put("scan", scan) }

    /** Adds a channel. Its id is the first free `cN`, as CHIRP's reader names them. */
    fun addChannel(name: String, rxText: String, mode: String = "FM"): String {
        val rx = hertz(rxText) ?: throw IllegalArgumentException("$rxText is not whole hertz")
        if (!MODES.contains(mode)) throw IllegalArgumentException("mode $mode is not allowed")
        val f = file ?: throw IllegalStateException("no file is open")
        val channels = f.optJSONArray("channels") ?: JSONArray().also { f.put("channels", it) }
        var n = channels.length() + 1
        while ((0 until channels.length()).any { channels.optJSONObject(it)?.optString("id") == "c$n" }) n++
        val id = "c$n"
        channels.put(
            JSONObject()
                .put("id", id).put("name", name).put("rxHz", rx).put("txHz", JSONObject.NULL)
                .put("mode", mode).put("rxTone", JSONObject.NULL).put("txTone", JSONObject.NULL)
                .put("power", "radio").put("scan", true).put("squelch", 1)
                .put("digital", JSONObject.NULL).put("extra", JSONObject.NULL),
        )
        recheck()
        return id
    }

    /** Removes a channel and drops it from every zone that held it, so no zone points at nothing. */
    fun removeChannel(id: String) {
        val f = file ?: return
        val channels = f.optJSONArray("channels") ?: return
        for (i in 0 until channels.length()) {
            if (channels.optJSONObject(i)?.optString("id") == id) {
                channels.remove(i)
                break
            }
        }
        val zones = f.optJSONArray("zones") ?: JSONArray()
        for (i in 0 until zones.length()) {
            val z = zones.optJSONObject(i) ?: continue
            val members = z.optJSONArray("members") ?: continue
            for (j in members.length() - 1 downTo 0) {
                if (members.opt(j) == id) members.remove(j)
            }
        }
        recheck()
    }

    /** Checks the open file again, after an edit. */
    fun recheck(): List<Problem> {
        val f = file
        problems = if (f == null) emptyList() else ChannelFile.check(f, limits)
        return problems
    }

    /**
     * Saves to [target]. Refuses when the file has problems, when no file is open, or when the target changed since
     * it was opened. On success the target holds the whole new file and the old one is gone.
     */
    fun save(target: SaveTarget): SaveResult {
        val f = file ?: return SaveResult.Refused("no file is open")
        if (!open) return SaveResult.Refused("no file is open")
        if (problems.isNotEmpty()) {
            return SaveResult.Refused("${problems.size} problem(s) must be fixed before saving: ${problems.firstLine()}")
        }
        val newer = target.lastModified()
        if (newer > openedModified) {
            return SaveResult.Refused("the file changed after it was opened; reopen it before saving")
        }
        target.write(if (format == FileFormat.CHANNELS) ChannelFile.serialize(f) else ChirpCsv.toChirpCsv(f))
        return SaveResult.Saved
    }

    private fun edit(id: String, change: (JSONObject) -> Unit) {
        val f = file ?: throw IllegalStateException("no file is open")
        val channels = f.optJSONArray("channels") ?: throw IllegalStateException("no channels list")
        for (i in 0 until channels.length()) {
            val c = channels.optJSONObject(i) ?: continue
            if (c.optString("id") == id) {
                change(c)
                recheck()
                return
            }
        }
        throw IllegalArgumentException("no channel $id")
    }

    private fun readChannels(text: String): JSONObject = ChannelFile.parse(text)

    private fun readChirp(text: String): JSONObject = ChirpCsv.fromChirpCsv(text)

    private fun looksLikeChannels(text: String): Boolean =
        text.trimStart('\uFEFF', ' ', '\t', '\r', '\n').startsWith("{")

    private fun Problem.oneLine(): String = "$channel.$field: $message"

    private fun List<Problem>.firstLine(): String = first().oneLine()
}

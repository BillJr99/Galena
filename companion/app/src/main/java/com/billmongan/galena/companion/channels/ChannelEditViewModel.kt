package com.billmongan.galena.companion.channels

import org.json.JSONArray
import org.json.JSONObject

/** Which written form a file is in. The editor reads both and writes back the one it opened. */
enum class FileFormat { CHANNELS, CHIRP, ADIF }

/** Where a save goes. The store keeps the old file until the new one is written whole, so a half-written file is
 *  never what the person sees. */
interface SaveTarget {
    /** When the target last changed, as the store reports it. A value other than at open means someone else wrote. */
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
 * Opening a file does not change it, and a file that cannot be read leaves the previous one loaded. A save refuses
 * a file with problems and a file that changed since it was opened, so an older copy cannot replace a newer one.
 * An edit is applied all at once or not at all: a bad field leaves every other field as it was.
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

    /** Whether there are edits since the file was opened or last saved, so the screen can ask before losing them. */
    var dirty: Boolean = false
        private set

    private var openedModified: Long = 0L
    private var open = false

    /**
     * Reads [text] into channels and checks it against the radio's limits. [storedModified] is when the store says
     * the file last changed, used to refuse a save over a newer file. Nothing is written here. A text that cannot be
     * read as either format throws and leaves the previous file loaded.
     */
    fun open(text: String, storedModified: Long = 0L): List<Problem> {
        val channelsForm = looksLikeChannels(text)
        // Parse first: a refused text must not change the format of the file already open.
        val parsed = if (channelsForm) readChannels(text) else readChirp(text)
        format = if (channelsForm) FileFormat.CHANNELS else FileFormat.CHIRP
        openedModified = storedModified
        file = parsed
        problems = ChannelFile.check(parsed, limits)
        open = true
        dirty = false
        return problems
    }

    /** What a configuration change needs to put the editor back: the file as text, its form, its time and dirtiness. */
    fun snapshot(): List<Any?> = listOf(file?.toString() ?: "", format.name, openedModified, dirty)

    /** Puts a previously opened file back, after a configuration change. [fileJson] empty means nothing was open. */
    fun restore(fileJson: String, formatName: String, storedModified: Long, wasDirty: Boolean) {
        if (fileJson.isEmpty()) {
            file = null
            problems = emptyList()
            open = false
            dirty = false
            return
        }
        // Lenient, unlike open: the file was already opened once, and a dirty edit may have left it with problems
        // that are still worth showing rather than losing the whole editor on a rotation.
        val parsed = runCatching { JSONObject(fileJson) }.getOrNull() ?: return
        file = parsed
        format = FileFormat.valueOf(formatName)
        openedModified = storedModified
        problems = ChannelFile.check(parsed, limits)
        open = true
        dirty = wasDirty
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

    /**
     * Changes one channel, and puts the change in only when the whole channel is still good. [change] runs on a copy,
     * so a refusal leaves the file exactly as it was; the throw names the first problem found.
     */
    fun edit(id: String, change: (JSONObject) -> Unit) {
        val f = file ?: throw IllegalStateException("no file is open")
        val channels = f.optJSONArray("channels") ?: throw IllegalStateException("no channels list")
        for (i in 0 until channels.length()) {
            val c = channels.optJSONObject(i) ?: continue
            if (c.optString("id") != id) continue
            val copy = JSONObject(c.toString())
            try {
                change(copy)
            } catch (e: Exception) {
                throw IllegalArgumentException(e.message ?: "that edit is not valid", e)
            }
            // Check the copy in the file before committing it, so no field is left half-changed.
            val trial = JSONObject(f.toString())
            trial.getJSONArray("channels").put(i, copy)
            val problems = ChannelFile.check(trial, limits).filter { it.channel == id }
            if (problems.isNotEmpty()) throw IllegalArgumentException(problems.first().oneLine())
            channels.put(i, copy)
            dirty = true
            recheck()
            return
        }
        throw IllegalArgumentException("no channel $id")
    }

    fun rename(id: String, name: String) = edit(id) { it.put("name", name) }

    /** Sets the receive frequency, and the transmit too when [txText] is given. Text is the file's hertz. */
    fun setFrequency(id: String, rxText: String, txText: String?) {
        val rx = hertz(rxText) ?: throw IllegalArgumentException(receiveMessage(rxText))
        val tx = if (txText == null) null else hertz(txText) ?: throw IllegalArgumentException(transmitMessage(txText))
        edit(id) { c ->
            c.put("rxHz", rx)
            if (tx == null) c.put("txHz", JSONObject.NULL) else c.put("txHz", tx)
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

    /**
     * Sets a digital channel's group-call flag. A request that already matches the flag as the radio sees it is a
     * no-op: `1` stays `1`, an absent flag stays absent when clearing, and an explicit false stays false. Colour
     * code, slot, talk group and every other field are left untouched, and a no-op leaves the file clean.
     */
    fun setDigitalGroup(id: String, group: Boolean) {
        val c = channels().firstOrNull { it.optString("id") == id } ?: throw IllegalArgumentException("no channel $id")
        val current = c.optJSONObject("digital")?.opt("group")
        if (jsTruthy(current) == group) return
        edit(id) { ch ->
            val digital = JSONObject(ch.optJSONObject("digital")?.toString() ?: "{}")
            digital.put("group", group)
            ch.put("digital", digital)
        }
    }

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
        dirty = true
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
        dirty = true
        recheck()
    }

    /** Checks the open file again, after an edit. */
    fun recheck(): List<Problem> {
        val f = file
        problems = if (f == null) emptyList() else ChannelFile.check(f, limits)
        return problems
    }

    /**
     * Saves to [target]. Refuses when the file has problems, when no file is open, or when the target's time is not
     * the one it had when it was opened. On success the target holds the whole new file and its new time is
     * remembered, so saving twice in a row works.
     */
    fun save(target: SaveTarget): SaveResult {
        val f = file ?: return SaveResult.Refused("no file is open")
        if (!open) return SaveResult.Refused("no file is open")
        if (problems.isNotEmpty()) {
            return SaveResult.Refused("${problems.size} problem(s) must be fixed before saving: ${problems.firstLine()}")
        }
        if (target.lastModified() != openedModified) {
            return SaveResult.Refused("the file changed after it was opened; reopen it before saving")
        }
        target.write(if (format == FileFormat.CHANNELS) ChannelFile.serialize(f) else ChirpCsv.toChirpCsv(f))
        openedModified = target.lastModified()
        dirty = false
        return SaveResult.Saved
    }

    /** Saves to a newly picked document, which has no earlier time to compare with. */
    fun saveAs(target: SaveTarget): SaveResult {
        val f = file ?: return SaveResult.Refused("no file is open")
        if (!open) return SaveResult.Refused("no file is open")
        if (problems.isNotEmpty()) {
            return SaveResult.Refused("${problems.size} problem(s) must be fixed before saving: ${problems.firstLine()}")
        }
        target.write(if (format == FileFormat.CHANNELS) ChannelFile.serialize(f) else ChirpCsv.toChirpCsv(f))
        openedModified = target.lastModified()
        dirty = false
        return SaveResult.Saved
    }

    /** One notice per channel whose transmit is outside the radio's bands. Shown, never applied. */
    fun txNotices(): List<Pair<String, String>> = channels().mapNotNull { c ->
        val tx = c.opt("txHz")
        val hz = if (isJsonNull(tx)) null else (tx as? Number)?.toLong()
        ChannelFile.txNotice(hz, limits.bands)?.let { c.optString("id") to it }
    }

    /** What a CHIRP CSV cannot carry from the open file, so the screen can say so before saving. */
    fun chirpLosses(): List<String> = file?.let { ChannelFile.chirpLoss(it) } ?: emptyList()

    private fun looksLikeChannels(text: String): Boolean =
        text.trimStart('\uFEFF', ' ', '\t', '\r', '\n').startsWith("{")

    private fun readChannels(text: String): JSONObject = ChannelFile.parse(text)

    private fun readChirp(text: String): JSONObject = ChirpCsv.fromChirpCsv(text)

    internal fun receiveMessage(text: String) = "Receive must be a frequency in MHz, such as 146.52 (got $text)."

    internal fun transmitMessage(text: String) = "Transmit must be a frequency in MHz, such as 146.52 (got $text)."

    private fun Problem.oneLine(): String = "$channel.$field: $message"

    private fun List<Problem>.firstLine(): String = first().oneLine()
}

/** The group flag as the radio encoder reads it: true, a non-zero number or a non-empty string sets it. */
internal fun digitalGroupOf(channel: JSONObject): Boolean =
    jsTruthy(channel.optJSONObject("digital")?.opt("group"))

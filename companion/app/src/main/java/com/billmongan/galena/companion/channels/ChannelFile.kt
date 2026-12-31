package com.billmongan.galena.companion.channels

import org.json.JSONArray
import org.json.JSONObject
import org.json.JSONTokener
import java.math.BigInteger

/** One problem in a channel file. Shown as `channel.field: message`; [field] is `file` or `-` for the whole file. */
data class Problem(val channel: String, val field: String, val message: String)

/** JSON null, which org.json keeps as its own sentinel rather than Java's null. */
internal fun isJsonNull(v: Any?): Boolean = v == null || v === JSONObject.NULL

/** A whole number, as `Number.isInteger` reads one: an integer value, never a fractional one. */
internal fun isWholeNumber(v: Any?): Boolean = when (v) {
    is Int, is Long, is Short, is Byte -> true
    is Double -> !v.isNaN() && !v.isInfinite() && v == Math.floor(v)
    else -> false
}

/** A positive whole frequency in hertz. */
internal fun isHz(v: Any?): Boolean = when (v) {
    is Int, is Long, is Short, is Byte -> (v as Number).toLong() > 0
    is Double -> v > 0 && v == Math.floor(v)
    else -> false
}

/** An integer read from a JSON number, or null when it is not one. */
internal fun intValue(v: Any?): Int? = when (v) {
    is Int -> v
    is Long -> v.toInt()
    is Short -> v.toInt()
    is Byte -> v.toInt()
    is Double -> if (v == Math.floor(v)) v.toInt() else null
    else -> null
}

/** A quoted JSON string, as `JSON.stringify` writes one, for naming a refused value in a message. */
internal fun jsonQuote(s: String): String = buildString {
    append('"')
    for (c in s) when (c) {
        '"' -> append("\\\"")
        '\\' -> append("\\\\")
        '\n' -> append("\\n")
        '\r' -> append("\\r")
        '\t' -> append("\\t")
        else -> append(c)
    }
    append('"')
}

/** JavaScript truthiness for a JSON value: null, false, zero and the empty string are false; everything else is true. */
internal fun jsTruthy(v: Any?): Boolean = when {
    isJsonNull(v) -> false
    v is Boolean -> v
    v is Number -> v.toDouble() != 0.0
    v is String -> v.isNotEmpty()
    else -> true
}

/** How a JavaScript template prints a field: an absent key is "undefined" and JSON null is "null". */
internal fun jsText(obj: JSONObject, key: String): String = when {
    !obj.has(key) -> "undefined"
    isJsonNull(obj.opt(key)) -> "null"
    else -> obj.opt(key)!!.toString()
}

/** How a JavaScript template prints a list member: absent is "undefined" and JSON null is "null". */
internal fun jsText(value: Any?): String = when {
    value == null -> "undefined"
    isJsonNull(value) -> "null"
    else -> value.toString()
}
/**
 * Whole hertz from a decimal string, without floating point: "146.520000" is 146520000, never 146519999.9999.
 * A sixth decimal is the finest a hertz can hold, so a seventh is allowed only when it is zero. Returns null when
 * the text is not such a number.
 */
fun hertz(text: String?): Long? {
    val s = text?.trim().orEmpty()
    if (!Regex("^\\d+(\\.\\d+)?$").matches(s)) return null
    val parts = s.split(".")
    val whole = parts[0]
    val frac = if (parts.size > 1) parts[1] else ""
    if (frac.length > 6 && frac.drop(6).any { it != '0' }) return null
    val digits = (whole + frac.take(6)).trimStart('0')
    if (digits.isEmpty()) return 0L
    val scaled = BigInteger(digits).multiply(BigInteger.TEN.pow(maxOf(0, 6 - frac.length)))
    return if (scaled > BigInteger.valueOf(Long.MAX_VALUE)) null else scaled.toLong()
}

/**
 * Tenths of Hz from CHIRP's tone column, a decimal like "123.0" or "88.5". Whole numbers, not floats: 123.0 is
 * 1230, never 1229.9999. A hundredth is allowed only when it is zero, as in [hertz].
 */
fun tenths(text: String?): Long? {
    val s = text?.trim().orEmpty()
    if (!Regex("^\\d+(\\.\\d+)?$").matches(s)) return null
    val parts = s.split(".")
    val whole = parts[0]
    val frac = if (parts.size > 1) parts[1] else ""
    if (frac.length > 1 && frac.drop(1).any { it != '0' }) return null
    val digits = (whole + frac.take(1)).trimStart('0')
    if (digits.isEmpty()) return 0L
    val scaled = BigInteger(digits).multiply(BigInteger.TEN.pow(maxOf(0, 1 - frac.length)))
    return if (scaled > BigInteger.valueOf(Long.MAX_VALUE)) null else scaled.toLong()
}

/**
 * The shared channel file: parse, check, serialize and the transmit-band rules, exactly as
 * `shared/channels/FORMAT.md` and `shared/channels/channels.mjs` have them. This port adds no exception of its own,
 * and the frozen vectors in `src/test/resources/channels/vectors.json` are generated from that module.
 */
object ChannelFile {

    /**
     * Reads a channel file and refuses a bad one. The problems, if any, go in the thrown message with the channel
     * and field named. The limits are the format's own; a caller checks a radio's limits separately with [check].
     */
    fun parse(text: String): JSONObject {
        val value = try {
            JSONTokener(text).nextValue()
        } catch (e: Exception) {
            throw IllegalArgumentException("not JSON: ${e.message}")
        }
        // org.json reads an unquoted word as a string, which JSON.parse refuses. A bare word is therefore not JSON,
        // while a quoted string, a number, true, false and null are, whatever they mean as a file.
        if (!isJsonText(text, value)) {
            throw IllegalArgumentException("not JSON: $text is not valid JSON")
        }
        // JSON null, a number or a string parses fine and then means nothing: say so rather than opening an empty
        // page. An array is an object in JavaScript but has no channels list, so it is refused the same way.
        if (value !is JSONObject) {
            if (value is JSONArray) throw IllegalArgumentException("not a channel file: it has no channels list")
            val kind = when {
                isJsonNull(value) -> "null"
                value is String -> "string"
                value is Boolean -> "boolean"
                value is Number -> "number"
                else -> "object"
            }
            throw IllegalArgumentException("not a channel file: the JSON is $kind")
        }
        if (value.opt("channels") !is JSONArray) {
            throw IllegalArgumentException("not a channel file: it has no channels list")
        }
        val problems = check(value)
        if (problems.isNotEmpty()) {
            throw IllegalArgumentException(problems.joinToString("\n") { "${it.channel}.${it.field}: ${it.message}" })
        }
        return value
    }

    /**
     * Whether [text] is the JSON that [value] came from, strictly. org.json reads `not json` as the string
     * `not json`, so a scalar is only JSON when the text spells it the way JSON does: a quoted string, a number,
     * `true`, `false` or `null`. An object or an array is whatever org.json made of it.
     */
    private fun isJsonText(text: String, value: Any?): Boolean {
        val t = text.trim()
        if (t.isEmpty()) return false
        return when {
            value is JSONObject || value is JSONArray -> true
            value is String -> t.startsWith("\"")
            value is Boolean -> t == "true" || t == "false"
            isJsonNull(value) -> t == "null"
            value is Number -> Regex("^-?\\d+(\\.\\d+)?([eE][+-]?\\d+)?$").matches(t)
            else -> false
        }
    }

    /** The problems in [file], each named by channel and field. Writes nothing. */
    fun check(file: JSONObject, limits: Limits = Limits.DEFAULT): List<Problem> {
        val l = limits
        val problems = mutableListOf<Problem>()
        if (file.opt("format") != l.format) problems += Problem("-", "format", "format must be ${l.format}")
        if (intValue(file.opt("version")) != l.version) {
            problems += Problem("-", "version", "version must be ${l.version}")
        }
        if (file.opt("channels") !is JSONArray) problems += Problem("-", "channels", "channels must be a list")
        val channels = if (file.opt("channels") is JSONArray) file.getJSONArray("channels") else JSONArray()
        if (channels.length() > l.maxChannels) {
            problems += Problem("-", "channels", "${channels.length()} channels, the limit is ${l.maxChannels}")
        }
        val ids = mutableSetOf<String>()
        for (i in 0 until channels.length()) {
            val c = channels.opt(i)
            val rawId = (c as? JSONObject)?.opt("id")
            val at = if (c is JSONObject && jsTruthy(rawId)) rawId.toString() else "-"
            if (c !is JSONObject) {
                problems += Problem(at, "channel", "not an object")
                continue
            }
            val id = c.opt("id")
            if (id !is String || id.isEmpty()) problems += Problem(at, "id", "id is required")
            else if (ids.contains(id)) problems += Problem(at, "id", "duplicate id $id")
            else ids.add(id)
            val name = c.opt("name")
            if (name !is String || name.isEmpty()) problems += Problem(at, "name", "name is required")
            else if (l.maxName > 0 && name.length > l.maxName) {
                problems += Problem(at, "name", "name is ${name.length} characters, the limit is ${l.maxName}")
            } else if (l.maxNameBytes > 0 && name.toByteArray(Charsets.UTF_8).size > l.maxNameBytes) {
                val bytes = name.toByteArray(Charsets.UTF_8).size
                problems += Problem(at, "name", "name is $bytes bytes, the limit is ${l.maxNameBytes}")
            }
            if (!isHz(c.opt("rxHz"))) problems += Problem(at, "rxHz", "rxHz must be whole hertz")
            if (!c.has("txHz")) problems += Problem(at, "txHz", "txHz must be whole hertz or null")
            else if (!isJsonNull(c.opt("txHz")) && !isHz(c.opt("txHz"))) {
                problems += Problem(at, "txHz", "txHz must be whole hertz or null")
            }
            val mode = c.opt("mode")
            val modeOk = mode is String && MODES.contains(mode) && (l.modes?.contains(mode) ?: true)
            if (!modeOk) problems += Problem(at, "mode", "mode ${jsText(c, "mode")} is not allowed")
            if (mode == "dPMR" && !isJsonNull(c.opt("txHz"))) problems += Problem(at, "txHz", "dPMR is receive only; txHz must be null")
            val power = c.opt("power")
            if (power !is String || !POWER.contains(power)) {
                problems += Problem(at, "power", "power ${jsText(c, "power")} must be radio, low, mid or high")
            }
            checkTone(c, "rxTone", at, problems)
            checkTone(c, "txTone", at, problems)
            if (c.has("scan") && c.opt("scan") !is Boolean) problems += Problem(at, "scan", "scan must be true or false")
            if (c.has("squelch") && !isWholeNumber(c.opt("squelch"))) {
                problems += Problem(at, "squelch", "squelch must be a whole number")
            }
        }
        if (file.has("zones") && file.opt("zones") !is JSONArray) problems += Problem("-", "zones", "zones must be a list")
        val zones = if (file.opt("zones") is JSONArray) file.getJSONArray("zones") else JSONArray()
        if (zones.length() > l.maxZones) {
            problems += Problem("-", "zones", "${zones.length()} zones, the limit is ${l.maxZones}")
        }
        for (i in 0 until zones.length()) {
            val z = zones.opt(i)
            val rawName = if (z is JSONObject) z.opt("name") else null
            val at = if (z is JSONObject && jsTruthy(rawName)) rawName.toString() else "-"
            if (z !is JSONObject) {
                problems += Problem(at, "zone", "not an object")
                continue
            }
            val name = z.opt("name")
            if (name !is String || name.isEmpty()) problems += Problem(at, "name", "zone name is required")
            val members = if (z.opt("members") is JSONArray) z.getJSONArray("members") else JSONArray()
            for (m in 0 until members.length()) {
                val member = members.opt(m)
                if (member !is String || !ids.contains(member)) {
                    problems += Problem(at, "member", "zone member ${jsText(member)} is not a channel")
                }
            }
        }
        return problems
    }

    private fun checkTone(c: JSONObject, key: String, at: String, problems: MutableList<Problem>) {
        // A tone field that is missing is a problem, as it is in the reference: only an explicit null means none.
        if (!c.has(key)) {
            problems += Problem(at, key, "$key must be null or an object")
            return
        }
        val t = c.opt(key)
        if (isJsonNull(t)) return
        if (t !is JSONObject) {
            problems += Problem(at, key, "$key must be null or an object")
            return
        }
        val type = t.opt("type")
        if (type != "ctcss" && type != "dcs") {
            problems += Problem(at, key, "$key type must be ctcss or dcs")
            return
        }
        if (type == "ctcss" && !isWholeNumber(t.opt("tenthsHz"))) {
            problems += Problem(at, key, "$key tenthsHz must be a whole number")
        }
        if (type == "dcs" && (t.opt("code") !is String || !Regex("^[0-7]{3}$").matches(t.optString("code")))) {
            problems += Problem(at, key, "$key code must be three octal digits")
        }
    }

    /** Writes a channel file: two spaces, a trailing newline, and `extra` untouched. */
    fun serialize(file: JSONObject): String = file.toString(2) + "\n"

    /**
     * MHz with the exact hertz, trailing zeros off: 145123456 is `145.123456`, 446006250 is `446.00625` and
     * 146520000 is `146.52`. Five decimals rounds 145123456 to 145123460, which a person who changed only the
     * name would then save as a changed frequency.
     */
    fun mhz(hz: Long): String {
        val whole = hz / 1_000_000
        val frac = hz % 1_000_000
        if (frac == 0L) return "$whole"
        val digits = frac.toString().padStart(6, '0').trimEnd('0')
        return "$whole.$digits"
    }

    /** Whether [hz] is inside any band. The edges are included; an empty or missing list allows nothing. */
    fun txAllowed(hz: Long?, bands: List<Band>): Boolean {
        if (hz == null) return false
        return bands.any { hz >= it.lowHz && hz <= it.highHz }
    }

    /**
     * The notice for a transmit outside [bands], naming the ranges, or null when the transmit is null or inside.
     * Shown, never applied: the file is not changed silently.
     */
    fun txNotice(hz: Long?, bands: List<Band>): String? {
        if (hz == null || txAllowed(hz, bands)) return null
        val ranges = bands.joinToString(" and ") { "${mhz(it.lowHz)}-${mhz(it.highHz)} MHz" }
        return "transmit is off on this radio outside $ranges"
    }

    /** What a CHIRP CSV cannot carry from [file]: `zones` and `digital fields`, each only when the file has any. */
    fun chirpLoss(file: JSONObject): List<String> {
        val lost = mutableListOf<String>()
        val zones = if (file.opt("zones") is JSONArray) file.getJSONArray("zones") else JSONArray()
        if (zones.length() > 0) lost += "zones"
        val channels = if (file.opt("channels") is JSONArray) file.getJSONArray("channels") else JSONArray()
        val digital = (0 until channels.length()).any { i ->
            !isJsonNull(channels.optJSONObject(i)?.opt("digital"))
        }
        if (digital) lost += "digital fields"
        return lost
    }

    /**
     * Sets `txHz` to null on every channel outside [bands] and returns one message for each, naming the channel.
     * The file is changed.
     */
    fun lockTx(file: JSONObject, bands: List<Band>): List<Problem> {
        val messages = mutableListOf<Problem>()
        val channels = if (file.opt("channels") is JSONArray) file.getJSONArray("channels") else return messages
        for (i in 0 until channels.length()) {
            val c = channels.opt(i) as? JSONObject ?: continue
            val tx = c.opt("txHz")
            if (isJsonNull(tx)) continue
            val hz = (tx as? Number)?.toLong() ?: continue
            if (txAllowed(hz, bands)) continue
            messages += Problem(
                jsText(c, "id"),
                "txHz",
                "$hz is outside the allowed bands; transmit off",
            )
            c.put("txHz", JSONObject.NULL)
        }
        return messages
    }
}

package com.billmongan.galena.companion.channels

import org.json.JSONArray
import org.json.JSONObject
import org.json.JSONTokener
import org.junit.Assert.assertTrue
import org.junit.Assert.fail
import org.junit.Test
import java.io.BufferedReader
import java.math.BigDecimal

/**
 * Replays every frozen vector in `src/test/resources/channels/vectors.json`, made by
 * `tools/channels/freeze-channels.mjs` straight out of `shared/channels/channels.mjs`.
 *
 * Freezing exists so the phone's copy of the channel rules cannot drift from the web page's. Both sides read the
 * same file, so a mismatch is a bug in one of the two ports rather than a second set of rules.
 */
class ChannelVectorsTest {

    private val vectors: JSONObject =
        javaClass.getResourceAsStream("/channels/vectors.json")!!.use { stream ->
            JSONTokener(BufferedReader(stream.reader(Charsets.UTF_8))).nextValue() as JSONObject
        }

    @Test
    fun everyFrozenCaseMatches() {
        val cases = vectors.getJSONArray("cases")
        for (i in 0 until cases.length()) {
            val c = cases.getJSONObject(i)
            val name = c.getString("name")
            try {
                replay(c)
            } catch (e: AssertionError) {
                throw AssertionError("$name: ${e.message}", e)
            }
        }
    }

    private fun replay(c: JSONObject) {
        val kind = c.getString("kind")
        val args = c.getJSONArray("args")
        val wanted = if (c.has("err")) c.getString("err") else null
        val ok = if (c.has("ok")) c.get("ok") else null
        val at = "`${c.getString("name")}`"

        fun expectError(run: () -> Any?) {
            val message = try {
                run()
                null
            } catch (e: Exception) {
                e.message
            }
            if (message == null) fail("$at: the reference refused this and the port accepted it")
            // A JSON parser's own wording belongs to the library, not to the format. Only the refusal and its
            // prefix are ours, so a malformed-JSON case checks those and nothing else.
            if (wanted != null && wanted.startsWith("not JSON:")) {
                assertTrue("$at: wanted $wanted, got $message", message?.startsWith("not JSON:") == true)
            } else {
                assertTrue("$at: wanted:\n$wanted\ngot:\n$message", message == wanted)
            }
        }

        when (kind) {
            "hertz" -> {
                expectOk(at, ok, hertz(string(args, 0)))
            }
            "tenths" -> expectOk(at, ok, tenths(string(args, 0)))
            "parse" -> {
                // A structured file travels as the marker and its JSON; the reference serializes it back to text
                // before parsing, so the port does the same. A plain string is already text.
                val first = args.opt(0)
                val text = if (first is String && first.startsWith(MARKER)) {
                    ChannelFile.serialize(jsonValue(first) as JSONObject)
                } else {
                    (first as? String) ?: ""
                }
                if (wanted != null) expectError { ChannelFile.parse(text) }
                else {
                    // The reference's answer is its own serialization of the parsed file. org.json keeps a HashMap
                    // on the JVM and a LinkedHashMap on Android, so the text's key order is the platform's, not the
                    // format's; the data is what must match.
                    expectOk(at, JSONTokener(ok as String).nextValue(), ChannelFile.parse(text))
                }
            }
            "check" -> {
                val file = json(args, 0)
                val limits = Limits.fromJson(json(args, 1))
                val problems = ChannelFile.check(file, limits)
                val actual = JSONArray()
                for (p in problems) {
                    actual.put(JSONObject().put("channel", p.channel).put("field", p.field).put("message", p.message))
                }
                expectOk(at, ok, actual)
            }
            "txAllowed" -> {
                val hz = (args.opt(0) as Number).toLong()
                expectOk(at, ok, ChannelFile.txAllowed(hz, bands(jsonArray(args, 1))))
            }
            "lockTx" -> {
                val file = json(args, 0)
                val before = JSONObject(file.toString())
                val messages = ChannelFile.lockTx(file, bands(jsonArray(args, 1)))
                val listed = JSONArray()
                for (m in messages) {
                    listed.put(JSONObject().put("channel", m.channel).put("field", m.field).put("message", m.message))
                }
                val actual = JSONObject().put("messages", listed)
                    .put("before", before).put("after", JSONObject(file.toString()))
                expectOk(at, ok, actual)
            }
            "chirpFrom" -> {
                val text = string(args, 0)
                if (wanted != null) expectError { ChirpCsv.fromChirpCsv(text) }
                else expectOk(at, ok, ChirpCsv.fromChirpCsv(text))
            }
            "chirpTo" -> {
                if (wanted != null) expectError { ChirpCsv.toChirpCsv(json(args, 0)) }
                else expectOk(at, ok, ChirpCsv.toChirpCsv(json(args, 0)))
            }
            else -> fail("$at: unknown case kind $kind")
        }
    }

    private fun expectOk(at: String, wanted: Any?, actual: Any?) {
        if (!same(wanted, actual)) {
            fail("$at: wanted ${show(wanted)} got ${show(actual)}")
        }
    }

    private fun show(v: Any?): String = when (v) {
        is String -> v
        is JSONObject -> v.toString(2)
        is JSONArray -> v.toString(2)
        else -> v.toString()
    }

    /// Structural equality that treats every JSON number as a value rather than a Java type, so an int read from
    /// the frozen file matches a long the port produced.
    private fun same(wanted: Any?, actual: Any?): Boolean {
        if (isJsonNull(wanted) || isJsonNull(actual)) return isJsonNull(wanted) && isJsonNull(actual)
        if (wanted is JSONObject && actual is JSONObject) {
            if (wanted.keySet() != actual.keySet()) return false
            return wanted.keySet().all { same(wanted.get(it), actual.get(it)) }
        }
        if (wanted is JSONArray && actual is JSONArray) {
            if (wanted.length() != actual.length()) return false
            return (0 until wanted.length()).all { same(wanted.get(it), actual.get(it)) }
        }
        if (wanted is Number && actual is Number) {
            return BigDecimal(wanted.toString()).compareTo(BigDecimal(actual.toString())) == 0
        }
        return wanted == actual
    }

    private fun string(args: JSONArray, i: Int): String = args.opt(i) as? String ?: ""

    /// An argument is a JSON value only when the generator marked it, so a string that happens to look like JSON is
    /// never mistaken for one.
    private fun json(args: JSONArray, i: Int): JSONObject = jsonValue(args.opt(i)) as JSONObject

    private fun jsonArray(args: JSONArray, i: Int): JSONArray = jsonValue(args.opt(i)) as JSONArray

    private fun bands(v: Any?): List<Band> {
        val a = v as JSONArray
        return (0 until a.length()).map { i ->
            val b = a.getJSONObject(i)
            Band(b.getLong("lowHz"), b.getLong("highHz"))
        }
    }

    private fun jsonValue(v: Any?): Any? = when {
        v is String && v.startsWith(MARKER) -> JSONTokener(v.substring(MARKER.length)).nextValue()
        else -> v
    }

    private companion object {
        const val MARKER = "\u0000json:"
    }
}

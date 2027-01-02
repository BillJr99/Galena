package com.billmongan.galena.flasher

import org.json.JSONArray
import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test
import java.io.File
import java.util.Base64

/** The shared made-up GTV1 vectors against the app's check (tools/galena/tests/gtv1-vectors.json). */
class Gtv1Test {
    private fun vectors(): JSONObject {
        var dir = File(System.getProperty("user.dir")).absoluteFile
        while (true) {
            val f = File(dir, "tools/galena/tests/gtv1-vectors.json")
            if (f.isFile) return JSONObject(f.readText())
            dir = dir.parentFile ?: error("gtv1-vectors.json not found above ${System.getProperty("user.dir")}")
        }
    }

    // The same fixed LCG as tools/tetra/gen_gtv1_vectors.py makes the random cases.
    private var lcg = 0xc0de1234
    private fun lcgBytes(n: Int): ByteArray {
        val out = ByteArray(n)
        for (i in 0 until n) {
            lcg = lcg * 1664525 + 1013904223
            out[i] = (lcg ushr 24).toByte()
        }
        return out
    }

    private fun hex(h: String): ByteArray {
        val out = ByteArray(h.length / 2)
        for (i in out.indices) out[i] = h.substring(i * 2, i * 2 + 2).toInt(16).toByte()
        return out
    }

    private fun apply(base: ByteArray, c: JSONObject): ByteArray {
        if (c.has("bytes")) return hex(c.getString("bytes"))
        return when (c.optString("op", "valid")) {
            "truncate" -> base.copyOf(c.getInt("len"))
            "append" -> ByteArray(Gtv1.SIZE + 1).also {
                base.copyInto(it); it[Gtv1.SIZE] = c.getInt("byte").toByte()
            }
            "erase" -> ByteArray(Gtv1.SIZE).also { it.fill(0xFF.toByte()) }
            "flip" -> ByteArray(base.size).also {
                base.copyInto(it); val a = c.getInt("at"); it[a] = (it[a].toInt() xor c.getInt("mask")).toByte()
            }
            "set" -> ByteArray(base.size).also {
                base.copyInto(it); it[c.getInt("at")] = c.getInt("byte").toByte()
            }
            "erase-from" -> ByteArray(base.size).also {
                base.copyInto(it); for (i in c.getInt("at") until it.size) it[i] = 0xFF.toByte()
            }
            "random" -> lcgBytes(Gtv1.SIZE)
            "random-from" -> ByteArray(base.size).also {
                base.copyInto(it); lcgBytes(it.size - c.getInt("at")).copyInto(it, c.getInt("at"))
            }
            else -> base
        }
    }

    @Test fun everySharedVectorMatches() {
        val doc = vectors()
        val base = Base64.getDecoder().decode(doc.getString("valid"))
        assertEquals(doc.getInt("size"), base.size)
        val cases: JSONArray = doc.getJSONArray("cases")
        for (i in 0 until cases.length()) {
            val c = cases.getJSONObject(i)
            val got = Gtv1.validate(apply(base, c))
            val expect = c.getString("expect")
            if (expect == "ok") assertNull("${c.getString("name")}: $got", got)
            else assertEquals(c.getString("name"), expect, got)
        }
    }

    @Test fun theValidVectorIsAcceptedAndNotMistakenForTheWrongSize() {
        val base = Base64.getDecoder().decode(vectors().getString("valid"))
        assertNull(Gtv1.validate(base))
        assertEquals("short", Gtv1.validate(base.copyOf(Gtv1.SIZE - 1)))
        assertEquals("long", Gtv1.validate(ByteArray(Gtv1.SIZE + 1).also { base.copyInto(it) }))
    }
}

package com.billmongan.galena.companion.update

import java.io.ByteArrayOutputStream
import java.io.InputStream
import java.net.HttpURLConnection
import java.net.URI

/**
 * The one network call: https, a GitHub host, at most [maxBytes], and a redirect only to another
 * allowed host. Nothing about the phone goes with the request.
 */
internal class HttpsGet(private val maxBytes: Int = 32 * 1024 * 1024) : HttpGet {
    override fun get(url: String): ByteArray {
        var current = url
        repeat(4) {
            require(ReleaseHosts.allows(current)) { "that address is not one this app talks to" }
            val conn = (URI(current).toURL().openConnection() as HttpURLConnection).apply {
                connectTimeout = 15_000
                readTimeout = 30_000
                instanceFollowRedirects = false
                setRequestProperty("Accept", "application/vnd.github+json")
                setRequestProperty("User-Agent", "Galena-Companion")
            }
            try {
                val code = conn.responseCode
                if (code in 300..399) {
                    val next = conn.getHeaderField("Location") ?: error("the release redirected with no address")
                    current = URI(current).resolve(next).toString()
                    return@repeat
                }
                require(code == 200) { "the release answered $code" }
                return conn.inputStream.use { readCapped(it) }
            } finally {
                conn.disconnect()
            }
        }
        error("the release redirected too many times")
    }

    private fun readCapped(stream: InputStream): ByteArray {
        val out = ByteArrayOutputStream()
        val buf = ByteArray(16 * 1024)
        var total = 0
        while (true) {
            val n = stream.read(buf)
            if (n < 0) break
            total += n
            require(total <= maxBytes) { "the answer is larger than this app will download" }
            out.write(buf, 0, n)
        }
        return out.toByteArray()
    }
}

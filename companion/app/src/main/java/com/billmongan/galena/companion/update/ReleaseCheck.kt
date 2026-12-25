package com.billmongan.galena.companion.update

import org.json.JSONObject
import java.net.URI

/** One file a release carries. */
internal data class ReleaseAsset(val name: String, val url: String)

/** What the latest release says, and nothing else. */
internal data class Release(val tag: String, val assets: List<ReleaseAsset>)

/** One HTTPS GET. A test serves bytes from memory; the app's own goes to the network. */
internal interface HttpGet {
    /** The whole answer, or an exception. Never a redirect the caller has to follow. */
    fun get(url: String): ByteArray
}

/**
 * The hosts this app talks to. The release page comes from GitHub's API, the files from GitHub's own
 * download hosts; any other address is refused before a socket is opened.
 */
internal object ReleaseHosts {
    private val allowed = setOf(
        "api.github.com",
        "github.com",
        "objects.githubusercontent.com",
        "release-assets.githubusercontent.com",
    )

    /** True when [url] is https on one of [allowed], with no port, no user info and no host tricks. */
    fun allows(url: String): Boolean {
        val u = runCatching { URI(url) }.getOrNull() ?: return false
        val host = u.host?.lowercase() ?: return false
        return u.scheme == "https" && host in allowed && (u.port == -1 || u.port == 443) && u.userInfo == null
    }
}

/**
 * The release page's JSON and its `SHA256SUMS`, read with `org.json`, the parser the channel rules
 * already use, so a malformed release fails closed instead of half-parsing.
 */
internal object ReleaseCheck {
    /** The latest release, whatever it holds. Nothing about this phone goes with the request. */
    const val API = "https://api.github.com/repos/BillJr99/Galena/releases/latest"

    /** The companion APK in a release, as the release lane names it. */
    const val APK_PREFIX = "GalenaCompanion-"

    /** The digest list every Galena release carries. */
    const val SUMS_NAME = "SHA256SUMS"

    private val SUM_LINE = Regex("""^([0-9a-fA-F]{64})\s+\*?(.+)$""")

    /** The tag and the assets. A release with no tag is not a release. */
    fun parse(json: String): Release {
        val o = JSONObject(json)
        val tag = o.optString("tag_name").trim()
        require(tag.isNotEmpty()) { "the release has no tag" }
        val arr = o.optJSONArray("assets") ?: return Release(tag, emptyList())
        val assets = (0 until arr.length()).mapNotNull { i ->
            val a = arr.optJSONObject(i) ?: return@mapNotNull null
            val name = a.optString("name").trim()
            val url = a.optString("browser_download_url").trim()
            if (name.isEmpty() || url.isEmpty()) null else ReleaseAsset(name, url)
        }
        return Release(tag, assets)
    }

    /** The `<sha256>  <name>` lines of a SHA256SUMS file, as name to lower-case digest. */
    fun sums(text: String): Map<String, String> = text.lineSequence().mapNotNull { line ->
        val m = SUM_LINE.matchEntire(line.trim()) ?: return@mapNotNull null
        m.groupValues[2].trim() to m.groupValues[1].lowercase()
    }.toMap()

    /** True when [s] is 64 hex digits, the only shape a SHA-256 is compared in. */
    fun isDigest(s: String): Boolean = s.length == 64 && s.all { it in '0'..'9' || it in 'a'..'f' }

    /** `v1.2.3` to `1.2.3`; a tag without a `v` is kept as it is. */
    fun versionName(tag: String): String = tag.removePrefix("v").trim()
}

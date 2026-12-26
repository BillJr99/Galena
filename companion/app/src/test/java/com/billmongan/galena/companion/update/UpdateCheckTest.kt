package com.billmongan.galena.companion.update

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.File
import java.nio.file.Files

/** A release page, its sums file and one APK, all from memory. A request for anything else is a bug. */
private class FakeGet(private val routes: Map<String, ByteArray>) : HttpGet {
    val asked = mutableListOf<String>()
    override fun get(url: String): ByteArray {
        asked += url
        return routes[url] ?: error("no such address: $url")
    }
}

/** The phone's answer for a downloaded file, chosen by the test. */
private class FakeFacts(
    private val versionCode: Int?,
    private val signer: String?,
) : ApkFacts {
    val read = mutableListOf<File>()
    override fun apkVersionCode(apk: File): Int? {
        read += apk
        return versionCode
    }
    override fun apkSignerSha256(apk: File): String? = signer
}

private class FakeInstalled(
    override val installedVersionCode: Int = 100,
    override val installedSignerSha256: String? = SIGNER,
    override val installedDebuggable: Boolean = false,
) : InstalledApp

private const val SIGNER = "aa00"
private const val OTHER_SIGNER = "bb11"

private const val APK_URL = "https://objects.githubusercontent.com/galena/GalenaCompanion-1.2.3.apk"
private const val SUMS_URL = "https://objects.githubusercontent.com/galena/SHA256SUMS"
private val APK_BYTES = "a fake apk body".toByteArray()

private fun releaseJson(vararg assets: Pair<String, String>, tag: String = "v1.2.3"): String {
    val list = assets.joinToString(",") { (name, url) ->
        """{"name":"$name","browser_download_url":"$url"}"""
    }
    return """{"tag_name":"$tag","assets":[$list]}"""
}

/** One release with exactly the shape the release lane promises: the APK and its SHA256SUMS. */
private fun goodRoutes(
    apk: ByteArray = APK_BYTES,
    apkName: String = "GalenaCompanion-1.2.3.apk",
    apkUrl: String = APK_URL,
    digest: String = sha256Hex(apk),
    sumsUrl: String = SUMS_URL,
): Map<String, ByteArray> = mapOf(
    ReleaseCheck.API to releaseJson(apkName to apkUrl, ReleaseCheck.SUMS_NAME to sumsUrl).toByteArray(),
    sumsUrl to "$digest  $apkName\n".toByteArray(),
    apkUrl to apk,
)

private fun cache(): File = Files.createTempDirectory("galena-update").toFile()

private fun updateCheck(routes: Map<String, ByteArray>, facts: ApkFacts, installed: InstalledApp = FakeInstalled(), dir: File = cache()) =
    UpdateCheck(FakeGet(routes), facts, installed, dir)

/** Every case below, on fakes: no network, no phone. */
class UpdateCheckTest {

/** A good release is accepted, and only the three expected addresses were asked for. */
@Test fun aReleaseThatPassesEveryCheckIsReady() {
    val get = FakeGet(goodRoutes())
    val dir = cache()
    val c = UpdateCheck(get, FakeFacts(101, SIGNER), FakeInstalled(), dir).check()
    assertTrue("refused: $c", c is Checked.Ready)
    val u = (c as Checked.Ready).update
    assertEquals("1.2.3", u.versionName)
    assertEquals(101, u.versionCode)
    assertEquals(sha256Hex(APK_BYTES), u.sha256)
    assertEquals(SIGNER, u.signerSha256)
    assertTrue(u.apk.isFile)
    assertEquals(listOf(ReleaseCheck.API, SUMS_URL, APK_URL), get.asked)
}

/** A file whose digest is not the one the release lists is never kept, let alone installed. */
@Test fun aWrongDigestIsRefusedAndNothingIsKept() {
    val dir = cache()
    val c = updateCheck(goodRoutes(digest = "0".repeat(64)), FakeFacts(101, SIGNER), dir = dir).check()
    assertTrue(c is Checked.Refused)
    assertTrue((c as Checked.Refused).why.contains("SHA-256"))
    assertFalse("a refused download left a file in the cache", dir.listFiles().orEmpty().any { it.isFile })
}

/** A truncated download is the same refusal: the digest it hashes to is not the listed one. */
@Test fun aTruncatedDownloadIsRefused() {
    val short = APK_BYTES.copyOfRange(0, 5)
    val c = updateCheck(goodRoutes(apk = short, digest = sha256Hex(APK_BYTES)), FakeFacts(101, SIGNER)).check()
    assertTrue(c is Checked.Refused)
    assertTrue((c as Checked.Refused).why.contains("SHA-256"))
}

/** An older or equal build is never installed, and the file goes with it. */
@Test fun anOlderOrEqualBuildIsRefused() {
    for (code in listOf(100, 99)) {
        val dir = cache()
        val c = updateCheck(goodRoutes(), FakeFacts(code, SIGNER), dir = dir).check()
        assertTrue("version $code was accepted", c is Checked.Refused)
        assertTrue((c as Checked.Refused).why.contains("older or equal"))
        assertFalse(dir.listFiles().orEmpty().any { it.isFile })
    }
}

/** A newer build signed by another certificate cannot update this install. */
@Test fun aDifferentSignerIsRefused() {
    val dir = cache()
    val c = updateCheck(goodRoutes(), FakeFacts(101, OTHER_SIGNER), dir = dir).check()
    assertTrue(c is Checked.Refused)
    assertTrue((c as Checked.Refused).why.contains("different certificate"))
    assertFalse(dir.listFiles().orEmpty().any { it.isFile })
}

/** A file PackageManager cannot read as an APK is refused, and deleted. */
@Test fun aFileThatIsNotAnApkIsRefused() {
    val dir = cache()
    val c = updateCheck(goodRoutes(), FakeFacts(null, SIGNER), dir = dir).check()
    assertTrue(c is Checked.Refused)
    assertTrue((c as Checked.Refused).why.contains("not a readable APK"))
    assertFalse(dir.listFiles().orEmpty().any { it.isFile })
}

/** A release whose sums file forgets the APK is refused before a byte is downloaded. */
@Test fun aSumsFileWithoutTheApkIsRefused() {
    val routes = goodRoutes().toMutableMap()
    routes[SUMS_URL] = ("0".repeat(64) + "  something-else.apk\n").toByteArray()
    val get = FakeGet(routes)
    val c = UpdateCheck(get, FakeFacts(101, SIGNER), FakeInstalled(), cache()).check()
    assertTrue(c is Checked.Refused)
    assertTrue((c as Checked.Refused).why.contains("does not list"))
    assertFalse("the APK was downloaded anyway", get.asked.contains(APK_URL))
}

/** A release with no sums file at all is refused. */
@Test fun aReleaseWithoutSumsIsRefused() {
    val routes = mapOf(
        ReleaseCheck.API to releaseJson("GalenaCompanion-1.2.3.apk" to APK_URL).toByteArray(),
        APK_URL to APK_BYTES,
    )
    val c = updateCheck(routes, FakeFacts(101, SIGNER)).check()
    assertTrue(c is Checked.Refused)
    assertTrue((c as Checked.Refused).why.contains("SHA256SUMS"))
}

/** A release that names two companion APKs is refused rather than guessed at. */
@Test fun aReleaseWithTwoCompanionApksIsRefused() {
    val routes = mapOf(
        ReleaseCheck.API to releaseJson(
            "GalenaCompanion-1.2.3.apk" to APK_URL,
            "GalenaCompanion-1.2.4.apk" to APK_URL,
            ReleaseCheck.SUMS_NAME to SUMS_URL,
        ).toByteArray(),
        SUMS_URL to ("0".repeat(64) + "  GalenaCompanion-1.2.3.apk\n").toByteArray(),
    )
    val get = FakeGet(routes)
    val c = UpdateCheck(get, FakeFacts(101, SIGNER), FakeInstalled(), cache()).check()
    assertTrue(c is Checked.Refused)
    assertTrue((c as Checked.Refused).why.contains("will not choose"))
    assertTrue("something was downloaded anyway", get.asked.isEmpty() || get.asked.none { it.endsWith(".apk") })
}

/** A flasher-only release (the only kind that ships today) is refused, not installed. */
@Test fun aReleaseWithoutACompanionApkIsRefused() {
    val routes = mapOf(
        ReleaseCheck.API to releaseJson("GalenaFlasher-1.2.3.apk" to APK_URL, ReleaseCheck.SUMS_NAME to SUMS_URL).toByteArray(),
        SUMS_URL to ("0".repeat(64) + "  GalenaFlasher-1.2.3.apk\n").toByteArray(),
    )
    val c = updateCheck(routes, FakeFacts(101, SIGNER)).check()
    assertTrue(c is Checked.Refused)
    assertTrue((c as Checked.Refused).why.contains("no companion APK"))
}

/** An asset whose name carries a path is refused before a byte is fetched or written. */
@Test fun anAssetNameWithAPathIsRefusedBeforeAnyRequest() {
    for (name in listOf("GalenaCompanion-1.2.3-../evil.apk", "GalenaCompanion-1.2.3/evil.apk")) {
        val get = FakeGet(goodRoutes(apkName = name))
        val c = UpdateCheck(get, FakeFacts(101, SIGNER), FakeInstalled(), cache()).check()
        assertTrue("$name was accepted", c is Checked.Refused)
        assertTrue((c as Checked.Refused).why.contains("plain file name"))
        assertFalse("$name was fetched", get.asked.contains(APK_URL))
    }
}

/** An address outside GitHub's own hosts is refused before a socket is opened. */
@Test fun anAssetOutsideGithubHostsIsRefusedBeforeAnyRequest() {
    val url = "https://evil.example/GalenaCompanion-1.2.3.apk"
    val routes = mapOf(
        ReleaseCheck.API to releaseJson("GalenaCompanion-1.2.3.apk" to url, ReleaseCheck.SUMS_NAME to SUMS_URL).toByteArray(),
        SUMS_URL to ("0".repeat(64) + "  GalenaCompanion-1.2.3.apk\n").toByteArray(),
    )
    val get = FakeGet(routes)
    val c = UpdateCheck(get, FakeFacts(101, SIGNER), FakeInstalled(), cache()).check()
    assertTrue(c is Checked.Refused)
    assertTrue((c as Checked.Refused).why.contains("address this app does not talk to"))
    assertFalse("the file was fetched from a host it does not trust", get.asked.contains(url))
}

/** A debug build is signed with Android's debug key, so it never updates itself. */
@Test fun aDebugBuildNeverChecks() {
    val get = FakeGet(goodRoutes())
    val c = UpdateCheck(get, FakeFacts(101, SIGNER), FakeInstalled(installedDebuggable = true), cache()).check()
    assertTrue(c is Checked.Refused)
    assertTrue((c as Checked.Refused).why.contains("not a signed release"))
    assertTrue("a debug build still made a request", get.asked.isEmpty())
}

/** A release page that cannot be read is a refusal, not a crash. */
@Test fun anUnreadableReleaseIsRefused() {
    val c = updateCheck(mapOf(ReleaseCheck.API to "not json".toByteArray()), FakeFacts(101, SIGNER)).check()
    assertTrue(c is Checked.Refused)
    assertTrue((c as Checked.Refused).why.contains("release page could not be read"))
}

/** The host rule, one case at a time. */
@Test fun onlyHttpsOnGithubHostsIsAllowed() {
    val yes = listOf(
        "https://api.github.com/repos/BillJr99/Galena/releases/latest",
        "https://github.com/BillJr99/Galena/releases/download/v1/a.apk",
        "https://objects.githubusercontent.com/x/a.apk",
        "https://release-assets.githubusercontent.com/x/a.apk",
        "https://github.com:443/x",
        "https://github.com/BillJr99/Galena/releases/download/v1/a.apk?x=1",
    )
    yes.forEach { assertTrue(it, ReleaseHosts.allows(it)) }

    val no = listOf(
        "http://github.com/x",
        "https://github.com:8443/x",
        "https://evil.example/x",
        "https://api.github.com.evil.example/x",
        "https://user:@github.com/x",
        "not a url",
    )
    no.forEach { assertFalse(it, ReleaseHosts.allows(it)) }
}

/** The release page's JSON: the tag, the assets, and a missing tag as a refusal. */
@Test fun theReleasePageIsParsed() {
    val r = ReleaseCheck.parse(releaseJson("GalenaCompanion-1.2.3.apk" to APK_URL))
    assertEquals("v1.2.3", r.tag)
    assertEquals(1, r.assets.size)
    assertEquals("GalenaCompanion-1.2.3.apk", r.assets[0].name)
    assertEquals(APK_URL, r.assets[0].url)

    assertEquals(0, ReleaseCheck.parse("""{"tag_name":"v9"}""").assets.size)
}

@Test fun aReleasePageWithoutATagIsNotARelease() {
    var threw = false
    try {
        ReleaseCheck.parse("""{"assets":[]}""")
    } catch (e: IllegalArgumentException) {
        threw = true
    }
    assertTrue("a release with no tag was accepted", threw)
}

/** SHA256SUMS lines: two spaces or a star, both forms `sha256sum` writes, and junk ignored. */
@Test fun sumsLinesAreRead() {
    val text = """
        aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa  one.apk
        bbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbbb *two.apk
        # a comment
        short  three.apk
    """.trimIndent()
    val sums = ReleaseCheck.sums(text)
    assertEquals(2, sums.size)
    assertEquals("a".repeat(64), sums["one.apk"])
    assertEquals("b".repeat(64), sums["two.apk"])
    assertTrue(ReleaseCheck.isDigest("a".repeat(64)))
    assertFalse(ReleaseCheck.isDigest("A".repeat(64)))
    assertFalse(ReleaseCheck.isDigest("a".repeat(63)))
}

/** `v1.2.3` shows as `1.2.3`; a tag with no `v` is kept. */
@Test fun versionNamesComeFromTags() {
    assertEquals("1.2.3", ReleaseCheck.versionName("v1.2.3"))
    assertEquals("1.2.3", ReleaseCheck.versionName("1.2.3"))
}

}

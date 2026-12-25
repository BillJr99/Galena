package com.billmongan.galena.companion.update

import java.io.File

/** A release this install may update to, after every check has passed. */
internal data class Update(
    val versionName: String,
    val versionCode: Int,
    val sha256: String,
    val signerSha256: String,
    val apk: File,
)

/** What one check ended with: a verified update, or the reason there is none. */
internal sealed interface Checked {
    data class Ready(val update: Update) : Checked
    data class Refused(val why: String) : Checked
}

/** The download's own answer, so a refused file is never confused with a missing one. */
private sealed interface Fetched {
    data class Ok(val at: File) : Fetched
    data class No(val why: String) : Fetched
}

/**
 * The whole check, in the order that fails closed: the release page, its SHA256SUMS, the APK, its
 * digest, then the APK's version and certificate against this install.
 *
 * Nothing about the phone is sent. The only requests are the release page, the sums file and the APK,
 * and the file is kept only after its digest, its version and its certificate all match.
 */
internal class UpdateCheck(
    private val get: HttpGet,
    private val facts: ApkFacts,
    private val installed: InstalledApp,
    private val cacheDir: File,
    private val maxApkBytes: Int = 32 * 1024 * 1024,
) {
    fun check(): Checked {
        // A debug build is signed with Android's debug key, so a release could never update it in place.
        if (installed.installedDebuggable) {
            return Checked.Refused("This build is not a signed release, so it never updates itself.")
        }
        val mine = installed.installedSignerSha256
            ?: return Checked.Refused("This install has no signing certificate to compare with.")

        val release = fetchRelease() ?: return Checked.Refused("The release page could not be read.")
        val apks = release.assets.filter { it.name.startsWith(ReleaseCheck.APK_PREFIX) && it.name.endsWith(".apk") }
        if (apks.isEmpty()) return Checked.Refused("Release ${release.tag} carries no companion APK.")
        if (apks.size > 1) {
            return Checked.Refused("Release ${release.tag} carries ${apks.size} companion APKs; this app will not choose one.")
        }
        val asset = apks[0]
        if (asset.name.contains('/') || asset.name.contains('\\') || asset.name.contains("..")) {
            return Checked.Refused("${asset.name} is not a plain file name this app will write.")
        }
        if (!ReleaseHosts.allows(asset.url)) {
            return Checked.Refused("${asset.name} is served from an address this app does not talk to.")
        }

        val sumsAsset = release.assets.firstOrNull { it.name == ReleaseCheck.SUMS_NAME }
            ?: return Checked.Refused("Release ${release.tag} carries no ${ReleaseCheck.SUMS_NAME}.")
        if (!ReleaseHosts.allows(sumsAsset.url)) {
            return Checked.Refused("${ReleaseCheck.SUMS_NAME} is served from an address this app does not talk to.")
        }
        val sums = runCatching { ReleaseCheck.sums(String(get.get(sumsAsset.url), Charsets.UTF_8)) }.getOrNull()
            ?: return Checked.Refused("${ReleaseCheck.SUMS_NAME} could not be read.")
        val want = sums[asset.name] ?: return Checked.Refused("${ReleaseCheck.SUMS_NAME} does not list ${asset.name}.")

        val apk = when (val got = download(asset, want)) {
            is Fetched.No -> return Checked.Refused(got.why)
            is Fetched.Ok -> got.at
        }
        val code = facts.apkVersionCode(apk)
            ?: return refuse("${asset.name} is not a readable APK.", apk)
        val signer = facts.apkSignerSha256(apk)
            ?: return refuse("${asset.name} has no signing certificate this app can read.", apk)
        if (signer != mine) {
            return refuse("${asset.name} is signed by a different certificate, so it cannot update this app.", apk)
        }
        if (code <= installed.installedVersionCode) {
            return refuse(
                "${asset.name} is version $code and this app is ${installed.installedVersionCode}; " +
                    "an older or equal build is never installed.",
                apk,
            )
        }
        return Checked.Ready(
            Update(
                versionName = ReleaseCheck.versionName(release.tag).ifEmpty { "unknown" },
                versionCode = code,
                sha256 = want,
                signerSha256 = signer,
                apk = apk,
            ),
        )
    }

    /** The release page, or null when it cannot be read or is not one this app will use. */
    private fun fetchRelease(): Release? = runCatching {
        ReleaseCheck.parse(String(get.get(ReleaseCheck.API), Charsets.UTF_8))
    }.getOrNull()

    /**
     * The APK, written to the cache only when its digest matches. An old file is removed first, so a
     * refused download never leaves a file that could be installed by mistake.
     */
    private fun download(asset: ReleaseAsset, want: String): Fetched {
        runCatching {
            cacheDir.mkdirs()
            cacheDir.listFiles()?.forEach { it.delete() }
        }
        val bytes = runCatching { get.get(asset.url) }.getOrElse {
            return Fetched.No("${asset.name} could not be downloaded.")
        }
        if (bytes.isEmpty()) return Fetched.No("${asset.name} came back empty.")
        if (bytes.size > maxApkBytes) return Fetched.No("${asset.name} is larger than this app will download.")
        if (sha256Hex(bytes) != want) {
            return Fetched.No("${asset.name} does not match its SHA-256 in ${ReleaseCheck.SUMS_NAME}.")
        }
        val file = File(cacheDir, asset.name)
        return runCatching { file.writeBytes(bytes) }.fold(
            onSuccess = { Fetched.Ok(file) },
            onFailure = { Fetched.No("${asset.name} could not be saved on this phone.") },
        )
    }

    private fun refuse(why: String, apk: File): Checked.Refused {
        apk.delete()
        return Checked.Refused(why)
    }
}

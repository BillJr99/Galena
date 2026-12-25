package com.billmongan.galena.companion.update

import android.content.Context
import android.content.pm.ApplicationInfo
import android.content.pm.PackageInfo
import android.content.pm.PackageManager
import android.os.Build
import java.io.File
import java.security.MessageDigest

/** What the phone says about a downloaded APK, read with PackageManager and never by hand. */
internal interface ApkFacts {
    /** The versionCode of an APK file, or null when the file is not a readable APK. */
    fun apkVersionCode(apk: File): Int?

    /** SHA-256 of the APK's one signing certificate, or null when it has none or has several. */
    fun apkSignerSha256(apk: File): String?
}

/** This install: its version, its certificate, and whether the build is debuggable. */
internal interface InstalledApp {
    val installedVersionCode: Int
    val installedSignerSha256: String?
    val installedDebuggable: Boolean
}

/**
 * The phone's own answer for both the installed app and a downloaded file. Reading the archive through
 * PackageManager keeps the app from parsing an APK itself, so the version and the certificate it trusts
 * are the same ones the installer will use.
 */
internal class AndroidApkFacts(private val ctx: Context) : ApkFacts, InstalledApp {
    override fun apkVersionCode(apk: File): Int? = runCatching {
        versionCodeOf(archive(apk) ?: return null)
    }.getOrNull()

    override fun apkSignerSha256(apk: File): String? = runCatching {
        signerOf(archive(apk) ?: return null)
    }.getOrNull()

    override val installedVersionCode: Int
        get() = runCatching { versionCodeOf(ctx.packageManager.getPackageInfo(ctx.packageName, 0)) }.getOrDefault(0)

    override val installedSignerSha256: String?
        get() = runCatching { signerOf(ctx.packageManager.getPackageInfo(ctx.packageName, signingFlags())) }.getOrNull()

    /** A debug build is signed with Android's debug key, so it can never match a release APK. */
    override val installedDebuggable: Boolean
        get() = (ctx.applicationInfo.flags and ApplicationInfo.FLAG_DEBUGGABLE) != 0

    private fun archive(f: File): PackageInfo? =
        runCatching { ctx.packageManager.getPackageArchiveInfo(f.absolutePath, signingFlags()) }.getOrNull()

    private fun signingFlags(): Int =
        if (Build.VERSION.SDK_INT >= 28) PackageManager.GET_SIGNING_CERTIFICATES else PackageManager.GET_SIGNATURES

    @Suppress("DEPRECATION")
    private fun versionCodeOf(p: PackageInfo): Int =
        if (Build.VERSION.SDK_INT >= 28) p.longVersionCode.toInt() else p.versionCode

    /** One signer's SHA-256. Several signers mean a build this app does not expect, so it says nothing. */
    @Suppress("DEPRECATION")
    private fun signerOf(p: PackageInfo): String? {
        val certs = if (Build.VERSION.SDK_INT >= 28) {
            p.signingInfo?.apkContentsSigners
        } else {
            p.signatures
        } ?: return null
        if (certs.size != 1) return null
        return sha256Hex(certs[0].toByteArray())
    }
}

/** Lower-case hex SHA-256, the form a SHA256SUMS file and the phone both use. */
internal fun sha256Hex(bytes: ByteArray): String {
    val d = MessageDigest.getInstance("SHA-256").digest(bytes)
    val out = StringBuilder(d.size * 2)
    for (b in d) {
        val v = b.toInt() and 0xFF
        out.append(HEX[v ushr 4]).append(HEX[v and 0x0F])
    }
    return out.toString()
}

private const val HEX = "0123456789abcdef"

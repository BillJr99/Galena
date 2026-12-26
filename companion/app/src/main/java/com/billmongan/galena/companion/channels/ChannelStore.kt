package com.billmongan.galena.companion.channels

import android.content.Context
import android.net.Uri
import android.provider.DocumentsContract
import java.io.IOException

/** A file's bytes, for [writeKeepingBackup]. Tests fake this directly, without Android. */
interface ByteFile {
    /** The old bytes, or null when there is none to put back. */
    fun read(): ByteArray?

    /** Replaces the whole contents with [bytes]. */
    fun write(bytes: ByteArray)
}

/**
 * Writes [bytes] over a file, putting the old bytes back when the write fails, so a half-written file is never what
 * the person sees. When the old bytes cannot be put back either, the throw says the file may be damaged, so the
 * screen can say so and keep the text open.
 */
fun writeKeepingBackup(file: ByteFile, bytes: ByteArray) {
    val old = runCatching { file.read() }.getOrNull()
    try {
        file.write(bytes)
    } catch (e: Exception) {
        if (old != null) {
            try {
                file.write(old)
            } catch (restore: Exception) {
                throw IOException(
                    "the new text was not written and the old text could not be put back, so the file may be damaged",
                    restore,
                )
            }
        }
        throw e
    }
}

/** The MIME type a saved file should have, so Android does not append `.txt` to a JSON or CSV file. */
fun mimeFor(format: FileFormat): String = when (format) {
    FileFormat.CHANNELS -> "application/json"
    FileFormat.CHIRP -> "text/csv"
    FileFormat.ADIF -> "text/plain"
}

/** The name to suggest when saving as: the opened name with the extension its format uses. */
fun suggestedName(openedName: String?, format: FileFormat): String {
    val base = openedName?.substringAfterLast('/')?.substringBeforeLast('.')?.takeIf { it.isNotBlank() } ?: "channels"
    return when (format) {
        FileFormat.CHANNELS -> "$base.json"
        FileFormat.CHIRP -> "$base.csv"
        FileFormat.ADIF -> "$base.adif"
    }
}

/**
 * A picked file, through the Storage Access Framework. The old file is copied aside before the target is touched and
 * put back if the write fails, so a half-written file is never what the person sees. Nothing here talks to a radio.
 */
class SafTarget(private val ctx: Context, private val uri: Uri) : SaveTarget {

    /** When the picked file last changed, as its provider reports it. Zero when the provider has no such column. */
    override fun lastModified(): Long = lastModified(ctx, uri)

    override fun write(text: String) {
        val file = object : ByteFile {
            override fun read(): ByteArray? =
                runCatching { ctx.contentResolver.openInputStream(uri)?.use { it.readBytes() } }.getOrNull()

            override fun write(bytes: ByteArray) {
                ctx.contentResolver.openOutputStream(uri, "wt")?.use { out ->
                    out.write(bytes)
                    out.flush()
                } ?: error("Could not open the file for writing.")
            }
        }
        writeKeepingBackup(file, text.toByteArray(Charsets.UTF_8))
    }
}

/** When a picked file last changed, as its provider reports it. Zero when the provider has no such column. */
fun lastModified(ctx: Context, uri: Uri): Long = runCatching {
    ctx.contentResolver.query(uri, arrayOf(DocumentsContract.Document.COLUMN_LAST_MODIFIED), null, null, null)
        ?.use { c -> if (c.moveToFirst() && !c.isNull(0)) c.getLong(0) else 0L }
}.getOrNull() ?: 0L

/** Reads a picked file's text. */
fun readText(ctx: Context, uri: Uri): String =
    ctx.contentResolver.openInputStream(uri)?.use { it.readBytes().toString(Charsets.UTF_8) }
        ?: error("Could not read the file.")

/** The name the picker showed for a file, for the screen's heading. */
fun displayName(ctx: Context, uri: Uri): String? = runCatching {
    ctx.contentResolver.query(uri, null, null, null, null)?.use { c ->
        if (c.moveToFirst()) {
            val i = c.getColumnIndex(android.provider.OpenableColumns.DISPLAY_NAME)
            if (i >= 0) c.getString(i) else null
        } else null
    }
}.getOrNull() ?: uri.lastPathSegment

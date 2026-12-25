package com.billmongan.galena.companion.channels

import android.content.Context
import android.net.Uri
import android.provider.DocumentsContract

/**
 * A picked file, through the Storage Access Framework. The old file is copied aside before the target is touched and
 * put back if the write fails, so a half-written file is never what the person sees. Nothing here talks to a radio.
 */
class SafTarget(private val ctx: Context, private val uri: Uri) : SaveTarget {

    /** When the picked file last changed, as its provider reports it. Zero when the provider has no such column. */
    override fun lastModified(): Long = lastModified(ctx, uri)

    override fun write(text: String) {
        val bytes = text.toByteArray(Charsets.UTF_8)
        // Read the old bytes first: they are what a failed write puts back.
        val old = runCatching { ctx.contentResolver.openInputStream(uri)?.use { it.readBytes() } }.getOrNull()
        try {
            ctx.contentResolver.openOutputStream(uri, "wt")?.use { out ->
                out.write(bytes)
                out.flush()
            } ?: error("Could not open the file for writing.")
        } catch (e: Exception) {
            if (old != null) {
                runCatching {
                    ctx.contentResolver.openOutputStream(uri, "wt")?.use { out -> out.write(old) }
                }
            }
            throw e
        }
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

package com.billmongan.galena.companion.channels

import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.IOException

/**
 * The file side of the editor: a failed write puts the old bytes back, and a file that cannot be put back says so
 * rather than crashing the app. The MIME type and suggested name decide whether Android appends `.txt` to a JSON
 * file.
 */
class ChannelStoreTest {

    /** A file that can be told to fail its first write, and to fail the put-back after that. */
    private class FakeFile(var bytes: ByteArray?) : ByteFile {
        var writes = 0
        var failOnWrite = false
        var failOnRestore = false

        override fun read(): ByteArray? = bytes

        override fun write(bytes: ByteArray) {
            writes++
            if (writes == 1 && failOnWrite) throw IOException("disk full")
            if (writes > 1 && failOnRestore) throw IOException("cannot put the old bytes back")
            this.bytes = bytes
        }
    }

    @Test
    fun aFailedWritePutsTheOldBytesBack() {
        val file = FakeFile("old text".toByteArray())
        file.failOnWrite = true
        try {
            writeKeepingBackup(file, "new text".toByteArray())
            error("the write should have failed")
        } catch (e: IOException) {
            assertEquals("disk full", e.message)
        }
        assertEquals("old text", String(file.bytes!!))
    }

    @Test
    fun aFailedPutBackSaysTheFileMayBeDamaged() {
        val file = FakeFile("old text".toByteArray())
        file.failOnWrite = true
        file.failOnRestore = true
        val message = try {
            writeKeepingBackup(file, "new text".toByteArray())
            error("the write should have failed")
        } catch (e: IOException) {
            e.message
        }
        assertTrue("wanted a damaged-file warning, got $message", message!!.contains("may be damaged"))
    }

    @Test
    fun aGoodWriteLeavesNoBackupWork() {
        val file = FakeFile("old text".toByteArray())
        writeKeepingBackup(file, "new text".toByteArray())
        assertEquals("new text", String(file.bytes!!))
        assertEquals(1, file.writes)
    }

    @Test
    fun aMissingOldFileStillWrites() {
        val file = FakeFile(null)
        writeKeepingBackup(file, "new text".toByteArray())
        assertEquals("new text", String(file.bytes!!))
    }

    @Test
    fun theMimeTypesMatchTheFormats() {
        assertEquals("application/json", mimeFor(FileFormat.CHANNELS))
        assertEquals("text/csv", mimeFor(FileFormat.CHIRP))
    }

    @Test
    fun theSuggestedNameUsesTheFormatsExtension() {
        assertEquals("channels.json", suggestedName("channels.json", FileFormat.CHANNELS))
        assertEquals("channels.csv", suggestedName("channels.json", FileFormat.CHIRP))
        assertEquals("my file.csv", suggestedName("my file.json", FileFormat.CHIRP))
        assertEquals("channels.json", suggestedName(null, FileFormat.CHANNELS))
        assertEquals("channels.csv", suggestedName(null, FileFormat.CHIRP))
    }
}

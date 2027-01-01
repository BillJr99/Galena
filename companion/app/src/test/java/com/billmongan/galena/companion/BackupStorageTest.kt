package com.billmongan.galena.companion

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.DataOutputStream
import java.io.File
import java.io.FileOutputStream

class Dm32ProtocolTest {
    @Test fun readFrameCarriesAddressAndLengthLittleEndian() {
        assertArrayEquals(
            byteArrayOf(0x52, 0x00, 0x10, 0x00, 0x00, 0x04),
            Dm32Protocol.buildReadFrame(0x1000, 1024),
        )
    }

    @Test fun parseReadResponseReturnsPayloadAndChecksHeader() {
        val frame = byteArrayOf(0x57, 0x00, 0x10, 0x00, 0x04, 0x00) + byteArrayOf(1, 2, 3, 4)
        assertArrayEquals(byteArrayOf(1, 2, 3, 4), Dm32Protocol.parseReadResponse(frame, 0x1000, 4))
        assertThrows(IllegalArgumentException::class.java) {
            Dm32Protocol.parseReadResponse(frame, 0x2000, 4)
        }
        assertThrows(IllegalArgumentException::class.java) {
            Dm32Protocol.parseReadResponse(frame, 0x1000, 8)
        }
    }
}

class BackupStorageTest {
    @get:Rule val tmp = TemporaryFolder()

    private fun base(): ByteArray = ByteArray(BackupController.BACKUP_END) { (it % 253).toByte() }

    /** The channel area with its WXC1 magic, so the viewer recognizes it as channels. */
    private fun channels(): ByteArray = ByteArray(CHANNEL_LEN) { if (it < 4) "WXC1"[it].code.toByte() else ((it - 4) % 251).toByte() }

    @Test fun persistThenLoadRoundTripsWithTheChannelArea() {
        val dir = tmp.newFolder()
        val record = persistBackup(dir, base(), channels())
        assertEquals(2, record.version)
        val saved = loadBackup(dir)!!
        assertArrayEquals(base(), saved.bytes)
        assertArrayEquals(channels(), saved.channels)
        assertEquals(record, saved.record)
        // and the viewer sees both parts
        assertTrue(BackupImage.parse(saved.bytes, saved.channels).hasChannels)
    }

    @Test fun persistThenLoadRoundTripsWithTheStreetMapArea() {
        val dir = tmp.newFolder()
        val map = ByteArray(MAP_LEN) { (it % 249).toByte() }
        val record = persistBackup(dir, base(), channels(), map = map)
        assertEquals(2, record.version)
        val saved = loadBackup(dir)!!
        assertArrayEquals(map, saved.map)
        assertArrayEquals(base(), saved.bytes)
        assertEquals(record, saved.record)
    }

    @Test fun aBundleWithoutAMapStillOpensWithNoMap() {
        val dir = tmp.newFolder()
        persistBackup(dir, base(), channels())
        val saved = loadBackup(dir)!!
        assertNull(saved.map)
        assertTrue("the payload is unchanged", saved.payload.size == base().size + CHANNEL_LEN)
    }

    @Test fun aWrongMapLengthIsRefused() {
        val e = assertThrows(IllegalArgumentException::class.java) {
            persistBackup(tmp.newFolder(), base(), channels(), map = ByteArray(4))
        }
        assertEquals("Incomplete street-map area", e.message)
    }

    @Test fun damagedDataRefusesToLoad() {
        val dir = tmp.newFolder()
        val b = base()
        persistBackup(dir, b, channels())
        val bundle = File(dir, BACKUP_FILE_NAME)
        val raw = bundle.readBytes()
        raw[raw.size - 1] = (raw[raw.size - 1].toInt() xor 0xFF).toByte()
        bundle.writeBytes(raw)
        assertThrows(IllegalStateException::class.java) { loadBackup(dir) }
    }

    /** A version 1 file (the old whole-record layout) still opens, with no channel area. */
    @Test fun anOlderBundleStillOpens() {
        val dir = tmp.newFolder()
        val bytes = base()
        val record = BackupRecord(sha256Hex(bytes), bytes.size.toLong(), System.currentTimeMillis())
        FileOutputStream(File(dir, BACKUP_FILE_NAME)).use { f ->
            val out = DataOutputStream(f)
            out.writeUTF(record.toSidecar())
            out.write(bytes)
        }
        val saved = loadBackup(dir)!!
        assertArrayEquals(bytes, saved.bytes)
        assertNull(saved.channels)
        assertFalse(BackupImage.parse(saved.bytes, saved.channels).hasChannels)
    }

    @Test fun missingBundleLoadsNull() {
        assertNull(loadBackup(tmp.newFolder()))
    }

    @Test fun sidecarRejectsMalformedRecords() {
        assertNull(parseSidecar("sha256=xyz\nsizeBytes=1\nsavedAtMs=2\n"))
        assertNull(parseSidecar("sha256=0000000000000000000000000000000000000000000000000000000000000000\nsizeBytes=1\n"))
        assertNull(parseSidecar("sha256=0000000000000000000000000000000000000000000000000000000000000000\nsizeBytes=0\nsavedAtMs=2\n"))
        assertNull(parseSidecar("sha256=0000000000000000000000000000000000000000000000000000000000000000\nsizeBytes=1\nsavedAtMs=2\nversion=1\n"))
    }

    @Test fun storageCheckRefusesUnknownAndSmall() {
        assertTrue(storageCheck(null, defaultSpaceBudget()) is StorageCheck.Refused)
        assertTrue(storageCheck(-1, defaultSpaceBudget()) is StorageCheck.Refused)
        val small = storageCheck(1L, defaultSpaceBudget())
        assertTrue(small is StorageCheck.Refused)
        val budget = defaultSpaceBudget()
        val ready = storageCheck(budget.totalBytes(), budget)
        assertTrue(ready is StorageCheck.Ready)
    }

    /** A part length that runs past the file, negative or huge, must be refused before allocating. */
    @Test fun aPartLengthPastTheFileIsRefused() {
        val bytes = base()
        val record = BackupRecord(sha256Hex(bytes), bytes.size.toLong(), System.currentTimeMillis(), version = 2)
        for (len in listOf(-1, Int.MAX_VALUE)) {
            val out = java.io.ByteArrayOutputStream()
            java.io.DataOutputStream(out).use { d ->
                d.writeUTF(record.toSidecar())
                d.writeInt(1) // one part
                d.writeInt(0) // the base address
                d.writeInt(len) // the lie
                d.writeUTF(sha256Hex(ByteArray(0)))
            }
            assertNull(parseBundle(out.toByteArray()))
        }
    }

    @Test fun aWrongChannelLengthIsRefused() {
        assertThrows(IllegalArgumentException::class.java) {
            persistBackup(tmp.newFolder(), base(), ByteArray(4))
        }
    }

    // ---- states the first 72 tests did not reach ----

    /** Builds a version-2 bundle with [parts] as (address, data) pairs. */
    private fun bundleV2(record: BackupRecord, vararg parts: Pair<Int, ByteArray>): ByteArray {
        val out = java.io.ByteArrayOutputStream()
        java.io.DataOutputStream(out).use { d ->
            d.writeUTF(record.toSidecar())
            d.writeInt(parts.size)
            for ((addr, data) in parts) {
                d.writeInt(addr)
                d.writeInt(data.size)
                d.writeUTF(sha256Hex(data))
                d.write(data)
            }
        }
        return out.toByteArray()
    }

    @Test fun aShortRadioBackupIsRefused() {
        val e = assertThrows(IllegalArgumentException::class.java) {
            persistBackup(tmp.newFolder(), ByteArray(4), channels())
        }
        assertEquals("Incomplete radio backup", e.message)
    }

    /** A write stopped halfway must leave no temp file and no half-written bundle behind. */
    @Test fun aFailPointAfterTheRecordDeletesTheTempAndThrows() {
        val dir = tmp.newFolder()
        val e = assertThrows(IllegalStateException::class.java) {
            persistBackup(dir, base(), channels(), PersistFailPoint.AFTER_RECORD_TEMP)
        }
        assertEquals("Could not save backup", e.message)
        assertFalse(File(dir, "$BACKUP_FILE_NAME.tmp").exists())
        assertFalse(File(dir, BACKUP_FILE_NAME).exists())
    }

    @Test fun aFailPointAfterTheDataDeletesTheTempAndThrows() {
        val dir = tmp.newFolder()
        val e = assertThrows(IllegalStateException::class.java) {
            persistBackup(dir, base(), channels(), PersistFailPoint.AFTER_DATA_TEMP)
        }
        assertEquals("Could not save backup", e.message)
        assertFalse(File(dir, "$BACKUP_FILE_NAME.tmp").exists())
        assertFalse(File(dir, BACKUP_FILE_NAME).exists())
    }

    /** A rename that cannot land (the target name is taken by a directory) must not leave the temp. */
    @Test fun aRenameThatFailsDeletesTheTempAndThrows() {
        val dir = tmp.newFolder()
        assertTrue(File(dir, BACKUP_FILE_NAME).mkdirs())
        val e = assertThrows(IllegalStateException::class.java) { persistBackup(dir, base(), channels()) }
        assertEquals("Could not save backup", e.message)
        assertFalse(File(dir, "$BACKUP_FILE_NAME.tmp").exists())
    }

    @Test fun storageCheckRefusesAnInvalidBudget() {
        val zeroBackup = storageCheck(1L, SpaceBudget(0, PACKAGE_SLACK_BYTES))
        assertTrue(zeroBackup is StorageCheck.Refused)
        assertEquals("Backup budget is invalid.", (zeroBackup as StorageCheck.Refused).reason)
        assertTrue(storageCheck(1L, SpaceBudget(1, 0)) is StorageCheck.Refused)
        assertTrue(storageCheck(1L, SpaceBudget(-5, PACKAGE_SLACK_BYTES)) is StorageCheck.Refused)
    }

    /** Full memory: a budget whose total wraps must refuse rather than wrap. */
    @Test fun storageCheckRefusesABudgetThatOverflows() {
        val refused = storageCheck(Long.MAX_VALUE, SpaceBudget(Long.MAX_VALUE, Long.MAX_VALUE))
        assertTrue(refused is StorageCheck.Refused)
        assertEquals(
            "Backup budget overflows: refusing rather than wrapping.",
            (refused as StorageCheck.Refused).reason,
        )
    }

    @Test fun writeDurableWritesTheBytesItIsGiven() {
        val f = File(tmp.newFolder(), "durable.bin")
        val bytes = ByteArray(1000) { (it % 7).toByte() }
        writeDurable(f, bytes)
        assertArrayEquals(bytes, f.readBytes())
    }

    @Test fun sidecarRejectsTheRemainingMalformedRecords() {
        val sha = "0".repeat(64)
        assertNull(parseSidecar("sha=$sha\nsizeBytes=1\nsavedAtMs=2\n"))
        assertNull(parseSidecar("sha256=$sha\nsizeBytes=x\nsavedAtMs=2\n"))
        assertNull(parseSidecar("sha256=$sha\nsizeBytes=1\nsavedAtMs=x\n"))
        assertNull(parseSidecar("sha256=${"0".repeat(63)}\nsizeBytes=1\nsavedAtMs=2\n"))
        assertNull(parseSidecar("sha256=${"0".repeat(63)}A\nsizeBytes=1\nsavedAtMs=2\n"))
        assertNull(parseSidecar("sha256=$sha\nsizeBytes=1\nsavedAtMs=0\n"))
        assertNull(parseSidecar("sha256=$sha\nsizeBytes=1\nsavedAtMs=2\nversion=x\n"))
        assertNull(parseSidecar("sha256=$sha\nsizeBytes=1\nsavedAtMs=2\nver=2\n"))
    }

    @Test fun aPartCountOutsideOneToFourIsRefused() {
        for (parts in listOf(0, 5)) {
            val out = java.io.ByteArrayOutputStream()
            java.io.DataOutputStream(out).use { d ->
                d.writeUTF(BackupRecord("0".repeat(64), 1L, 2L, version = 2).toSidecar())
                d.writeInt(parts)
            }
            assertNull(parseBundle(out.toByteArray()))
        }
    }

    @Test fun aBundleWithOnlyAnUnknownPartIsIncomplete() {
        val data = ByteArray(16)
        val record = BackupRecord(sha256Hex(data), data.size.toLong(), 2L, version = 2)
        assertNull(parseBundle(bundleV2(record, 12345 to data)))
    }

    @Test fun aBundleWithoutTheBasePartIsIncomplete() {
        val ch = ByteArray(8)
        val record = BackupRecord(sha256Hex(ch), ch.size.toLong(), 2L, version = 2)
        assertNull(parseBundle(bundleV2(record, CHANNEL_BASE to ch)))
    }

    @Test fun trailingBytesAfterThePartsAreRefused() {
        val data = ByteArray(16)
        val record = BackupRecord(sha256Hex(data), data.size.toLong(), 2L, version = 2)
        assertNull(parseBundle(bundleV2(record, 0 to data) + byteArrayOf(0)))
    }

    @Test fun aSizeThatDoesNotMatchThePartsIsRefused() {
        val data = ByteArray(16)
        val record = BackupRecord(sha256Hex(data), 99L, 2L, version = 2)
        assertNull(parseBundle(bundleV2(record, 0 to data)))
    }

    @Test fun aShaThatDoesNotMatchThePartsIsRefused() {
        val data = ByteArray(16)
        val record = BackupRecord("0".repeat(64), data.size.toLong(), 2L, version = 2)
        assertNull(parseBundle(bundleV2(record, 0 to data)))
    }

    @Test fun aVersionOneBundleOfAnotherSizeIsRefused() {
        val bytes = base()
        val record = BackupRecord(sha256Hex(bytes), bytes.size.toLong() - 1, System.currentTimeMillis())
        val out = java.io.ByteArrayOutputStream()
        java.io.DataOutputStream(out).use { d ->
            d.writeUTF(record.toSidecar())
            d.write(bytes)
        }
        assertNull(parseBundle(out.toByteArray()))
    }

    @Test fun aVersionOneBundleWithTrailingBytesOrAWrongShaIsRefused() {
        val bytes = base()
        val good = BackupRecord(sha256Hex(bytes), bytes.size.toLong(), System.currentTimeMillis())
        val trailing = java.io.ByteArrayOutputStream()
        java.io.DataOutputStream(trailing).use { d ->
            d.writeUTF(good.toSidecar())
            d.write(bytes)
            d.write(0)
        }
        assertNull(parseBundle(trailing.toByteArray()))

        val badSha = BackupRecord("0".repeat(64), bytes.size.toLong(), System.currentTimeMillis())
        val wrong = java.io.ByteArrayOutputStream()
        java.io.DataOutputStream(wrong).use { d ->
            d.writeUTF(badSha.toSidecar())
            d.write(bytes)
        }
        assertNull(parseBundle(wrong.toByteArray()))
    }

    private fun assertFalse(value: Boolean) = assertTrue(!value)
}

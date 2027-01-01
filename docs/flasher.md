# Galena Flasher (Android)

> [!CAUTION]
> UNTESTED: Galena has never been tested on a real radio. Do not use it on a real radio. If you do, it is at your own risk: there is no warranty, and the author accepts no liability for damage, injury, license violations or legal trouble. Transmit only with a license for the band.

Galena Flasher is a minimal Android app under `flasher/` for flashing verified Galena firmware images to the Baofeng DM-32 and backing up or restoring the radio's flash memory over USB serial (`115200 8N1`).

## Status

The app connects to a USB serial adapter at 115200 8N1 (`UsbSerialPort`) and configures the common chip families: CDC-ACM, Qinheng CH340/CH341, Silicon Labs CP210x, FTDI FT232/FT2232/FT4232/FT230X, and Prolific PL2303 (HX and HXN). Unlisted chips fall back to CDC-ACM. It backs up the radio flash to app storage, verifies a chosen firmware image against an expected SHA-256, and flashes only after a backup exists and the image verified (`FlasherController`, `FlashWorkflowState`). Restore writes the saved backup's codeplug pages back. It never writes page 0, the calibration page at `0xA7000` or any page whose last byte is the calibration ID (2), and it stops before writing anything if the backup's calibration differs from the connected radio's. After a backup or restore the radio is in programming mode: power it on holding PTT and SK1 (update mode) and use the update-mode reconnect button before flashing. The SHA-256 you enter covers the whole firmware file as downloaded, header included. JVM unit tests with fake radios cover the protocol, session, USB and controller logic. The app has not been tried on a real radio yet.

## Scope

The app handles only firmware flashing and radio flash backup/restore using the DM-32 serial protocols documented in `tools/flasher-template.html` and `tools/dm32-backup.html`:

- **Mandatory backup before flashing.** The state machine (`FlashWorkflowState`, driven by the UI) keeps flashing disabled until a verified flash backup has been saved from the radio.
- **Image verification.** `FirmwareImage.verifyBaofengImage` checks the `BFUV32-V2` header, `END` trailer, payload size limit (`0xF4000`), and SHA-256 digest of the complete Baofeng `.bin` file (including the 256-byte header, matching `sha256sum` on the release file rather than the stripped-payload hash in `tools/flasher-template.html`) before allowing a flash.
- **Calibration protection.** `Dm32Protocol.buildRestorePageFrame` refuses to overwrite page 0 (`< 0x1000`) or the factory calibration page at `0xA7000` by default. `Dm32Session.restore` also compares the connected radio's calibration page at `0xA7000` against the backup before writing, stops on mismatch, and skips any page whose ID byte at `page+0xFFF` is `2`.
- **Update mode before flashing.** After a programming-mode backup or restore, power the radio off, hold PTT + SK1 while turning it on to enter update mode, and tap Connect again before tapping Flash. The controller refuses to send the loader hello on a port that just finished programming mode.
- **No RF or TX settings.** The flasher does not edit channels, power limits, or RF configuration.

## Cable recovery

Keep a copy of the stock firmware for your radio and hardware revision. The Android backup contains radio data. It cannot reinstall firmware. If the application stops booting, the factory loader has its own entry point. With the USB cable connected, hold PTT and SK1 while powering on. Use the matching stock installer and firmware. Once the radio boots, restore its own data. Do not use a different radio’s backup.

Before backup, the app checks free space in private storage for the radio data, a working copy and a package allowance. It writes the data, size, timestamp and SHA-256 digest to one temporary file, syncs it, reads it back and checks it before replacing `dm32-backup.v1`. An interrupted write leaves the previous file available. Keep the app installed to retain its private files.

Restore checks that file again and uses the verified bytes. A backup is only restored to the radio it came from: `Dm32Session.restore` compares the connected radio's factory calibration page with the backup's and refuses on a mismatch. If no new file exists, the app can still read a full-length legacy `dm32-backup.bin`. Legacy files have no recorded digest. A damaged new file blocks restore. Confirm the radio before each restore. The existing calibration and page protections still apply.

In Step 4, run the local diagnostics. Use the simulated free byte field to check low storage. Mark P01 through P05 by hand. Use a spare radio for interruption and stock recovery. Share the report explicitly. Unrun checks stay unrun.

## The browser installer's backup check

`tools/dm32-backup.html` writes a small manifest (`.sha256`) beside each backup: the file name, its size, its SHA-256
and the date. `tools/flasher-template.html` picks that pair before installing and checks the backup's size and digest
against it (`shared/backup/manifest.mjs`). A pair that does not match stops the install. With no manifest at all the
page warns plainly under the buttons and asks one separate question before the install runs; it never blocks it.
The manifest rules, both pages' wiring and the installer gate run as Node tests in CI.

See [Capsule+ Flasher and Galena](capsule-plus-flasher.md) for W5ADH’s DM-32UV browser flasher, its source credits and a comparison of backup recovery checks.

## Side load a voice codec

The app can also load a voice codec module into the radio's codec slot, without the PTT + SK1 update
mode. Pick a codec module file, read the slot and back it up (96 KB, held by the app), then write the
module. The write goes only to the slot (`0x030E8000` .. `0x03100000`) through the chip's boot ROM,
and reads it back and compares. Remove restores the saved slot. Use this to side load a legally
obtained or licensed codec. The module format is [docs/CODEC-MODULE.md](CODEC-MODULE.md); the same
checks the firmware runs at start-up are in `CodecModule.kt`.

## Building and testing

Run unit tests and build the debug APK inside a JDK 17 container:

```sh
bash tools/galena/flasher-build.sh test debug
```

## Signing

Release builds read `galena-flasher.jks` and `signing.properties` from `GALENA_KEYSTORE_DIR` (or `keystore/` at the repository root). Both files are gitignored and never committed. When no key is present, Gradle prints a warning and produces an unsigned release APK. A release workflow that refuses to publish without signing secrets is the release lane's job and is not part of this change.

## Importing a stock codeplug (host side)

`cps/stock_import.c` reads a stock DM-32UV codeplug file (the 659456-byte `.data` image the stock CPS saves) into channel names, receive and transmit frequencies, digital or analog, color code, time slot, and zones, for the codeplug editor and other host tools. It refuses a file of the wrong size, one that is not for a DM-32UV, or one with more than 4000 channels, 250 zones or 64 zone members, and never reads outside the file. Tones, contacts, scan lists and receive groups are not imported yet. The record layout comes from the WaffleCPS definition for this radio (GPL-3.0, compuvin); see `THIRD-PARTY-LICENSES.md`. The code is not linked into the firmware, and `tests/cps_import_test.c` builds its own synthetic image.


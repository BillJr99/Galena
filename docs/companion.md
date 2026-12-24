# Galena Companion (Android)

> [!CAUTION]
> UNTESTED: Galena has never been tested on a real radio. Do not use it on a real radio. If you do, it is at your own risk: there is no warranty, and the author accepts no liability for damage, injury, license violations or legal trouble. Transmit only with a license for the band.

Galena Companion is a minimal Android app under `companion/` for backing up a Baofeng DM-32's flash memory over USB serial (`115200 8N1`). It is the read-only counterpart to the Galena Flasher: it can read the radio, and it cannot write to it.

## Status

Slice 1 connects to a USB serial adapter at 115200 8N1, puts the radio into programming mode, reads the first `0x140000` bytes of flash in `1024`-byte blocks and saves them to the app's private storage. The USB open path (`AndroidUsb`, `UsbSerialPort`, `SerialDrivers`, `PortConnector`) and the backup bundle format (`BackupStorage`) are the flasher app's code, reused under the `com.billmongan.galena.companion` package. The protocol object holds only the flash read frame and its response; there is no loader, page-write or restore frame here.

Slice 2 closes the review gaps and adds a read-only viewer:

- A lost flash read says **Cable unplugged** and closes the port, so a half-read state cannot be reused. No partial file is kept: the bundle is written only after a whole read.
- A refused USB permission and a busy device are different messages.
- `PSEARCH` must answer all eight bytes before the session continues.
- **Open backup file** picks any saved backup and shows the channels, zones and DMR contacts it holds. Only the two areas this repository documents are parsed: the Galena channel area at `0xF80000` (`src/chans.h`, `tools/chirp/galena_dm32.py`) and the DMR ID database at `0x800000` (`src/iddb.c`). A file without those areas says **unknown**, never a guessed offset. Nothing is sent to the radio.
- **Share backup** offers the opened file through the Android share sheet, after a line saying that it holds your radio ID and contacts. The screen has Connect and Back up buttons and shows the saved record's SHA-256, size and timestamp. JVM unit tests with a scripted fake radio cover the read protocol, the session and the bundle round trip, including damaged and wrong-size files and refused storage checks. The app has not been tried on a real radio yet.

## Scope

The companion deliberately has no write path:

- **Read only.** `Dm32Session` defines `enterProgram()` and `backup(end, readSize)` and nothing else. `Dm32Protocol` defines only the `52 a0 a1 a2 l0 l1` flash read command and its `57 ...` response. No loader header, data packet or restore page frame exists in this app, so no flash or restore path can be built on it.
- **Backup only.** It reads `0x140000` bytes and writes `dm32-backup.v1` in the app's private directory, using the flasher's durable write and sidecar record. The flasher remains the only app that flashes or restores.
- **No signing material.** The companion carries no keystore. Release builds are unsigned; a release lane that signs and publishes the APK adds its own key.
- **No RF or TX settings.** The companion does not edit channels, power limits or RF configuration.

## Building and testing

Run unit tests and build the debug APK inside a JDK 17 container:

```sh
bash tools/galena/companion-build.sh test debug
```

`tools/ci/galena-ci.yml` sets up JDK 17 and runs `tools/ci/gate.sh`, whose `quick` and `full` modes include the companion job after the Python unit tests.

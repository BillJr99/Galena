# Galena Companion (Android)

> [!CAUTION]
> UNTESTED: Galena has never been tested on a real radio. Do not use it on a real radio. If you do, it is at your own risk: there is no warranty, and the author accepts no liability for damage, injury, license violations or legal trouble. Transmit only with a license for the band.

Galena Companion is a minimal Android app under `companion/` for backing up a Baofeng DM-32's flash memory over USB serial (`115200 8N1`). It is the read-only counterpart to the Galena Flasher: it can read the radio, and it cannot write to it.

## Status

Slice 1 connects to a USB serial adapter at 115200 8N1, puts the radio into programming mode, reads the first `0x140000` bytes of flash in `1024`-byte blocks and saves them to the app's private storage. The USB open path (`AndroidUsb`, `UsbSerialPort`, `SerialDrivers`, `PortConnector`) and the backup bundle format (`BackupStorage`) are the flasher app's code, reused under the `com.billmongan.galena.companion` package. The protocol object holds only the flash read frame and its response; there is no loader, page-write or restore frame here.

The screen has Connect and Back up buttons and shows the saved record's SHA-256, size and timestamp. Slice 2 also reads the Galena channel area after the first `0x140000` bytes and saves both parts as one versioned bundle; an older single-part bundle still opens.

- A lost flash read says **Cable unplugged** and closes the port, so a half-read state cannot be reused. No partial file is kept: the bundle is written only after a whole read.
- A refused USB permission and a busy device are different messages.
- `PSEARCH` must answer all eight bytes, and the seven model bytes must read `DP570UV`, before the session continues.
- **Open backup file** picks a saved backup: this app's bundle, or the web page's raw `0x140000` and `0x1000000` files. **Open last backup** opens the one this app saved, straight from its private storage.
- A backup shows only what it holds. This app's bundle carries the first `0x140000` bytes, the Galena
  channel area at `0xF80000` and, from this slice, the whole street-map area at `0x748000` (mark sector
  included), so it lists channels and zones (`src/chans.h`) and says whether a street-map area is in
  it. An older bundle without the map part still opens and reads as having none, never as an empty map.
  A web page quick
  backup stops at `0x140000`: it has no channel area and says so. A whole-chip web backup reaches the
  channel area, and still does not carry the DMR ID database at `0x800000`; the contacts line says the
  IDs are not in the file.
- **Share backup** offers the opened file through the Android share sheet (this app's own file through a `FileProvider`, limited to that one file), after one line about what it holds: your radio ID and channels for this app's own file, which may hold your radio ID, channels and contacts for a picked one. A picked file is size-checked before it is read, and a provider that does not know the length is capped at the largest backup instead of refused.
- The whole screen is one scrolling list, so on a small phone every control stays reachable. The screen has Connect and Back up buttons and shows the saved record's SHA-256, size and timestamp. JVM unit tests with a scripted fake radio cover the read protocol, the session and the bundle round trip, including damaged and wrong-size files, part lengths that run past the file and refused storage checks. The app has not been tried on a real radio yet.

Slice 3a adds a codeplug editor that works on files only. **Open channel file** picks the shared channel file (`shared/channels/FORMAT.md`) or a CHIRP CSV through the Storage Access Framework, checks it against the DM-32 limits, and lists its channels. A channel can be edited, added (with an ask first) or removed, and the list stays usable with thousands of channels. Opening a file never changes it; a file that cannot be read leaves the previous one on the screen. A save refuses a file with problems or one that changed after it was opened, and **Save** writes back to the file that was opened while **Save as** picks a new place with the extension the format uses. The old bytes are put back if a write fails, so a half-written file is never what the person sees, and a failure that cannot be undone says the file may be damaged instead of crashing. An edit is applied all at once or not at all. A channel whose transmit is outside the radio's bands is shown with a notice and the file is left alone. Saving a CHIRP file says first what CHIRP cannot hold. The editor survives a rotation, and leaving with unsaved edits asks first. The channel rules are the web page's own: the Kotlin port is checked against frozen vectors generated from `shared/channels/channels.mjs`, and CI regenerates them and fails on a difference. The editor never opens a serial port and never writes to a radio.

Slice 3b adds the read-only readouts over the cable. **Read-only readouts** lists one button per PC-link command the firmware already answers:

| Screen | Command | Shows |
|---|---|---|
| Identity | `I` | the label the radio gives itself, its version, `sizeof(saved_t)`, the layout, the flash id and the port mode |
| Status | `S` | frequency, transmit frequency, mode, the rx/tx/scan/am/monitoring flags, level, dBm, source ID, talk group, name, call, battery, GPS fix and position, squelch, wide and the new-text count |
| Settings block | `R` | the `saved_t` bytes at an offset, with the sensitive ranges masked |
| What the radio holds | `N` | ID records, repeaters, satellites, the boot picture flag, channel zones, and which of `r`/`k`/`c`/`h` the radio knows |
| Zones | `k` | each zone's number, kind, shown and ticked flags, channel count and name |
| A zone's channels | `c` | each channel's name, receive and transmit frequency, mode, tones, color code, timeslot, talk group, power and skip flag |
| Channels back | `L` | a 1 KB part of the channel area, as a hex preview |
| Area readback | `r` | a 1 KB part of the start-up picture, DMR IDs, repeaters or satellites, as a hex preview |
| Channel sector CRCs | `h` | one CRC-32 per 4 KB sector of the channel area |

Every group carries the UNTESTED banner. Nothing here writes: the session sends only those nine commands, and a failed read says which screen asked and whether the answer was short, stalled or refused. The settings block masks the ranges that hold the callsign, the APRS SSID, the DMR ID, the NXDN ID and talk group, the DMR key bytes and the power-on PIN, names the offsets it withheld and never shows or logs the raw bytes.

The log is a contact log entered by hand. **Add contact** takes a UTC time, call sign, band, mode, sent and
received report, name, note and an optional frequency in MHz; the list shows them newest as they were entered. A
contact can be edited, deleted, and the delete undone with **Undo delete**. The log lives in the app's own file
(`galena-contacts.json`); it is written through the same write-keeping-backup path as the channel editor, so a
failed save puts the old text back. A saved log that cannot be read is kept exactly as it is, copied aside and
reported on the screen rather than overwritten.

**Import ADIF** and **Export ADIF** work through the system file picker, the way the channel CSV does. ADIF field
lengths are bytes, so a non-ASCII name counts its UTF-8 bytes. A band is written as ADIF spells it (`2 m` goes out
as `2m`) and a digital voice mode as `MODE:DIGITALVOICE` with its `SUBMODE`; a `TIME_ON` of four or six digits is
read, keeping the seconds for export. Every tag this app does not know is carried through, so an import followed
by an export loses nothing. A damaged record is reported by its number and dropped whole, and a record with the
same call, band, mode and minute as one already held is counted as a duplicate and skipped. An import counts what
was already in the log, names the first five refused records, and writes the whole file once, off the main thread;
an Add made while an import runs is not lost, because every change to the list shares one lock.

Slice 3c adds an update check that the person starts and never runs in the background. **Check for update** reads `https://api.github.com/repos/BillJr99/Galena/releases/latest`, and nothing else about the phone is sent. The check fails closed, in this order:

1. A debug build refuses at once: it is signed with Android's debug key, so no release could update it in place, and no request is made.
2. The release must carry exactly one `GalenaCompanion-<version>.apk`, plus the `SHA256SUMS` file every Galena release carries. No APK, several APKs, or a missing sums file is a refusal that names the reason.
3. Every address must be `https` on `api.github.com`, `github.com`, `objects.githubusercontent.com` or `release-assets.githubusercontent.com`, with no other port and no user info. Anything else is refused before a socket is opened, and a redirect is followed only to another such host.
4. The APK is hashed, and a file whose SHA-256 is not the one `SHA256SUMS` lists is deleted rather than kept.
5. The APK's versionCode and its one signing certificate are read with `PackageManager.getPackageArchiveInfo`, the same reader the installer uses, behind a small interface so the tests fake it. A version that is not newer than the installed one, a certificate that differs from the installed app's, or a file that is not a readable APK is a refusal, and the file is deleted.

A release that passes shows its version, versionCode, SHA-256 and signer, and one button opens Android's own installer. The app never installs a file itself, and Android asks its own confirmation. The checked file waits in the app cache, which is the only path the `FileProvider` hands out, so it does not pile up.

Because the companion is not signed or released yet, this lane ships the reader and its checks, not a release. The release contract it expects is:

- the release asset is named `GalenaCompanion-<versionName>.apk`;
- the same release carries `SHA256SUMS`, with one `<sha256>  <name>` line per asset;
- the APK's versionCode is greater than the versionCode already installed;
- the APK is signed with the one key `tools/galena/signing-setup.sh` holds, whose certificate SHA-256 is in `cert-sha256.txt`.

Until a signed release exists, the check says so and installs nothing.

Net control runs a net on the phone. **Start a net** takes a name, the frequency as text and the start time in UTC,
and **Check in** adds each station as it arrives with a number, call (upper case), name, location, whether it has
traffic and a note for that, and its time in UTC; a call already checked in is refused and said, unless the person
says to check it in again. A check-in can be edited or deleted, with an undo; the numbers never change after a
delete. **Rename net** keeps current check-ins. **Close net** sets the end time. **Open again** restores that sheet. Starting a new net after closing clears the sheet and its undo history, so export it first. **Export** writes the sheet through the system
file picker as text or as CSV (commas, quotes and line breaks quoted, and a cell starting with `=`, `+`, `-` or `@`
given a leading apostrophe), or adds the chosen check-ins to the contact log through its importer. The sheet lives in the
app's own file (`galena-net.json`) under the same saved-file rules as the contact log: an unreadable file is copied
aside and saving refuses until that copy exists, one lock guards every change, and each write goes to a temp file and
is renamed over. Nothing here reads from or writes to a radio, and no network is used.

**ICS-213 messages** follows the [FEMA General Message form](https://training.fema.gov/emiweb/is/icsresource/assets/ics%20forms/ics%20form%20213%2C%20general%20message%20%28v3%29.pdf). Choose **New message** to enter the incident, sender, recipient, subject and message. The date and time start in UTC. Record the approver and position, then save. Use **Edit** to add the reply, respondent, position and reply time. The app stores the messages on the phone in `galena-messages.json`. **Export all** writes every saved message and reply to a plain text file you choose. The app never transmits the form over the radio.

Slice 3d adds a repeater list. **Import repeater CSV** picks a CHIRP or RepeaterBook CSV through the system file picker. A CHIRP file is read with the same reader as the channel editor; a RepeaterBook file's columns are read with the same names and aliases as `tools/repeaters.html`, in any letter case, so the page's own export and a lower-case header both import. The list is kept in the app's own file (`galena-repeaters.json`) under the same saved-file rules as the contact log and the net sheet. **Import** replaces the whole list, so importing the same file again never duplicates a row. A row whose receive or transmit is outside US 2 m (144-148 MHz) or 70 cm (420-450 MHz) is skipped and counted, and the status line names the first skipped row. A file that cannot be read, or that keeps no usable row, leaves the saved list unchanged and says why. A row's latitude and longitude must be finite and within -90 to 90 and -180 to 180; a row with a bad position is kept but follows the positioned ones, and a typed position outside those ranges is refused with a reason. A position typed as latitude and longitude, or read once from the radio's own status answer, sorts the list nearest first; a row with no position follows the positioned ones. Nothing here uses the network or the phone's location permission, and nothing is written to the radio.

**Bench tests** lists every section of `docs/BENCH-TESTS.md` as a card with its steps, what counts as a pass, a mark (Unrun, Pass, Fail, Skip), a note and, for a check that keys the transmitter, a TX mark. The three backup checks come first: a full backup from this radio, the backup verified, and the restore steps read. Every other card stays disabled with a note until those three are Pass, because a bench session on a radio with no verified backup is not worth running. Nothing here keys the radio and nothing is sent: the marks, notes and telemetry are kept in the app's own saved file (`galena-bench.json`) under the same saved-file rules as the contact log, so they survive a restart, and a TX check is done by hand into a dummy load on an amateur band. The list is checked against the file by `BenchChecksTest`, so a new `##` section in `docs/BENCH-TESTS.md` fails the build until it has a card. Each card also reads the bench telemetry record over the read-only `v` command (docs/BENCH-TELEMETRY.md): **Read before** and **Read after** store the 16-byte record, and the difference is shown in plain words (uptime, stack low water, power-ons, crashes, bad-CRC frames, battery, start cause, crash vector and the GPS fix byte). The record is read from the radio; nothing is written back. **Save results** and **Share** sit on the bench screen itself, so the report need not be opened first: **Save results** writes `galena-bench-YYYYMMDD-HHMM.json` through the system file picker and **Share** sends that same file through the Android share sheet. **Report** reads the radio's own version and shows the whole report (firmware, the counts, and every check's mark, note and telemetry diff), with **Save text** and **Save JSON** for the same file through the picker. The JSON names `format` `galena-bench`, `version` 1, the app version and the time, writes `unknown` for a value it does not have, and holds no radio serial, contacts or channel names; nothing is sent by itself. The bench screen is pictured in light and dark at [bench-light.png](screenshots/companion/bench-light.png) and [bench-dark.png](screenshots/companion/bench-dark.png); `tools/galena/companion-shots.sh` draws them from `BenchScreenshotTest`, with the three backup checks saved as Pass so the whole list is enabled.

The street map (N6) is the one thing this app writes. **Street map (APRS)** reads
`0x748000..0x7F7FFF` once over the cable through the `r` command, counting bytes on the screen and
stopping when **Cancel** is pressed. It names what the area holds: empty means every byte is
`0xFF`; valid means a clean N2MP image, with its name, size and CRC; damaged means bytes that are not a
clean N2MP image. **Load a street-map file** checks the picked `.n2map` (magic, version, header length,
level table, size and CRC) after the screen confirms that it replaces the map now in the radio, reads
the current area, keeps those old bytes in `galena-street-area.bin` (a dated copy first, so an earlier
good copy is never lost even if the load dies), then writes only the map area, header sector last.
A new area replaces the saved copy only when it reads as a clean N2MP image with its OK mark; an empty,
damaged or unmarked area (a load cut after the mark was blanked) leaves the saved copy alone. If
renaming the old copy fails, nothing is written to the radio at all. The oldest dated copy and the
newest four are kept. It reads the area back and compares; a cancelled or cut load leaves no half map
marked good. **Put the saved area back** writes those exact bytes, mark sector included, and reads them
back too. Only this area is ever written; nothing here keys a transmitter.
[map-phone-light.png](screenshots/companion/map-phone-light.png),
[map-phone-dark.png](screenshots/companion/map-phone-dark.png),
[map-laptop-light.png](screenshots/companion/map-laptop-light.png) and
[map-laptop-dark.png](screenshots/companion/map-laptop-dark.png);
`tools/galena/companion-shots.sh` draws them from `MapScreenshotTest`.

## Scope

The companion writes exactly one thing: the N6 street-map area, and only through a confirmed load.

- **One write: the street map.** `Dm32Session` defines `enterProgram()`, `backup(end, readSize)`,
  `mapArea()`, the nine read commands (`I`, `S`, `R`, `N`, `k`, `c`, `L`, `r`, `h`) and the map load
  frames (`n`, `m`, `p`). A runtime allowlist admits `n`/`m`/`p` only while [mapConfirmed] is running;
  a test fails if any other PC-link command leaves the app, and each of `n`, `m` and `p` is refused
  unarmed. `Dm32Protocol` still has no loader, page-write or restore frame; the firmware and transmit
  commands (`W`, `C`, `B`, `D`, `K`, `Q`, `H`, `E`, `Y`, `J`, `U`, `V`, `O`, `A`, `X`, `T`, `P`, `F`,
  `M`) are never sent.
- **Backup only.** It reads `0x140000` bytes, the Galena channel area and (where the firmware answers)
  the street-map area, and writes `dm32-backup.v1` in the app's private directory as named parts, using
  the flasher's durable write and sidecar record. An older one- or two-part bundle still opens. The
  flasher remains the only app that flashes firmware or restores pages.
- **No signing material.** The companion carries no keystore. Release builds are unsigned; a release lane that signs and publishes the APK adds its own key. The update check of slice 3c never ships a key either: it compares the downloaded APK's certificate with the installed app's, so nothing is pinned in the source.
- **No RF or TX settings.** The companion does not edit the radio's channels, power limits or RF configuration. The slice 3a editor changes channel *files* on the phone; it has no serial port and no write path to a radio. Slice 3b reads the radio over the cable and shows what it holds, and writes nothing back.

## Building and testing

Run unit tests and build the debug APK inside a JDK 17 container:

```sh
bash tools/galena/companion-build.sh test debug
```

`tools/ci/galena-ci.yml` sets up JDK 17 and runs `tools/ci/gate.sh`, whose `quick` and `full` modes include the companion job after the Python unit tests.

## Satellite passes

Open **Satellite passes** in the Status section. Enter latitude and longitude
in decimal degrees, with negative values for south and west. For a position
from the radio, first tap **Read status**, then **Use radio fix** in the pass
window. Check the coordinates before predicting. A saved fix can be old.

Choose a local text file with one or more two-line element (TLE) pairs.
Each pair may have a name line above it. Pick a satellite and tap **Predict**.
The list covers passes that rise in the next 24 hours. Each pass shows the
UTC date and time and the compass bearing at rise, highest point and set.
Bearings run clockwise from true north. The peak also shows elevation above
the horizon. A pass already in progress is omitted.

The prediction assumes sea level and a clear horizon. Buildings, hills and
refraction can change when you can see the satellite. If the elements are more
than 14 days from the phone's own date, in either direction, the app warns you
and names that date. Choose a newer file for better timing. A grazing pass
shorter than about 10 seconds can be missed.

The app checks both checksums and catalog numbers before replacing the list.
A bad entry leaves the previous list and results in place. The near-Earth
model excludes deep space orbits with periods of 225 minutes or more.
The phone makes no network request for passes and needs no location permission.

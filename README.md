# Galena: custom firmware for the Baofeng DM-32

> [!CAUTION]
> **UNTESTED.** Galena has never been tested on a real radio. It is published so the code can be read, built and tested in the simulator.
>
> - **Do not use it on a real radio.** It can transmit where or when it should not, damage the radio, or leave it unable to start.
> - **Use it at your own risk.** The author accepts no responsibility or liability for any damage, injury, loss of data, license violation, interference, fine or other legal trouble.
> - **There is no warranty of any kind.** See [LICENSE](LICENSE).
> - **Transmitting has rules.** You need a license for the band, and you alone are responsible for following your license, the band plan and the law where you are. If you go against this warning anyway, transmit only into a dummy load, back up first (see [Deployment](#deployment)) and keep the stock firmware file so you can go back.

The radio itself shows no such warning once Galena is installed.

> [!NOTE]
> **Experimental.** Galena is a new fork. Screens, menus and behavior
> change without notice. Bugs are expected; reports with steps to
> reproduce are welcome at
> <https://github.com/BillJr99/Galena/issues/new>.

## Screenshots

The full simulator gallery is [docs/SCREENSHOTS.md](docs/SCREENSHOTS.md): every app,
every digital mode in receive, and in transmit where this build has a codec, every theme and the warning screens.
These are the main ones.

| ![Home](docs/screenshots/home.png) | ![Apps](docs/screenshots/apps.png) | ![Digital voice](docs/screenshots/app-a-dv.png) |
|---|---|---|
| Home, channel mode. | The apps grid. | A digital voice call. |

## What Galena is

Galena is a GPL-3.0 fork of [WaveX](https://github.com/uv32-wavex/wavex-dm32)
(WaveX DM-32 1.6) for the Baofeng DM-32 and DM-32UV handhelds: phone-style
apps, DMR, P25, NXDN, YSF, M17, D-STAR, dPMR, APRS, satellites, SSTV,
a spectrum scope and games, in C on the radio's C-SKY CK803S.

What changes from WaveX:

- **Amateur bands only.** Galena transmits on US amateur 2 m (144-148 MHz)
  and 70 cm (420-450 MHz) only. No CB transmit and no trunked transmit.
  A firmware lock to 2 m and 70 cm is still being built; until it lands,
  staying in those bands is up to you.
- **No encryption.** Galena removed the WaveX encryption code and menus.
  Encrypted DMR is muted on receive, and P25 scan skips encrypted traffic.
- **No web accounts or stores.** No website builder, no repeater lookup
  site, no auto-update. You build the firmware, back up, and flash it
  yourself.
- **Galena names, same credits.** WaveX branding and web links are
  replaced; every author's copyright and credit stays (see NOTICE).
- **Backup retries.** The backup page's lost-answer retry and the installer's hello retry follow
  WaveX 1.8 (wavex-uv32 #196, #185), credit EA7JRS.
- **No AMBE voice.** DMR, NXDN, YSF DN, dPMR and D-STAR voice is coded with
  AMBE, and a US patent on it (US 8,359,197) is listed as running until May
  2028. This repository therefore leaves out the AMBE voice code that WaveX
  has. In those modes the radio still shows calls, IDs, texts and data, but
  received voice is silent and PTT is refused with "No AMBE voice in this
  build". Voice in P25 (IMBE), YSF VW (receive), M17 (Codec 2) and FM works as in
  WaveX.
- **Codec module slot.** A user can side load a voice codec module the radio then
  uses; the published firmware checks it at start-up and refuses digital voice
  without one. Galena never contains, builds, hosts, links to or names a source
  for a codec. Settings > DMR & digital > Voice codec shows its name and status
  and can turn it off until restart. The same page shows a **Voice tables** line
  for the optional TETRA voice tables you side load yourself. See
  [docs/CODEC-MODULE.md](docs/CODEC-MODULE.md).

The dPMR receiver reads both IDs from a valid call header. If it misses
the header, it can still assemble the IDs from the following frames.
A valid end frame clears the IDs and starts the search for the next call.

## License

GPL-3.0, see [LICENSE](LICENSE). The pieces keep their authors' licences;
see [NOTICE](NOTICE) and [THIRD-PARTY-LICENSES.md](THIRD-PARTY-LICENSES.md)
for the full list (Codec 2, MBE/IMBE, PicoSSTV, DM32-nxdn-p25, RadioFoundry's
DMR link control and AFC fix, the WaffleCPS codeplug layout, reflector data). Names and logo rules are in [TRADEMARKS.md](TRADEMARKS.md).

## Use

Keys: **OK** opens the apps grid. **Up** and **Down** move through
channels or steps on the VFO. **SK1** switches channel to VFO and steps
through the modes (FM, AM, SSB, P25, DMR, NXDN, NXDN96, YSF, M17, D-STAR,
dPMR). **SK2** is the broadcast FM radio. **#** toggles scan. On the home screen, tap **Back**
to stop scanning on the current channel. Hold **Back** to lock the keys. Every screenshot below comes from the firmware
simulator (`make sim`, `tools/galena/screenshots/mkshots.sh`).

### Home and VFO

| ![The home screen](docs/screenshots/home.png) | ![The VFO](docs/screenshots/home_vfo.png) |
|---|---|
| The home screen. | The VFO. |

The top shows the clock (from the radio's battery-backed clock at power-on, then GPS time;
"--:--" before either), the GPS
pin, signal bars and battery. Below are the channel or VFO name, the
frequency, side A or B, squelch level, mode, S-meter, and a detail line
(FM width, repeater offset and tone; talk group and color code in digital
modes). A second card shows the other side, or the current call.

On FM receive, Home can show a short name for the last MDC-1200 unit.
Signals keeps the numeric ID and PTT indication. The [guide](docs/GUIDE.md)
explains how the ID database stores up to four local names separately from
DMR contacts. Tested in the simulator only.

### Apps

| ![The apps grid](docs/screenshots/apps.png) |
|---|
| The apps grid (OK from home). |

Tiles: DIGITAL, SCOPE, SCAN, CONTACTS, ZONES, CHANNELS, RECENT, APRS, SAT,
WEATHER, REPEAT, FM, PAGER, DUAL, CLOCK, SIGNALS, HUNT, GAMES, TOOLS, GPS,
CB, SSTV, MESSAGES. DIGITAL holds P25, reflectors, WIRES-X and DMR check.
MESSAGES holds the text inbox. The bottom dock holds CALL, TEXT, RADIO and SETUP.

| ![The CALL app](docs/screenshots/app-a-call.png) | ![The TEXT app](docs/screenshots/app-a-text.png) | ![Settings](docs/screenshots/settings.png) |
|---|---|---|
| The CALL app: DMR private calls and talk groups. | The TEXT app: short data messages. | Settings. |

### Channels, zones, contacts

| ![The ZONES app](docs/screenshots/app-a-zones.png) | ![The CHANNELS app](docs/screenshots/app-a-channels.png) | ![The CONTACTS app](docs/screenshots/app-a-contacts.png) |
|---|---|---|
| The ZONES app: your zones and the radio's old ones. | The CHANNELS app: edit, add and move channels. | The CONTACTS app: a page per mode, your own DMR contacts, talk groups, rooms and receive lists. |

Zones hold up to 128 lists and 4,000 channels (FM, DMR, NXDN, P25, YSF,
M17, D-STAR and receive-only dPMR). Galena preserves WaveX 1.7 digital
settings when it reads and rewrites a channel in the same mode. Companion
hides the tone fields for those records. Older records keep their tones.
The cable channel list uses two settings bytes for long names, so use a
full backup to save all channel settings.

The host tests cover receive settings for P25, NXDN, dPMR, YSF and M17.
They also check that a channel keeps its settings after a rename and reload.
Changing a setting after switching modes clears the previous mode's settings.
These checks run on synthetic channel records. They do not test reception on a radio.

Contacts has a page per mode (P1 / P2): your own DMR contacts (the built-in talk groups are put in on the
first start), P25 / NXDN / dPMR talk groups, YSF rooms, FM MDC IDs and the 16 receive lists. Each mode's
settings page holds your IDs and the radio's own values. OK on a contact uses it on a channel of that mode
(or the VFO); # edits, * twice deletes. Your contacts are kept in two flash sectors used in turn, so a power
cut mid-write keeps the last good list.

MESSAGES > Chats shows the DMR texts kept as conversations, one per person (private) or talk group, newest
first, the unread ones bright. A chat shows its bubbles, yours with Sending, Sent or Not sent, and OK sends
the text on the DMR channel in use, its frequency, colour code and slot. One press of Send is one
transmission: no resend on a timeout, a missing ack, a reboot or a screen change, and a failed send stays in
the chat as Not sent. Adapted from WaveX 1.7 src/chats.inc (e57b8ac). From 1.8 the received texts are kept over
power-off: this inbox, the pager pages and the Chats list come back, and a send that was going out when the
radio went off comes back as Not sent.

The 1.7 receive gate (a channel's NAC, RAN, colour code, DG-ID, CAN and its
selective talk group, own ID and receive list) covers P25, NXDN, dPMR, YSF and M17.
DMR and D-STAR have no per-channel gate, as in WaveX 1.7: DMR keeps its own
receive-list drop and D-STAR has no per-channel filter. See docs/ROADMAP.md.

Memories, the WaveX zone and the old radio's zones
(marked old, read only) all show here. RECENT lists what you heard last.
With FM decoders enabled, RECENT also lists the last eight distinct MDC units below the signal list. Repeat calls move the unit to the top of that group. These rows show a saved name or hexadecimal ID and cannot place a call or change frequency. Press * in Signals to clear the list.

| ![The RECENT app](docs/screenshots/app-a-recent.png) |
|---|
| The RECENT app: what you heard last. |

### The band plan note

The home screen and a key-up show a short note when the transmit frequency and mode do not fit the
IARU band plan of the region: two lines, the segment and what it is not for, for example
`CW / SSB / weak signal segment` and `Not for FM voice in Region 2`. The region is the one chosen
in Settings, or of the GPS fix, or of the time zone; with none of those it is Region 2, the
Americas. The note is advisory only: nothing is stopped and the radio transmits as it did. In the
United States the IARU band plan is a voluntary guideline, not a legal requirement.

### Listening: scan, dual watch, scope

| ![The SCAN app](docs/screenshots/app-a-scan.png) | ![Dual watch](docs/screenshots/app-a-dual.png) | ![The spectrum scope](docs/screenshots/app-a-scope.png) |
|---|---|---|
| The SCAN app. | Dual watch: side B shows while heard. | The band scope. |

SCAN steps through channels or zones, aiming at
about 20 ms a channel, and Home
names the channel it is on as it goes. Stopping a scan that is still
searching (Back or #) returns to the channel it started on; a scan stopped
on a signal stays there. Dual watch listens to side B
without flashing the screen. When side B has an analog carrier, the radio
allows up to 400 ms to detect a CTCSS tone or 600 ms to detect a DCS code.
The scope shows the band around you. SIGNALS graphs RSSI over time.

From WaveX 1.8: the decoded-channel cache is least recently used, so the channel in use keeps its talk
group; dual watch holds while a call rings or is up, and side B keeps its own default squelch; the
speaker switches are written only on a real change, so scan and dual watch are click-free; and after a
PC read session a dark screen wakes to a full redraw.

| ![The SIGNALS app](docs/screenshots/app-a-signals.png) | ![The S-meter tool](docs/screenshots/app-a-smeter.png) |
|---|---|
| The SIGNALS app: RSSI graph. | The S-meter tool: level, antenna check. |

### Digital voice

| ![The P25 app](docs/screenshots/app-a-p25.png) |
|---|
| The P25 screen (in DIGITAL). |

| Mode | Voice you hear | Voice you send | IDs, texts and data the mode has |
|---|---|---|---|
| P25 Phase 1 | yes | yes | yes |
| M17 | yes | yes | yes |
| YSF | VW only | no | receive, and WIRES-X room commands |
| DMR Tier II | no | no | yes |
| NXDN 4800 and 9600 | no | no | receive only |
| D-STAR | no | no | receive only |
| dPMR | no | no | receive only |
| TETRA | only with your own side-loaded voice tables | no | signalling, and speech with tables |

The "no" entries need AMBE, which this build does not have (see
[What Galena is](#what-galena-is)). Gateway commands that work by keying up
a voice call (reflector links on DMR, NXDN and D-STAR) are refused too.
Each mode has its own detail line (talk group, color code, NAC). Bad voice frames are repeated
or muted, not squawked. On a trunked P25 system an encrypted call is silent from its first frame
until its link control says so; if nothing is said, it plays after three frames, as before, instead
of chirping.

WaveX 1.7's per-channel transmit settings are kept in the channel record (src/chmode.c): a P25
NAC and an NXDN RAN of their own, a YSF DG-ID, WIRES-X room and DN / VW choice. A P25 TX NAC or
NXDN TX RAN that is not set reads as the channel's receive value, so a channel from before 1.7 and
a cleared field both send the receive setting. On a channel the transmitter sends the channel's
own field; on the VFO it sends the Settings > DMR & digital one, as before. A receive Any (a P25 NAC of
F7E or an NXDN RAN of 0) with the transmit field at Same sends the Settings value, so the wildcard
never goes out by accident; an explicit transmit field of that same value does go out.

The WaveX 1.8 fixes are in (main c245d15): the unattended senders (the APRS emergency signal's beeps, Morse
and open microphone, the Morse app's send, the CW beacon, the fox and ARTS) work on FM only. On a digital
channel each is refused with the reason on screen instead of keying the talk group; the APRS position still
goes out over DMR once a minute. The newer RF section (chip id 0x4829, set-up B) writes its own FM audio
register (0x7D = 0xE92C), GPIO 5 as function 1, and clears 0x24 in FM transmit and sets it back at receive
(N2UGS cp36, 43d6d9bd8), so its FM transmit audio is not muffled; the classic section is unchanged.

WaveX 1.8's D-STAR audio work (queztor, #175, #248, #251, #252, #254): the M17 and D-STAR
speaker shuts 200 ms after the last voice frame, a D-STAR text is taken only in order within a
transmission and shown under the caller as CALL/SUFX, and Tools > Radio check, key 8, steps the
transmit deviation (1000, 1100, 1200, 1300, 1400 Hz) for tests against a hotspot's BER.
The WaveX 1.8 receive and APRS fixes are in too (main c245d15): APRS packets decode with dual watch or the
battery saver on, key 9 drops a station from its card (9 still opens Setup from the list), a weather station's
gust and rain show on the card, an FM channel on 27 MHz stays FM, and RDS shows the EBU accented letters as
the same letter without its accent.

More WaveX 1.8 work is in. On an empty dPMR channel the sync hunt runs only while a carrier is there,
so keys and the knob stay quick while a call still opens; the channel knob's quadrature decoder queues
clicks through long draws and flash erases instead of losing them, and several VFO clicks make one
retune. Settings > Display & sound > Zone name (Off by default) shows the zone name over a channel
name on Home, the S-meter holds its peak for 2 s and reads the level ten times a second in a digital
call, and Hunt sweeps in 50 kHz coarse steps with a settled 10 kHz pass and a last settled 2500 Hz
pass, so it lands within 1250 Hz. The Text app's quick texts gain the Q codes and MY POSITION (grid
and position from the GPS), a station card's type takes the full card width, and the APRS beacon
times run from 2 to 60 minutes. Setup and My beacon's # walk one order list that skips EMERGENCY;
7, 8 and 9 all show 2 min, and a stored beacon index the radio does not know counts as Off.

WaveX 1.8's WIRES-X work (#207, #243, #204): DIGITAL > WIRES-X lists the node's rooms (P1 all, P2 the FCS
ones, 20 at a time), searches them by name, and connects to one by its exact ID (a numeric room or an
openSPOT code). SK1 or SK2 hold, set to "PTT side B" in Settings > Keys and with * having set a side B, talks
on side B while it is held; it goes back to side A only when side A was in use, otherwise it stays on
the side it was on.

### Reflectors and Quick settings

DIGITAL > Reflectors links D-STAR, M17, P25, NXDN, YSF and DMR. On DMR it also
carries DMR+ (IPSC2 servers): a private call to 4001-4999 links that reflector, 5000
asks the link, 4000 unlinks, and the reflector is heard and talked to on TG9 time slot 2.
With DMRGateway and more than one network, the Gateway prefix row (None, 1-9) steers
those private calls to the DMR+ one. The prefix shares the M17 settings byte, whose bit 0
stays M17's "talk to".

Quick settings (remko janse, PR #153) is a short Settings page for the field: SK2 held
(the default on a new radio, Settings > Keys > SK2 hold) opens it. It shows what the
channel in use has of its own first: on DMR the talk group, timeslot and colour code; on
P25, NXDN and dPMR the talk group; on an FM channel with a split the repeater. A change
counts for that channel until another is picked, as a talk group chosen in Contacts, and
# puts back what the channel says. More settings holds GPS, cable, power, width,
backlight, auto off and brightness. Back returns to the home screen.

The Channel app's Edit screen shows the new rows where the mode has the field: TX NAC on P25,
TX RAN on NXDN, DG-ID TX and WIRES-X room on YSF, and Voice (DN or VW) on YSF. Each is a picker
of the same shape as the receive row beside it, so it never appears on a mode without that field.

Bench mode writes one fixed 16-byte telemetry record over the cable (command 'v' from the
companion app). It holds the uptime, the stack headroom the program never used, the start cause
and count, the last crash vector and count, the supply millivolts, the GPS fix flags and the
digital CRC-bad counter. A reading that is not known yet carries its not-known code, not zero.
The companion Bench screen reads and formats the same fields; nothing in the record is sent by
radio. The screen saves its marks, notes and before/after readings as
`galena-bench-YYYYMMDD-HHMM.json` with **Save results**, or sends that same file with **Share**;
the JSON names the format and version, carries the app version and the time, writes `unknown`
for a value it does not have, and holds no radio serial, contacts or channel names.

CTCSS (51 tones) and DCS (104 codes) both ways,
any repeater offset, a per-channel CTCSS tail at the end of a transmission
(channel editor, CTCSS tail: Off, 180, 120 or 55 Hz; Off as before), 1750 Hz
burst on SK1 while transmitting, roger beep.
The Tone finder names a CTCSS tone or a DCS code from the flat audio, keeps a
talker's sliding voice out, asks the radio chip as a second opinion, reads the code
the right way up on either RF section (# turns it by hand), and puts the channel
and squelch back when you leave it (OK, Back, PTT, screen dark, a cable write).
DMR talk groups come from the codeplug lists or typed in CALL. Your DMR
ID and callsign go in Settings. The P25 app can follow calls or stay on one control channel
with key 6. Trunking is receive only. P25 Phase 2 is not planned.
An experimental Connect Plus mode (Settings > DMR & digital > Trunking > Con+ listen) listens to a
MOTOTRBO Connect Plus control channel and counts its messages by opcode, with a
good/bad CRC split. It does not follow calls until you fill the channel plan and
choose Con+ follow. It never transmits.

For M17, the receiver also reads the LSF's META field: a text message
(subtype 0) or a GNSS position (subtype 1), kept for the call and dropped
when the source callsign changes. No screen shows them yet; see
[docs/ROADMAP.md](docs/ROADMAP.md).

### APRS and satellites

Press **0** in the APRS station list to open the map. At 1 km, the map
shows Philadelphia-area highways behind the stations when the whole view
fits inside the coverage area. **Up** and **Down** change the range.
**P1** and **P2** select a station. Press **0** again to return to the list.
Group radar and wider views keep the station display without roads.

The offline map covers motorways, trunk roads and their ramps. It omits
local streets. Road data © [OpenStreetMap contributors, ODbL 1.0](https://www.openstreetmap.org/copyright).
See the [source and manual refresh instructions](THIRD-PARTY-LICENSES.md#philadelphia-aprs-highways).

| ![The APRS app](docs/screenshots/app-a-aprs.png) | ![Satellites](docs/screenshots/app-a-sat.png) | ![GPS](docs/screenshots/app-a-gps.png) |
|---|---|---|
| The APRS app: decode, distances, beacons. | The SAT app: passes with Doppler tuning. | The GPS app: fix, position, time. |

APRS decodes packets, shows distances and beacons your callsign, and has
its own map. SAT tracks satellites with the built-in SGP4, alarms on
passes and tunes Doppler. GPS gives position and time; the track logger
exports GPX.

In [Companion](docs/companion.md#satellite-passes), open **Satellite passes**
to predict the next 24 hours from a local TLE file. Enter coordinates or use
the last radio fix. The phone calculates passes offline using the near-Earth
SGP4 model described by Hoots and Roehrich in [Spacetrack Report No. 3](https://celestrak.org/NORAD/documentation/spacetrk.pdf)
and [Vallado, Crawford, Hujsak and Kelso](https://celestrak.org/publications/AIAA/2006-6753/).
The tests use their Vanguard verification data and a pass checked with
[Skyfield](https://rhodesmill.org/skyfield/earth-satellites.html). A grazing
pass shorter than about 10 seconds can be missed.

### Broadcast FM, weather, pager

| ![The FM app](docs/screenshots/app-a-fm.png) | ![Weather](docs/screenshots/app-a-weather.png) | ![The PAGER app](docs/screenshots/app-a-pager.png) |
|---|---|---|
| The FM app: broadcast radio (SK2). | The WEATHER app: NOAA with alert watch. | The PAGER app: POCSAG. |

SK2 jumps straight to broadcast FM. The FM app shows the station's RDS
name and text, its programme type (the US or European names), PI code,
and TP / TA when the station carries traffic; RT+ gives the artist and
title as their own line. With no GPS time, an RDS clock time sets the
radio's clock, which CLOCK then reports as "From FM radio (RDS)". A
traffic announcement is announced once, and another network's traffic
(EON) by name and frequency. When the signal has been weak for four
seconds the radio tries each alternative frequency in turn, stays on the
strongest if it is clearly better and confirms the same PI there, and
gives up otherwise, at most once every twenty seconds.

WEATHER covers NOAA with a 1050 Hz alert watch. PAGER decodes POCSAG on
the DAPNET frequency or your own.

### Pictures, games, clock

| ![SSTV](docs/screenshots/app-a-sstv.png) | ![The GAMES app](docs/screenshots/app-a-game.png) | ![The CLOCK app](docs/screenshots/app-a-clock.png) |
|---|---|---|
| The SSTV app: receive pictures. | The GAMES app. | The CLOCK app: sleep timer, alarms. |

SSTV receives pictures in the common modes. GAMES holds the built-in
games. CLOCK shows the time big and holds the sleep timer.

### Fox hunt and tools

| ![The HUNT app](docs/screenshots/app-a-hunt.png) | ![The TOOLS app](docs/screenshots/app-a-tools.png) |
|---|---|
| The HUNT app: signal strength, pitch, count. | The TOOLS app. |

HUNT meters a fox hunt signal with pitch and count. TOOLS holds the
small utilities:

| ![Tone scan](docs/screenshots/app-a-tone.png) | ![DTMF](docs/screenshots/app-a-dtmf.png) | ![Morse](docs/screenshots/app-a-morse.png) | ![Waypoints](docs/screenshots/app-a-waypt.png) |
|---|---|---|---|
| Tone scan: find the repeater tone. | The DTMF tool. | The Morse tool: send and practice. | Waypoints: distance and bearing. |

| ![The REPEAT app](docs/screenshots/app-a-repeat.png) |
|---|
| The REPEAT app: nearby repeaters. |

The REPEAT app lists nearby repeaters with offset, tone, distance and
direction. The radio check in TOOLS shows cable bytes, clock and crash
log for debugging.

## Deployment

You need: a DM-32 or DM-32UV, its USB programming cable (two-pin K-plug),
and the Galena flasher app. Build the firmware first (below), or take a
release build.

The flasher configures the common USB serial adapter chips: CDC-ACM,
CH340, CP210x, FTDI and PL2303. The CH340, CP210x, FTDI and PL2303 support
has not been tried on a real cable.

1. **Back up first.** With the radio still on stock firmware, back up its
   calibration and channels with `tools/dm32-backup.html`. It writes the
   backup and a `.sha256` manifest beside it (name, size, SHA-256, date).
   The installer checks that pair before its first write; without one it
   warns plainly and asks once more, but it never blocks the install. Keep
   the stock firmware file too.
2. Put the radio in update mode: radio off, cable in, hold **PTT** and
   **SK1** while turning it on, until the green light shows.
3. Flash the Galena build with the flasher app. The radio restarts into
   Galena. This build has no AMBE voice.
4. Turn the radio on normally with the cable in to load your channels,
   repeaters and satellites.

**Recovery.** Galena never writes the radio's update mode, so Baofeng's
own firmware installs again with the same steps, even after a failed
install. If a flash fails halfway, start again at step 2.

The backup page and the installer ask for the radio again when the cable
loses what they sent first (a Prolific PL2303 on macOS does this): the backup
page says PSEARCH up to three times, and the installer says its hello up to
three times, a second apart, while the radio stays silent. A radio whose
password bytes read FF FF has no password, as the backup page reports.

### The offline web folder

The channel editor previews qdmr YAML imports as receive-only channels.
Use explicit names and receive frequencies. A bare frequency means MHz, and
the editor rounds to the nearest 10 Hz. Resolve any tagged defaults in
required fields before importing. Review the preview and omitted fields
before applying changes.

When the editor writes channels to the radio, AM stays receive-only.
USB and LSB both use the radio's single receive-only SSB mode. The
radio record cannot distinguish the two sidebands. A digital channel's
group-call flag is written to the record's flags byte (bit 1), the bit
`src/chans.c` reads back as `group`, so a group call survives the round trip.
For a DMR channel, select **Group** in the channel editor for a group call.
Clear it for a private call. This leaves the color code, slot and talk group unchanged.
In Companion, open a DMR channel and tap **Group call** to switch between
group and private calls. Both the live channel list and the backup viewer
show the call type for digital channels.

Every PC tool also ships as one folder with no network connection at all:
`dist/galena-<version>/web/` in a release, built by `tools/galena/offline-build.sh`.
It holds a start page (`index.html`), the channel editor, the backup page, the
installer (when the release built it) and the repeater list, plus a
`SHA256SUMS` for the whole folder. Each page ships as one file with its module
imports flattened into a plain script, because a browser refuses `import` on a
`file://` page; the sources in `tools/` keep their imports. Open `index.html` in
Google Chrome or Microsoft Edge. A check (`tools/ci/check_offline_pages.py`)
fails the build if any packaged page would load something from the internet, and
`tools/galena/offline-file.page.test.mjs` opens every packaged page from disk to
prove no button is dead.

The flasher app's own screens (connect, back up, flash, restore, errors) are not
in this gallery: they are Android views, and drawing them needs an emulator or a
phone, which the simulator cannot do. The steps above say what each one shows.

### Try-page flash image

The local demo page (`local-demo/index.html`, served over HTTP next to
`build/wavex-dm32.wasm`) keeps the emulated radio's settings and channels in the
browser between visits. It saves the image to local storage when the page hides,
and stages it back on the next visit. Nothing ever leaves the browser: the image
stays in local storage unless you download it yourself.

Three buttons sit under the radio. Reset to factory erases the kept image,
returns the settings to factory and starts the radio clean. Download image
saves the flash image to a file. Load image stages a file back into the radio.
A damaged file, or one from a newer page, starts the radio clean with one
message instead of a broken screen. The format (magic `GXF1`, a version, the
settings block, then the 192 KiB channel area) is defined beside the page in
`tools/galena/flash-image.mjs`, with Node tests that pack, parse, reject and
round-trip it through the real wasm exports. CI builds the wasm and runs that
round trip on every push, and opens the page in a browser to click Reset,
Download and Load.

### TETRA receive (experimental)

Tune to one channel, then open **Tools > TETRA receive**. Press OK to
switch between a trunked downlink and a direct call. Press # to reverse
the discriminator polarity. Back returns to the previous receiver.
The radio stays on that frequency, shows signalling and refuses transmissions.
There is no call following. Audio is optional: with no voice tables loaded, or on
an encrypted call, the radio stays silent; with your own legally obtained TETRA
voice tables side loaded (Settings > DMR & digital > Voice codec shows **Voice
tables** present), a clear call plays speech.

The [receive screen](docs/screenshots/app-a-tetra.png) shows the measured
sample rate, lost input blocks, network and call identifiers when available,
and counts of valid and failed CRC checks. The simulator has no discriminator
and shows “Input unavailable.” The initial scale of 1,200 counts per kHz
comes from N2UGS `dmr_glue.c`. Verify it on both RF sections before relying
on reception.

### Ships AIS (receive only)

Open **Tools > Ships AIS** and the radio listens on the two marine AIS
channels, 161.975 and 162.025 MHz, in turn. It decodes the 9600 bit/s GMSK
transmissions of ships, base stations and aids to navigation (ITU-R
M.1371-5) and lists them by MMSI, name and last heard. OK on a row shows a
ship's position, speed and course, and its distance and direction when your
own GPS fix is on. The list stays put through a redraw (a toast coming or going) and P1 / P2 changes
channel without losing the ships. A scan that was running starts again when you leave.

The 9600 bit/s signal needs the discriminator from near 0 Hz to about 5 kHz,
so the app runs on the radio's wide tap (32 kHz); the 8 kHz voice tap cannot
feed it. The app never transmits, and PTT while it is open is refused.

Run `make ais` to check the message fields, the HDLC framing and the
receiver against made-up frames on a PC. See
[G29](docs/BENCH-TESTS.md#galena-ships-ais-0101-ships-ais) for the bench check.

## Development and tests

Run `make tetra-host` to check TETRA reception on a PC. The tests generate
32 kHz samples for a trunked downlink and direct calls. They check timing,
error correction, call tracking and loss of signal. The radio uses the
same decoder. See [G38](docs/BENCH-TESTS.md#galena-n2ugs-tetra-fixed-channel-reception)
for the wired bench check.

The same command tests a separate host-only speech decoder with synthetic
inputs. It checks that switching from a clear call to an encrypted or unknown
call discards pending samples. The radio still receives signalling only.

The signalling tests and receiver come from N2UGS (`einsteine77/n2ugs-cps`, revision
`9240b786c26206e051104ac76715901c5fdbb3a7`). The work builds on
pyopower's portapack-tetra and the M17Forge contributors' work, with
changes by lyra XE1POC. EA1NK contributed the Reed-Muller decoder and
its test. The decoder follows tetra-kit. See the
[licence notes](THIRD-PARTY-LICENSES.md).

The toolchain lives in Docker only: never install it on your machine.
Firmware builds run in a container on the build host.

```sh
sh tools/build-csky-toolchain.sh     # C-SKY GCC, into the container
make                                 # the firmware
make sim                             # the desktop simulator
make test                            # host tests plus the simulator
bash tools/galena/screenshots/mkshots.sh build/sim docs/screenshots
```

The Android apps live in `flasher/` (flash and restore) and `companion/`
(backup and cable readouts, the one write is loading the street-map area, a hand-entered contact log with ADIF import
and export, a repeater list from a CHIRP or RepeaterBook CSV, a bench checklist from
`docs/BENCH-TESTS.md`, an ordered one-evening walk of it in `docs/BENCH-EVENING.md`, net control with check-in selection and text and CSV export,
and ICS-213 messages). Build and test either in a JDK 17 container with
`bash tools/galena/flasher-build.sh test debug` or
`bash tools/galena/companion-build.sh test debug`; see
[docs/flasher.md](docs/flasher.md) and
[docs/companion.md](docs/companion.md).

`src/` is the firmware. `sim/` runs the real UI on your computer: every
README screenshot comes from it, scripted by key name (`sim "ok"`,
`sim "open:7"` for an app tile; see `tools/galena/screenshots/mkshots.sh`
for the full list). `tests/` holds the host tests; `tests/readme_links_test.sh`
fails if a screenshot or relative link in this README is missing.

Thanks to the WaveX authors (including the 1.7 chats in src/chats.inc, adapted here) and to **Manuel EA7JRS** (APRS, GPS, compass,
S-meter, scan, distances, reflectors), **Jlecouffe** (SSTV, POCSAG),
**W4PFI** (YSF through hotspots), **Lyra XE1POC** (DM32-nxdn-p25 voice
framing, FM receive continuity tests, and the P25 caller name in the low speed data, from
`n2ugs-cps` firmware-source 9240b786c), **The RadioFoundry Authors** (DMR talker alias and GPS Info
decoding, the P25 caller name in the low speed data, and the FD6818 AFC-off fix in FM receive, #1958; P25 patch layouts from `n2ugs-cps` 00375ec35; Capacity Plus layouts, MIT, via N2UGS `78ec13f5e` and W2WFP radioworks; and the AIS message fields, HDLC framing and 9600 bit/s GMSK receiver from M17Forge `core/ais` and `core/data9600`; MIT), and **Jeremy Medinac N2UGS** (Hytera XPT layouts, GPL-3.0-or-later, N2UGS `9240b786c`), and **compuvin** (the stock DM-32UV codeplug layout in WaffleCPS) for the work Galena builds on, and to everyone who tested and
reported upstream.

### Shared wide input for AIS and TETRA

Run `make widetap-test` to check the receive path with simulated registers.
The test injects a failed write at each step and checks that the previous
settings return. The input has no menu of its own.

After stopping DMR and selecting the discriminator route with `rf_dmr(1, hz)`,
call `c7_wide_open(counts_per_khz, polarity)`. Use `0, 0` for unknown
calibration. Read 256 signed samples at a time with `c7_wide_read`.
The 2 ms timer fills the same ring as the ordinary tap. A full ring drops
the oldest block. Check `c7_wide_info` for drops and the observed rate over
125 block intervals. A zero rate means the first interval is incomplete.
Call `c7_wide_close` before changing receivers.

On a wired receive bench, check the 25 kHz IF and the nominal 32 kHz rate.
Measure the signed change in sample mean from carrier center to +1 kHz
for each RF section. Record the magnitude as counts per kHz and the sign
as polarity. Check response through 9 kHz, drops during redraws and normal
8 kHz reception after leaving the mode. These values await hardware checks.

The HR_C7000 settings follow The RadioFoundry Authors and lyra XE1POC,
N2UGS `hrc7000_air.c` at `9240b786c26206e051104ac76715901c5fdbb3a7`
([MIT licence](LICENSES/MIT.txt)).

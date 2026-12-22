<div align="center">

<img src="assets/wavex-logo.png" width="140" alt="WaveX logo">

# WaveX — custom firmware for the Baofeng DM-32

**A new operating system for the Baofeng DM-32 DMR handheld.** Phone-style apps, a Call app for private DMR calls, P25 with trunking, NXDN, YSF with WIRES-X, M17, D-STAR, APRS, satellites, SSTV both ways, FLEX and POCSAG pagers, NOAA alerts, a spectrum scope, the repeaters near your ZIP code, a network page on the cable, and Pac-Man.

Install it from your browser. No software to install. The radio's update mode is never touched, so Baofeng's firmware can always go back on.

![Version](https://img.shields.io/badge/firmware-1.6-2EB7FF)
![Size](https://img.shields.io/badge/size-693%20of%20880%20KB-orange)
![MCU](https://img.shields.io/badge/MCU-C--SKY%20CK803S-blue)
![License](https://img.shields.io/badge/license-GPL--3.0-green)
![Views](https://komarev.com/ghpvc/?username=uv32-wavex-wavex-dm32&label=views&color=8a2be2)
[![Discord](https://img.shields.io/badge/Discord-join%20the%20chat-5865F2?logo=discord&logoColor=white)](https://wavexradio.com/discord)
[![Ko-fi](https://img.shields.io/badge/Ko--fi-buy%20us%20a%20coffee-FF5E5B?logo=ko-fi&logoColor=white)](https://ko-fi.com/wavexradio)

**[🌐 wavexradio.com/dm32](https://wavexradio.com/dm32/)** · **[⚡ Install it now](https://wavexradio.com/dm32/install)** · **[🛠 Build your radio](https://wavexradio.com/dm32/build)** · **[🧰 WaveX CPS](https://wavexradio.com/dm32/cps)** · **[🎨 Studio](https://wavexradio.com/dm32/studio)** · **[📖 Features](docs/FEATURES.md)** · **[📺 YouTube](https://www.youtube.com/@WaveX-Radio)**

**[▶ Watch the video tour](https://www.youtube.com/watch?v=DjnWMp19cbg)** · **[🎮 Try it in your browser](https://wavexradio.com/dm32/try)** · **[📡 Repeaters by ZIP code](https://wavexradio.com/dm32/repeaters)** · **[🩺 Radio check](https://wavexradio.com/dm32/check)** · **[💬 Discord](https://wavexradio.com/discord)** · **[☕ Support](https://ko-fi.com/wavexradio)**

<img src="screenshots/banner.png" alt="WaveX DM-32 screens: home, apps, Call, Text, P25, scope">

</div>

> [!IMPORTANT]
> **Back up first.** Run the [backup page](https://wavexradio.com/dm32/backup) once while the radio is still on Baofeng's firmware: it saves your calibration and channels. Unlike the UV-32, the DM-32 **can always go back to stock**: WaveX never writes the radio's update mode, so Baofeng's own firmware installs again with the same installer, even after a failed install.
>
> **You use this at your own risk.** Transmitting needs the right licence (amateur and/or GMRS). Read [Legal and safety](#legal-and-safety) before you key up.

---

## New in 1.6

- 💬 **MESSAGES** (EA7JRS, [#133](https://github.com/uv32-wavex/wavex-dm32/pull/133)): a new home tile with an **Inbox** of everything received as text (APRS messages and bulletins, POCSAG and FLEX pages, DMR, WaveX, D-STAR and M17 texts; the 16 newest until power-off), with APRS messages, the Pager and Text in the same place. A red badge counts the new ones.
- 🧩 **DIGITAL** (EA7JRS, [#124](https://github.com/uv32-wavex/wavex-dm32/pull/124)): a home tile, in P25's place, for P25 trunking, Reflectors, WIRES-X and DMR check (these three were in TOOLS). The M17, D-STAR and P25 receivers now share their memory, which leaves the radio about 7 KB more room.
- 📨 **DMR texts and private calls** ([#136](https://github.com/uv32-wavex/wavex-dm32/issues/136)): a received text shows a banner with the sender and keeps a count on the top bar until you open Text; a private call you didn't answer shows "Missed private call", chimes and goes in Recent calls. In the Call app, type an ID and press **P2** for a standard DMR private call on your DMR channel, so other makes hear it.
- 🔁 **Repeaters and hotspots** (David Arroyo, [#143](https://github.com/uv32-wavex/wavex-dm32/pull/143)): an OK beep when the DMR repeater answers, failure tones and "Repeater lost" when it doesn't. **XLX through Pi-Star's DMRGateway** and **Link status** in DIGITAL > Reflectors (EA7JRS, [#146](https://github.com/uv32-wavex/wavex-dm32/pull/146)).
- 🟡 **YSF: a DG-ID for each channel** ([#142](https://github.com/uv32-wavex/wavex-dm32/issues/142), EA7JRS [#145](https://github.com/uv32-wavex/wavex-dm32/pull/145)): a YSF channel's TG / ID field (1-99) is its DG-ID, sent whenever you use that channel; the CPS and the Channel Manager call it DG-ID. **C4FM GPS** (EA7JRS, [#99](https://github.com/uv32-wavex/wavex-dm32/pull/99)): Yaesu radios' positions show on the APRS list, the group watch and the home screen; Settings > Share GPS (Off by default) sends yours.
- ⭐ **D-STAR**: the receiver goes quiet the moment the other station lets go of PTT (it reads the end-of-transmission pattern, and a signal that just disappears is muted within a fraction of a second), a steadier lock (EA7JRS, [#102](https://github.com/uv32-wavex/wavex-dm32/pull/102), [#112](https://github.com/uv32-wavex/wavex-dm32/pull/112)), and 1,455 reflectors to pick from (EA7JRS, [#147](https://github.com/uv32-wavex/wavex-dm32/pull/147)).
- 📍 **APRS**: a **Custom** frequency in Settings > APRS, for any channel from 144.000 to 148.000 MHz ([#111](https://github.com/uv32-wavex/wavex-dm32/issues/111)); weak and distorted packets decode better (EA7JRS, [#96](https://github.com/uv32-wavex/wavex-dm32/pull/96), [#116](https://github.com/uv32-wavex/wavex-dm32/pull/116)); symbol names, group messages, and messages to ALL, QST or CQ shown like bulletins (EA7JRS, [#144](https://github.com/uv32-wavex/wavex-dm32/pull/144)). **ARS**: the repeater offset from your region's band plan (Settings > Channel > ARS, Off by default; EA7JRS, [#98](https://github.com/uv32-wavex/wavex-dm32/pull/98)). **GPS**: a steadier course and position, and the error in m or ft (EA7JRS, [#149](https://github.com/uv32-wavex/wavex-dm32/pull/149)).
- 👀 **Dual watch** listens on side B with B's own channel, tone, squelch and decoder, and stays on B for 5 s after it goes quiet (EA7JRS, [#137](https://github.com/uv32-wavex/wavex-dm32/pull/137)).
- 🔔 **Settings > Display & sound > Beep level** (Mid, Low, High), DTMF tones that come through on the other radio, and a refused transmission now says why (CB, marine, GMRS FM only and so on) (EA7JRS, [#140](https://github.com/uv32-wavex/wavex-dm32/pull/140), [#135](https://github.com/uv32-wavex/wavex-dm32/pull/135)). Tools > CB: **#** switches AM / FM (receive only; EA7JRS, [#121](https://github.com/uv32-wavex/wavex-dm32/pull/121)).
- 📻 **Fixed:** FM radio presets are kept over power-off (1.5 lost them: add yours again once, and check Text format, DMR replies and Roger level if you saved presets on 1.5). DMR audio with Decoders On ([#104](https://github.com/uv32-wavex/wavex-dm32/issues/104)). FLEX pages decode again (remko janse, [#115](https://github.com/uv32-wavex/wavex-dm32/pull/115)).
- 🛠 **DIGITAL > DMR check, key 0**: a raw data page that shows how another radio sends its texts, checks and alerts ([#75](https://github.com/uv32-wavex/wavex-dm32/issues/75)). CAT / rigctld: split, CTCSS and mode (EA7JRS, [#110](https://github.com/uv32-wavex/wavex-dm32/pull/110)). A low-stack warning, kept in the crash log (EA7JRS, [#119](https://github.com/uv32-wavex/wavex-dm32/pull/119)). Settings and long lists scroll without flicker (Eric, [#141](https://github.com/uv32-wavex/wavex-dm32/pull/141)), and messages and pages fit the screen.
- 🧰 **On the website:** the [WaveX CPS](https://wavexradio.com/dm32/cps) and the [WaveX Channel Manager 1.2.3 beta](https://wavexradio.com/dm32/manager) read and write 1.6's settings (Beep level, Custom APRS, ARS) and a YSF channel's DG-ID.

Thanks to **Nicola OE1PNN** for testing 1.5 in depth and reporting what he found, and to everyone who reported on GitHub and Discord.

## New in 1.5

- 📶 **DMR with Baofeng's own firmware and the other makes** ([#75](https://github.com/uv32-wavex/wavex-dm32/issues/75)): private call requests, radio checks (ETSI and Motorola forms) and call alerts are answered, confirmed data is acknowledged, and Motorola TMS texts are read and acknowledged. New in Settings > DMR & digital: **DMR replies** (On; the radio only ever answers its own ID) and **Text format**: Standard (what Anytone, TYT and Baofeng's own firmware send), ETSI or Motorola. Texts between WaveX radios work as before.
- 🚓 **A new P25 receiver** (EA7JRS, [#85](https://github.com/uv32-wavex/wavex-dm32/pull/85)): integrate-and-dump C4FM, soft-decision Golay and a NID flywheel, for weak and fading signals. Scan passes encrypted calls, and encrypted voice is muted instead of played as noise.
- 🔀 **DMR roaming from Settings** (EA7JRS, [#77](https://github.com/uv32-wavex/wavex-dm32/pull/77)): Roaming On or Keep TG, Roam below, Roam after, and Roam now on a key; the card goes back to the channel's talk group after a call. **dPMR** shows the caller's and the called ID ([#83](https://github.com/uv32-wavex/wavex-dm32/issues/83)).
- 🖼 **SSTV transmit:** the SSTV app's send page (**#** on the receive page) sends your start-up picture or a test card in Robot 36/72, Martin M1/M2 or Scottie S1/S2, with your callsign in a bar and in Morse after it (FM, ham bands only, never the satellite sub-bands). Pictures now start from their VIS code, and SSTV keeps the radio in FM while it is open (EA7JRS, [#90](https://github.com/uv32-wavex/wavex-dm32/pull/90)).
- 📟 **FLEX pager** (1600 bps, as P2000) beside POCSAG, with a capcode filter and the Pager mode and Page alert settings (remko janse, [#60](https://github.com/uv32-wavex/wavex-dm32/pull/60)). **FM radio presets**: 10 of them, **#** saves, **\*** lists (remko janse, [#65](https://github.com/uv32-wavex/wavex-dm32/pull/65)). RDS names show on weaker stations too.
- 🌦 **Weather** (EA7JRS, [#56](https://github.com/uv32-wavex/wavex-dm32/pull/56)): NOAA SAME alerts decoded, only for your counties if you set them (up to four), the seven NOAA channels with an S-meter each, and APRS weather stations nearest first.
- 🛰 **Satellites** (EA7JRS, [#48](https://github.com/uv32-wavex/wavex-dm32/pull/48)): sorted by the next pass, the pass to the second, sky and pointing pages, Doppler on both links. APRS through the ISS (145.825, [#52](https://github.com/uv32-wavex/wavex-dm32/pull/52)) and APRS QSY ([#70](https://github.com/uv32-wavex/wavex-dm32/pull/70)).
- 📍 **APRS group watch** (EA7JRS, [#71](https://github.com/uv32-wavex/wavex-dm32/pull/71)): who in your group is in range, a radar, ping and poll, man down and an emergency signal; a My beacon page; a Packet sound setting; APRS+ themes ([#58](https://github.com/uv32-wavex/wavex-dm32/pull/58)).
- 📈 **Scope** (EA7JRS, [#53](https://github.com/uv32-wavex/wavex-dm32/pull/53)): a frequency scale, a marker, S units, peak hold and the noise floor. **Hunt** keeps the six strongest signals it found (**1**-**6** listens, **\*** clears).
- 🧭 **More tools** (EA7JRS): VOR (the nearest VORs, tune one, check its ident, your radial from the GPS, [#54](https://github.com/uv32-wavex/wavex-dm32/pull/54)), SSDV images in FSK ([#68](https://github.com/uv32-wavex/wavex-dm32/pull/68)), a CTCSS and DCS tone finder ([#45](https://github.com/uv32-wavex/wavex-dm32/pull/45)), a CW beacon, a fox and ARTS in the Morse app ([#44](https://github.com/uv32-wavex/wavex-dm32/pull/44), [#72](https://github.com/uv32-wavex/wavex-dm32/pull/72)), repeaters with their mode ([#69](https://github.com/uv32-wavex/wavex-dm32/pull/69)). Waypoints now show an arrow, distance and bearing.
- 🎚 **Audio settings that say RX or TX** (EA7JRS, [#78](https://github.com/uv32-wavex/wavex-dm32/pull/78), [#76](https://github.com/uv32-wavex/wavex-dm32/issues/76)): Mic TX for FM and for the digital modes, FM RX gain, digital RX AGC and RX gain, and a mic meter while you talk. **Roger**: Off, On, Long, Low or Melody, with a Roger level.
- 📡 **Transmit:** High power starts at Full, as on Baofeng's firmware (5 W is the other choice). Never on 406.0-406.1 MHz (the emergency beacons' band); the factory range tops out at 470 MHz. What the radio sends by itself (beacons, the CW fox, ARTS, frames from the PC) keeps a 50 % duty limit over 6 minutes and follows your IARU region; PTT is never held back (EA7JRS, [#86](https://github.com/uv32-wavex/wavex-dm32/pull/86), [#50](https://github.com/uv32-wavex/wavex-dm32/pull/50)). **Freq trim** in 0.1 ppm steps ([#67](https://github.com/uv32-wavex/wavex-dm32/issues/67)).
- 🎨 **Outdoor theme** (black, with a bright yellow bar, [#75](https://github.com/uv32-wavex/wavex-dm32/issues/75)), LED patterns ([#57](https://github.com/uv32-wavex/wavex-dm32/pull/57)), screens drawn without flicker (EA7JRS, [#80](https://github.com/uv32-wavex/wavex-dm32/pull/80), [#74](https://github.com/uv32-wavex/wavex-dm32/issues/74)), Settings rows in one size, and a ring round the selected app (Eric, [#93](https://github.com/uv32-wavex/wavex-dm32/pull/93)). Time zone: **#** opens the UTC offset.
- 🔑 A key held for Key lock also unlocks. The Call app keeps P1, P2, Back and OK while it transmits, and hands-free talk ends after 3 minutes when no TX limit is set. The GPS app turns the GPS on and off with **\***.
- 🛠 `make demo` builds the browser emulator and serves it on your computer (Eric, [#51](https://github.com/uv32-wavex/wavex-dm32/pull/51)).
- ⏸ **VOX is not in 1.5.** It is being rebuilt on the microphone level Baofeng's firmware reads; a VOX level kept from 1.4 is turned off. dPMR, SSB and AM stay receive only.
- 🧰 **New on the website:** the [WaveX CPS](https://wavexradio.com/dm32/cps) (beta), with zones and channels, repeaters, satellites, contacts and IDs, settings, Studio and live tools in one place; the classic [My radio](https://wavexradio.com/dm32/radio) page is still there. The [WaveX Channel Manager 1.2.2 beta](https://wavexradio.com/dm32/manager) reads and writes 1.5's settings.

## New in 1.4

- 🔄 **Updated to 1.4.1 (December 12):** the [WaveX Channel Manager](https://wavexradio.com/dm32/manager) (1.2 beta) can read back the radio's repeaters, satellites, start-up picture and DMR ID database, list the radio's own zones (the WaveX zone, the old radio's zones) as the ZONES app shows them, and write only what changed: the radio sends a checksum of each part of its channel memory. Nothing else changes; DMR is exactly as in 1.3.
- 🔊 **P25 sounds clean.** A badly hit voice frame is repeated or muted (the P25 vocoder standard's rules) instead of played as a squawk, and receive audio no longer drops out while the screen updates: a timer interrupt collects it now (reported by Kr on Discord). NXDN, YSF and dPMR get the same repeat and mute.
- 🎙 **Digital transmit keeps up** when the radio is busy: several voice frames are encoded per pass when it falls behind, and P25 builds its next voice unit in the slot interrupt if the queue runs low, so no gaps and no "Transmit stopped (no slots)" in the middle of an over. PTT pressed again while an over is ending starts a new one.
- 📻 **NXDN ignores noise:** a call starts only with a VCALL that passes its CRC (or a whole SACCH superframe), at 4800 and 9600. A minute of noise used to bring about 30 false calls, now none ([uv32 #115](https://github.com/uv32-wavex/wavex-uv32/issues/115)).
- 📡 **YSF through hotspots and repeaters:** sent at the standard wide deviation with a lead-in preamble, so MMDVM / WPSD hotspots decode it and your callsign shows (W4PFI, [#63](https://github.com/uv32-wavex/wavex-dm32/pull/63)).
- 🌍 **Tools > Reflectors** (EA7JRS, [#59](https://github.com/uv32-wavex/wavex-dm32/pull/59)): link and unlink reflectors through Pi-Star / MMDVMHost hotspots and repeater gateways. D-STAR (REF / XRF / DCS from a list; Route: Gateway now sends the repeater header MMDVMHost needs), M17, P25 and NXDN talk groups, the YSF DG-ID, and the DMR parrot and unlink.
- ✈️ **Air band:** between 108 and 136 MHz the radio always listens in AM, whatever the mode (a VFO left on NXDN ran the NXDN decoder there). **HUNT** picks a signal's mode only from frames it can decode, otherwise FM.
- 🧰 **Settings > Decoders** no longer stops P25 receive (or NXDN, YSF, M17, D-STAR and dPMR; reported by Kr). The **APRS app** listens in FM on the APRS frequency even when the VFO was on DMR. A channel made from the VFO keeps the VFO's mode.
- 📶 **DMR is exactly as in 1.3.**
- 🛠 `tools/build-csky-toolchain.sh` makes its folders and downloads the sources it needs.

## New in 1.3

- 📶 **DMR on the newer DM-32 (01.050 radios, "RF section B" in Radio check) works.** Those radios have a different RF chip, and WaveX fed its receive audio to the DMR chip the classic radios' way; 1.3 does it the way Baofeng's own 01.050 firmware does, and only listens to the channel's colour code there, as the stock firmware does. Side by side, every radio hears every other at once ([#11](https://github.com/uv32-wavex/wavex-dm32/issues/11), [#31](https://github.com/uv32-wavex/wavex-dm32/issues/31)).
- 📶 **DMR after a call or your own transmission:** the receiver lets go of the last sender's timing on its own, so the next caller is heard (the "silent until I change the time slot" problem on simplex hotspots). Watchdogs restart a transmission or a receiver that stalls.
- 🗂 **Channel mode:** tick zones with **0** in ZONES and Up / Down and the knob run through them as one list; Scan > My zones scans them. Hold **SK1**: from the VFO back to the channels, or on a channel to the next ticked zone.
- 📍 **APRS rebuilt** (EA7JRS, [#42](https://github.com/uv32-wavex/wavex-dm32/pull/42)): messages with acks, every position format read, symbols (pick yours: APRS > 9 Setup > Symbol), station cards, SmartBeaconing profiles, FX.25 and IL2P, a fill-in digipeater (off by default).
- 🧭 **GPS** (EA7JRS): the fix expires, satellites and signals, 2D / 3D and HDOP, a compass page with GO TO and magnetic variation, great-circle distances ([#38](https://github.com/uv32-wavex/wavex-dm32/pull/38), [#40](https://github.com/uv32-wavex/wavex-dm32/pull/40), [#41](https://github.com/uv32-wavex/wavex-dm32/pull/41)). **S-meter** to S9+60 ([#39](https://github.com/uv32-wavex/wavex-dm32/pull/39)).
- 🖼 **SSTV receive**, **POCSAG from the flat audio** (512 / 1200 / 2400) and a **computer page** over the cable with the pager history, APRS map, SSTV pictures and audio (Jlecouffe, [#32](https://github.com/uv32-wavex/wavex-dm32/pull/32), [#33](https://github.com/uv32-wavex/wavex-dm32/pull/33), [#36](https://github.com/uv32-wavex/wavex-dm32/pull/36)).
- 🔎 **Scan** moves on from a digital channel when the call ends ([#37](https://github.com/uv32-wavex/wavex-dm32/issues/37), [#43](https://github.com/uv32-wavex/wavex-dm32/pull/43)); leave a channel out of scans for good (**\*** twice while scanning, or **4** in the channel list).
- 🎚 **CTCSS and DCS** each with its own Receive and Transmit; tones and codes from the RF chip with your radio's calibrated levels, as Baofeng's firmware sends them; the DCS turn-off code at the end.
- 📻 **AM** on the VFO and in dual watch (side B listens in AM when that channel is AM, [#35](https://github.com/uv32-wavex/wavex-dm32/issues/35)); dual watch stays on after power-off ([#30](https://github.com/uv32-wavex/wavex-dm32/issues/30)); a UTC offset ([#29](https://github.com/uv32-wavex/wavex-dm32/issues/29)); FM broadcast station name ([#34](https://github.com/uv32-wavex/wavex-dm32/issues/34)); your own talk group names.
- 🧹 **The VFO starts clean:** a typed frequency no longer carries the last repeater's offset and tone (a message says what was turned off). A signal muted by the tone or code shows a grey meter and "no tone".
- 🛠 **Tools > DMR check** shows what the DMR modem received and sent, for DMR bug reports. A crash now shows a "WaveX stopped" screen instead of going dark.
- 📖 **[User guide](docs/GUIDE.md)**: every key, mode and app, with pictures.

## New in 1.2

- 🔊 **FM receive with no audio, fixed.** On many radios FM only played with dual watch, scan or an app open: with Text alerts on, the receiver stayed in a texts-only mode.
- 🔇 **Squelch:** it could stay open at every level since 1.1.2. Only the noise reading opens it now; the signal level only keeps it open, counted from your radio's own quiet reading. New installs start at SQ 4; a squelch set with P1/P2 stays after power-off.
- 📶 **DMR:** no more getting stuck "in call" after the first call.
- 🎙 **VOX** could hold the transmitter on (newer 01.050 radios): it listens to the mic now, PTT takes over, a 60 s limit, and "VOX TX" on the home screen.
- 📻 **YSF, NXDN, P25, M17, D-STAR:** the carrier drops as soon as PTT is released.
- 👀 **Dual watch** no longer flashes between the sides, and PTT no longer turns it off. The battery saver no longer leaves the radio deaf.
- 🎛 **SK1 goes through every mode again**, and YSF / D-STAR channels no longer show as DMR.
- 🗂 **Per channel:** squelch, power, AM / SSB receive and a DMR receive talk group list. **Zones:** delete your own (\* twice), copy an old radio zone into yours (5), 250 nearest repeaters (was 32), and Settings > Zones & region (hide zones, 27 time zones, APRS frequency and path, CB regions).
- 💡 Type a channel number to jump to it; an LED setting with a standby blink; a Green theme; the radio's ID in Settings > About; an APRS map; DAPNET 439.9875 and your own frequency in the Pager.
- 🌐 **Website:** the voice codec from every Baofeng DM-32 firmware (01.032 to 01.050); backup **Restore** and the radio's ID on the backup page; more CSV layouts and zone splitting in the zone editor; your own contacts in the DMR ID database; a [usage guide](https://wavexradio.com/dm32/guide).
- 🔑 **Install without the keys (beta):** the installer can also load WaveX through the radio's boot ROM, as RadioFoundry's installer does: pick **No keys**, leave the radio off, click Connect and install, then switch it on. It checks it's a DM-32 before writing anything and never writes Baofeng's bootloader. Update mode (PTT + SK1) stays the usual way, and its first answer no longer fails when the cable still holds the radio's power-on bytes.
- 🟥 The installer and the builder now ask you to tick that WaveX is still being worked on and has bugs.

## New in 1.1.2

- 🔌 **Cable link fixed.** Sending settings, channels, zones, repeaters or a boot picture from the website failed on most radios ("the radio didn't answer", 0 bytes back) while reading worked. The radio threw away long messages from the PC part-way through. That's fixed, on any cable. Also: holding PTT for more than about 51 seconds could let go for a moment.
- 🌐 **Website and installer:** the DM-32 pages now pick the cable's port the same way the UV-32 pages do (Chrome's list, every time), and a connected page lets go of the cable when you switch to another window, so it no longer blocks the installer.
- 🚓 **P25 transmit fixed:** the robotic voice is gone (a faster voice encoder; louder, limited mic). P25 receive no longer clicks on a damaged frame.
- 📶 **DMR fixes:** bursts were cut short; newer 01.050 radios didn't key their amplifier on DMR; calls were sometimes muted as "Encrypted (no key)"; the radio could stop hearing a station after transmitting; a call could be cut short.
- ⌨️ Hold Back unlocks the keys from any screen; a quick SK1 press does its own action even when an SK1 hold action is set.
- ⚠️ **Known issue:** DMR from a classic DM-32 (01.049) to a newer 01.050 radio isn't heard yet; the other way works. Being worked on.

> **"Windows wouldn't open that port"?** Another program has the cable. Quit **SignalRGB** (it takes serial ports for itself) and other RGB lighting software, CHIRP, the Baofeng software and 3D printer software such as Cura, close other WaveX tabs, then unplug the cable, plug it back in and connect again.

## New in 1.1.1

- 📻 **Newer DM-32s with Baofeng firmware 01.050** (DM32.NRFB, FD6818B radio chip) are supported. WaveX finds the chip at every start and sets it up by itself, so there is one firmware for both. On these radios the squelch never closed and the signal meter read about 36 dB high; both are fixed and checked on a 01.050 radio. To go back to stock on one of them, use Baofeng's 01.050 file.
- 🔌 **Cable link:** the cable port is set up only while its line is quiet and from the radio's real clock, so the website can always reach the radio. Tools → Radio check shows the bytes heard on the cable.
- 🌐 Website: the DM-32 pages no longer stop with an error right after reading the radio, and the installer takes the voice codec from Baofeng's 01.048, 01.049 or 01.050 file.

## New in 1.1

- 🗂 **4,000 channels in 128 zones** stored on the radio. Edit, add, delete and move channels on the radio, or import CHIRP/CSV at [wavexradio.com/dm32/zones](https://wavexradio.com/dm32/zones).
- 🔎 **Find any channel** by name across every zone; **priority channel**; **scan all zones**.
- 🔁 **Any repeater offset** (±600 kHz, 1.6, 3, 5, 7.6, 12 MHz or a custom one) and **any DMR talk group** (type it in the Call app and press Group).
- ⌨️ **Programmable keys**: SK1 short press, and SK1 / SK2 / P1 / P2 held.
- 📍 **GPS track logger** with GPX export, **NOAA weather alert** (1050 Hz), **satellite pass alarm**, **sleep timer**.
- 🏷 Talker alias send, battery saver, watchdog and crash log, antenna check, VOR ident, frequency counter (experimental).

## Why

The DM-32 has a colour screen, GPS, a DMR baseband and a fast processor, and the stock firmware uses a fraction of it. WaveX is written from scratch in C for the radio's C-SKY CK803S, with its own UI, its own radio logic and its own digital modes.

## Highlights

| | |
|---|---|
| 📱 **Phone-style apps** | The WaveX look from the UV-32: home card, app grid and a dock (Call, Text, Radio, Settings). 8 themes plus Auto, brightness, dimming, your own boot picture and sound. |
| 📞 **Call app** | Private DMR calls like a phone: keypad, ringing, answer and decline, recents and redial. Call sign and name from the DMR ID database, with distance and direction. |
| 📶 **DMR** | Tier II voice, talkgroups, contacts, talker alias, roaming, emergency, call alert, radio check, Tier III trunking receive, privacy with your own keys. Answers the radio checks, call alerts and texts of Baofeng's own firmware and the other makes. |
| 🚓 **P25 and trunking** | P25 Phase 1 receive and conventional transmit; P25 trunking receive follows the control channel and its alternates, with talkgroup hold and lockout. |
| 🔀 **More digital modes** | NXDN 4800/9600 with trunking receive, Yaesu System Fusion with **WIRES-X room control**, M17 (Codec 2), D-STAR, dPMR receive, reflector linking through hotspots. |
| 📡 **Repeaters near you** | Type your ZIP code at [wavexradio.com/dm32/repeaters](https://wavexradio.com/dm32/repeaters): the repeaters around you go into the radio, and it shows the nearest by GPS with offset, tone, distance and direction. No reflash. |
| 🛰 **Satellites** | Fresh orbits from the website; the radio works out the passes to the second, points you and follows Doppler on both links. APRS through the ISS. |
| 🧰 **WaveX CPS** | Plug in the cable and open [wavexradio.com/dm32/cps](https://wavexradio.com/dm32/cps): zones and channels (import from CHIRP), repeaters, satellites, contacts and the DMR ID database, settings, Studio and live tools, all without reinstalling. The classic [My radio](https://wavexradio.com/dm32/radio) page is still there, and the [Channel Manager](https://wavexradio.com/dm32/manager) works offline. |
| 🌐 **Network on the cable** | The radio as a live web page at 10.73.0.1 over the programming cable, and rigctld on port 4532 for ham programs. Also MMDVM hotspot, KISS TNC and CAT. |
| 📍 **GPS, APRS, waypoints** | Position, grid, compass, APRS with smart beaconing, waypoints with distance and direction, Share GPS over DMR. |
| 📈 **Scope, signal graph, hunt** | Spectrum scope with waterfall, marker, S units and peak hold, needle S-meter, signal graph, fox hunt with mode detection and a list of what it found, tone finder, VOR. |
| 📻 **Analog and extras** | FM with CTCSS/DCS, roger, 1750 Hz, air band and CB receive (AM), wide receive to 1300 MHz, broadcast FM with RDS and presets, NOAA weather with SAME alerts, POCSAG and FLEX pagers, SSTV send and receive, SSDV, Morse with a CW beacon and fox. |
| 🎮 **Games** | Snake, Tetris, Flappy and Pac-Man. On a DMR radio. |

Full list: **[docs/FEATURES.md](docs/FEATURES.md)**

<div align="center">
<img src="screenshots/call.png" width="200"> <img src="screenshots/p25.png" width="200"> <img src="screenshots/repeat.png" width="200"> <img src="screenshots/wiresx.png" width="200">
</div>

## Install it in 5 minutes

You need: a DM-32 (DM-32UV), its USB programming cable (two-pin K-plug), and **Chrome or Edge on a computer** (they support Web Serial).

1. **Back up first:** run the [backup page](https://wavexradio.com/dm32/backup) once, with the radio on Baofeng's firmware.
2. Close Baofeng's CPS and CHIRP.
3. **Update mode:** radio off, cable in, then hold **PTT** and **SK1** while turning it on, until the green light shows. (Or, new in 1.2 and still beta: pick **No keys** in the installer, leave the radio off and switch it on after clicking Connect and install.)
4. Open **[the web installer](https://wavexradio.com/dm32/flash)** and click **Get the free codec** for digital voice (any Baofeng version works, 01.032 to 01.050; or pick your own Baofeng file).
5. Click **Connect and install** and choose the cable's port. About 1 to 2 minutes; the radio restarts into WaveX.

**Then make it yours:** turn the radio on normally with the cable in and open the [WaveX CPS](https://wavexradio.com/dm32/cps) for channels, repeaters, satellites, settings and Studio (or the classic [My radio](https://wavexradio.com/dm32/radio) page).

Offline: `firmware/wavex-dm32-1.6-installer.html` is the same installer as one file. Every version, each with its installer, firmware, source and SHA-256 checksums: [wavexradio.com/dm32/releases](https://wavexradio.com/dm32/releases).

**The voice codec:** WaveX does not contain Baofeng's voice codec. The installer takes it from Baofeng's own free DM-32 firmware on your computer and writes it to its own slot on the radio.

## Build from source

```sh
sh tools/build-csky-toolchain.sh     # C-SKY GCC, installs to ~/tc
make                                 # -> build/wavex-dm32.bin
python3 tools/make_flasher.py 1.6    # -> build/wavex-dm32-installer.html
make sim                             # desktop simulator
make test                            # the tests on the PC
sh wasm/build.sh                     # the browser emulator on wavexradio.com
make demo                            # the browser emulator, served on your computer
```

`src/` builds byte-for-byte into `firmware/wavex-dm32-1.6.bin`. Personal builds: `make EXTRA=-DWAVEX_MINE` adds your own channel list as a zone; make `src/mine.h` from a CHIRP .csv with `tools/gen_mine.py` (it is never part of this repository).

## Status

| | |
|---|---|
| ✅ Confirmed on a real radio | Install with the WaveX installer, receive, transmit, screen, keys and apps, repeaters and satellites sent from the website, app hiding from the builder |
| 🧪 Tested in an emulator or on the bench only (feedback welcome) | Going back to stock from WaveX, WIRES-X room control on air, the network page and rigctld with real ham programs, P25/NXDN trunking on a live system |

If you try something from the second row, please [open an issue](../../issues/new) with what happened.

## Legal and safety

- **By default, transmit is locked in the firmware** to the US amateur bands (144–148 MHz, 420–450 MHz) and GMRS. Everything else is receive-only. A build can instead be **listen only**, or, after the user accepts a disclaimer, use the radio's factory range.
- No trunked transmit, no encrypted transmit on P25/NXDN, no encryption on ham or GMRS, no 220 MHz or CB transmit, and never on 406.0-406.1 MHz (the emergency beacons' band) in any build.
- What the radio sends by itself (APRS beacons, the CW beacon and fox, ARTS, frames from the PC) waits when it has been on the air for half of the last 6 minutes, and follows your IARU region. PTT is never held back.
- You need an **amateur licence** for the ham bands and a **GMRS licence** for GMRS (US). Check your own country's rules.
- No warranty. Not affiliated with or endorsed by Baofeng. Baofeng is a trademark of its owner.

## Community and support

- **[💬 Discord](https://wavexradio.com/discord)**: live help, setups, feature ideas and release news.
- **[🗺 Roadmap](https://wavexradio.com/roadmap)**: see what's being built and vote on what comes next.
- **[☕ Ko-fi](https://ko-fi.com/wavexradio)**: WaveX is free and stays free. Tips pay for test radios and hosting.

## Contributors

Thanks to **Manuel EA7JRS** (APRS, GPS, compass, S-meter, scan, distances, reflectors; in 1.6 MESSAGES, DIGITAL, dual watch, XLX, C4FM GPS, the DG-ID for each channel, D-STAR lock and reflectors, APRS decoding, ARS, CAT and the Beep level; in 1.5 the P25 receiver, roaming, weather and SAME, satellites, scope, VOR, SSDV, the tone finder, CW beacon, fox and ARTS, APRS group watch, LED patterns, the audio settings and the transmit limits), **Jlecouffe** (SSTV, POCSAG, the computer page), **W4PFI** (YSF through hotspots), **remko janse** (the FLEX pager and FM radio presets), **Eric** (the local demo, the Apps screen and flicker-free lists) and **David Arroyo** (DMR repeater answers and tones) for their pull requests, and to everyone who tested and reported on Discord and GitHub.

## License

GPL-3.0, see [LICENSE](LICENSE). Parts: the P25 IMBE vocoder by Pavel Yazev (GPL), the MBE 2400 front end and Golay code from Radio Foundry (MIT, notices kept in the files), Codec 2 (LGPL), SSTV receive ported from PicoSSTV by Jonathan P Dawson (MIT, notice in `src/sstv.c`). D-STAR and YSF follow the JARL and Yaesu specifications, with DM32-nxdn-p25 by lyra XE1POC (GPL-3.0) and MMDVMHost as references for the frame details (D-STAR header interleave and bit orders, YSF framing; noted in `src/dstar.c` and `src/ysf.c`). The installer's no-keys way is ported from RadioFoundry's web flasher and carries its universal loader (MIT, the notice is in `tools/flasher-template.html`). Reflector lists: D-STAR from DStarGateway's DStar_Hosts.json (G4KLX) and the reflector names of PA7LIM's BlueDV host lists (DPlus, DExtra, DCS), M17 from the M17 Project's host files (reflector data by DVRef, CC BY 4.0); see `src/dstar_refl.h` and `src/m17_refl.h`. Voice frame repeat and mute follow the P25 vocoder standard (TIA-102.BABA). FLEX is written from multimon-ng's FLEX decoder (GPL). SSDV follows Philip Heron's ssdv (GPL-3.0) and RadioLib's SSDVClient (MIT); its Reed-Solomon code is Phil Karn's (KA9Q, LGPL; the notice is in `src/rs8.c`). The VOR list is from OurAirports (public domain), the SSTV transmit timings from N7CXI's mode specifications.

<div align="center">

⭐ **If WaveX is useful to you, a star helps other DM-32 owners find it.**

[💬 Join the Discord](https://wavexradio.com/discord) · [☕ Buy us a coffee](https://ko-fi.com/wavexradio)

</div>

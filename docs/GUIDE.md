# Using WaveX on the DM-32

> [!CAUTION]
> UNTESTED: Galena has never been tested on a real radio. Do not use it on a real radio. If you do, it is at your own risk: there is no warranty, and the author accepts no liability for damage, injury, license violations or legal trouble. Transmit only with a license for the band.

For WaveX 1.6 on the Baofeng DM-32. What each key does, how to switch between channels, the VFO, zones, sides A and B and the modes, DMR and the other digital modes, every app and setting, and what to do when something does not work. Every screen here is the real firmware. You can try the keys in the [emulator](https://wavexradio.com/dm32/try) first. This guide is also on the website: [wavexradio.com/dm32/guide](https://wavexradio.com/dm32/guide).

**Contents:** [New in 1.6](#new16) · [New in 1.5](#new15) · [The keys](#keys) · [The home screen](#home) · [How do I ...](#howto) · [Zones, channels and the VFO](#channels) · [Scanning](#scan) · [Sides A and B, dual watch](#ab) · [Talking](#talk) · [DMR and the digital modes](#digital) · [FM broadcast radio](#fm) · [The apps](#apps) · [Settings](#settings) · [The PC pages](#pc) · [Troubleshooting](#trouble) · [Going back to stock](#stock)

<a id="new16"></a>

## New in 1.6

Where to find what is new. The rest of this guide has the details.

- **MESSAGES** (apps, page 3): the **Inbox** (everything received as text, newest first: <kbd>OK</kbd> opens a message, <kbd>&#35;</kbd> opens it in its own app), APRS messages, the Pager and Text. A red badge counts the new ones; opening MESSAGES clears the message count on the top bar.
- **DIGITAL** (apps, page 1, where P25 was): P25 trunking, Reflectors, WIRES-X and DMR check (no longer in TOOLS).
- **DMR texts and missed calls**: a received text shows a banner with the sender, and an envelope with a count stays on the top bar until you open TEXT. A private call to your ID that you did not answer shows "Missed private call", chimes, and leaves a phone icon until you open RECENT or CALL.
- **CALL**: type an ID, then <kbd>P2</kbd>: a standard DMR private call on your DMR channel or VFO, which every make hears. <kbd>OK</kbd> is still WaveX's own ringing call on the Call freq.
- **YSF channels**: in the channel editor the TG / ID row is **DG-ID** (1-99; empty: the radio's). DIGITAL \> Reflectors shows "(channel)" while the channel's DG-ID is in use. Settings \> DMR & digital \> **Share GPS** (Off) sends your position to Yaesu radios; theirs show on the APRS list and the home screen.
- **DIGITAL \> Reflectors**: on a DMR channel through Pi-Star, XLX reflectors and modules and Link status; on D-STAR, 1,455 reflectors.
- **DIGITAL \> DMR check**: <kbd>0</kbd> opens the raw page (the last data header, packet and CSBKs), <kbd>OK</kbd> clears it.
- **CB**: <kbd>&#35;</kbd> switches AM and FM.
- **Settings**: Display & sound \> **Beep level**; Channel \> **ARS** (was Auto offset); Zones & region \> APRS \> **Custom** (<kbd>&#35;</kbd> on the row types the frequency: 144630 is 144.630 MHz).
- **Dual watch**: side B is heard with its own channel, tone, squelch and decoder, and kept 5 s after it goes quiet. PTT or any key brings side A back.
- **D-STAR**: the receiver goes quiet as soon as the other station lets go of PTT.

<a id="new15"></a>

## New in 1.5

Where to find what is new. The rest of this guide has the details.

- **DMR with other radios**: Baofeng's own firmware, Anytone, TYT, Motorola and the rest can radio-check WaveX and send it call alerts and texts. Settings \> DMR & digital \> **DMR replies** (On) lets the radio answer them (it answers only its own ID). **Text format** sets how your texts go out: Standard (as Anytone, TYT and Baofeng's own firmware), ETSI or Motorola.
- **Roaming**: Settings \> DMR & digital \> Roaming On (or Keep TG to stay on your talk group), Roam below, Roam after. Set Settings \> Keys \> SK2 key to **Roam now** to move at once.
- **SSTV send**: in the SSTV app press <kbd>&#35;</kbd>: <kbd>Up</kbd> / <kbd>Down</kbd> the mode, <kbd>&#42;</kbd> the picture, <kbd>OK</kbd> or <kbd>&#35;</kbd> sends it, then your callsign in Morse. Any key stops it. FM on the ham bands only (not 145.8-146.0 or 435-438 MHz), with your callsign set in APRS.
- **FM radio presets**: <kbd>&#35;</kbd> saves the station, <kbd>&#42;</kbd> lists them.
- **Pager**: FLEX (1600 bps) as well as POCSAG. Settings \> Display & sound \> Pager mode and Page alert.
- **WEATHER**: <kbd>P1</kbd> / <kbd>P2</kbd> go through NOAA, Alerts (SAME), APRS weather and Area (up to four 6-digit SAME county codes: with any set, only their alerts sound).
- **SAT**: sorted by the next pass. <kbd>OK</kbd> opens a satellite; <kbd>Up</kbd> / <kbd>Down</kbd> the figures, the sky and the pointing pages; <kbd>OK</kbd> tunes with Doppler on both links.
- **APRS**: <kbd>2</kbd> My beacon, <kbd>5</kbd> your group (who is in range, ping, man down, emergency). Setup (<kbd>9</kbd>) has Packet sound.
- **Street map**: the APRS app draws a vector street map loaded from a host tool. Only the offline web page or the Companion's confirmed load writes that flash area; nothing here transmits. See [docs/APRS-MAP.md](APRS-MAP.md).
- **SCOPE**: a marker, S units, peak hold and the noise floor.
- **HUNT**: keeps the six strongest signals it found: <kbd>1</kbd>-<kbd>6</kbd> listens there, <kbd>&#42;</kbd> clears the list. <kbd>0</kbd>: the attenuator.
- **TOOLS**: VOR ident lists the nearest VORs, SSDV images, Waypoints with an arrow, distance and bearing. **Morse**: <kbd>Down</kbd> opens the CW beacon, the fox and ARTS (all Off until you set them).
- **Settings**: Channel \> High power (Full or 5 W); FM \> Roger (Off, On, Long, Low, Melody), Roger level, RX gain, DTMF lead-in; DMR & digital \> Mic TX, RX AGC, RX gain; Scan & more \> Freq trim in 0.1 ppm steps; Zones & region \> Region; Display & sound \> the Outdoor theme and LED patterns. On the Time zone row, <kbd>&#35;</kbd> opens the UTC offset.
- **VOX** is not in 1.5: it is being rebuilt. dPMR, SSB and AM are receive only, and say (RX).

<a id="keys"></a>

## The keys

The numbers on the photo match the table. "Press" is a short press on the home screen. The side keys are SK1 (upper) and SK2 (lower).

<p><img src="guide/keys.jpg" width="360" alt="The DM-32 with numbered markers on its keys, knobs and side keys"></p>

*The DM-32 with WaveX: the keys and knobs, numbered as in the table.*

| Key | Press | Hold |
|---|---|---||
| 1 <kbd>PTT</kbd> | Talk while you hold it (see [Talking](#talk)). | - |
| 2 <kbd>SK1</kbd> | The mode button: from a channel to the VFO in FM, then AM, SSB, P25, DMR, NXDN, NXDN96, YSF, M17, D-STAR, dPMR, then back to the channels. | On the VFO: back to the channels. On a channel: the next ticked zone ([channel mode](#channels)). Settings \> Keys can give it another job. |
| 3 <kbd>SK2</kbd> | The broadcast FM radio. After a DMR group call on the VFO: talk back to that talk group. | Nothing, unless Settings \> Keys gives it a job. |
| 4 <kbd>OK</kbd> | The apps. | - |
| 5 <kbd>Back</kbd> | While typing: deletes a digit. | 1.5 s: lock the keys (home screen) or unlock them (any screen). PTT still works. |
| 6 <kbd>Up</kbd>  7 <kbd>Down</kbd> | The next or previous channel, or one step on the VFO. While scanning: on to the next one, that way. | - |
| 8 <kbd>P1</kbd> | Squelch down. | Nothing, unless Settings \> Keys gives it a job. |
| 9 <kbd>P2</kbd> | Squelch up. | Nothing, unless Settings \> Keys gives it a job. |
| 10 <kbd>0</kbd>-<kbd>9</kbd> | On a channel: a channel number. On the VFO: a frequency. | - |
| 11 <kbd>&#42;</kbd> | Swap sides A and B. While scanning: skip this channel. | 0.8 s: Monitor (the squelch held open) on or off. |
| 12 <kbd>&#35;</kbd> | Scan on or off. | - |
| 13 Channel knob | Turn: as <kbd>Up</kbd> and <kbd>Down</kbd> (in the FM radio it tunes 0.1 MHz). | - |
| 14 Volume knob | Turns the radio on and off, and sets the volume. | - |

While you transmit: <kbd>SK1</kbd> sends a 1750 Hz burst (repeater access), and on FM <kbd>0</kbd>-<kbd>9</kbd>, <kbd>&#42;</kbd> and <kbd>&#35;</kbd> send DTMF tones.

**Settings \> Keys** can change what a press of SK1 and SK2 does, and give SK1, SK2, P1 and P2 a job when held (0.7 s): FM radio, Flashlight, Monitor, Scan, Call app, S-meter, VFO / channel, Next zone, TX power, Key lock, Dual watch, Text app, GPS, Weather or Find channel. P1 and P2 holds work on the home screen only.

<a id="home"></a>

## The home screen

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/home_callouts.png" width="200" alt="The home screen on channel 1 of the Home zone"><br><sub>The home screen on channel 1 of the Home zone, a strong signal heard.</sub></td></tr>
</table>

The parts of the home screen, from the top left down:

1. **Clock** from the radio's battery-backed clock at power-on, then the GPS. It shows "--:--" until either has the time. Settings \> Display & sound sets 12 or 24 hours and the time zone. In CLOCK, <kbd>Up</kbd> compares the radio's clock with the GPS time and <kbd>OK</kbd> writes the GPS time to it.
2. **GPS pin**: green with a fix.
3. **Signal bars**.
4. **Battery**.
5. **Name** of the channel, or VFO. "TX" in red while you transmit.
6. **Dot**: green while a signal is heard, red while you transmit.
7. **Frequency** in MHz. A 6.25 kHz channel shows its 10 Hz digits small after the fourth decimal (446.10625).
8. **A** or **B** (red): the side in use.
9. **Channel number** (blue), or **VFO**, or **SCAN** (red) while scanning.
10. **SQ 4**: the squelch level, or **MON** while the monitor holds it open (orange).
11. **Mode**: FM, DMR, P25 and so on, each in its own colour. **DW** (teal) appears with dual watch on.
12. **S-meter**: S1 to S9, then +20, +40, +60. It turns grey when the signal is muted (see below).
13. **S reading**, or while you transmit the power and the seconds.
14. **Detail line**: FM W or FM N (wide or narrow), + or - for a repeater offset, the tone (T100.0, D023N; "tx" before it when it is only sent). In digital modes: TS and CC for DMR, NAC for P25, and so on.
15. **Second card**: the other side ("SIDE B (\* swaps)"), or in a digital mode the call: talk group, its name and who is talking.
16. **Bottom card**: GPS satellites, battery volts and percent. Short messages appear over it.

**A signal without the right tone or code.** When the receive tone or code keeps a signal muted, the meter turns grey and the detail line says "no tone" or "no code"; once a message says "Muted: signal without tone" and the tone it heard, and "Hold \* to hear it". Holding <kbd>&#42;</kbd> (Monitor) opens it.

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/home_rpt.png" width="200" alt="A repeater channel: - offset, tx T100.0."><br><sub>A repeater channel: - offset, tx T100.0.</sub></td><td align="center" valign="top" width="220"><img src="guide/home_dmr.png" width="200" alt="A DMR call: talk group, name and caller."><br><sub>A DMR call: talk group, name and caller.</sub></td><td align="center" valign="top" width="220"><img src="guide/home_muted.png" width="200" alt="A signal muted by the receive tone: no tone."><br><sub>A signal muted by the receive tone: no tone.</sub></td></tr>
<tr><td align="center" valign="top" width="220"><img src="guide/home_tx.png" width="200" alt="Transmitting: TX, power and seconds."><br><sub>Transmitting: TX, power and seconds.</sub></td></tr>
</table>

<a id="howto"></a>

## How do I ...

| To | Do this |
|---|---|
| Switch from a channel to the VFO | Press <kbd>SK1</kbd>. Keep pressing it through the modes: after dPMR it goes back to the channels. |
| Go to the next channel | <kbd>Up</kbd> or <kbd>Down</kbd>, or turn the channel knob. |
| Go to another zone | OK, ZONES, pick the zone, <kbd>OK</kbd>, then <kbd>OK</kbd> on a channel. In a channel list <kbd>P1</kbd> / <kbd>P2</kbd> change zone. |
| Swap sides A and B | Press <kbd>&#42;</kbd>. |
| Change the mode | On the VFO, press <kbd>SK1</kbd> until the mode pill shows it, or Settings \> Channel \> Mode. A channel brings its own mode. |
| Type a frequency | On the VFO, type up to seven digits: <kbd>1</kbd><kbd>4</kbd><kbd>6</kbd><kbd>5</kbd><kbd>2</kbd> then <kbd>&#35;</kbd> is 146.5200 MHz. |
| Type a channel number | On a channel, type the number; it goes when it cannot get longer, or press <kbd>&#35;</kbd>. <kbd>&#42;</kbd> turns it into a frequency. |
| Scan and skip | <kbd>&#35;</kbd> starts and stops. While scanning, <kbd>&#42;</kbd> skips a channel until power-off; <kbd>&#42;</kbd> again within 3 s leaves it out for good. |
| Change the squelch | <kbd>P1</kbd> lower, <kbd>P2</kbd> higher. |
| Monitor | Hold <kbd>&#42;</kbd> for 0.8 s. Again to stop. |
| Lock the keys | Hold <kbd>Back</kbd> for 1.5 s. Again to unlock. |
| Change transmit power | Settings \> Channel \> TX power, or a key set to TX power in Settings \> Keys. |
| Listen to FM broadcast radio | Press <kbd>SK2</kbd>. |
| Open the apps | <kbd>OK</kbd>. |
| Open Settings | <kbd>OK</kbd>, then SETUP (the gear in the bottom row). |
| Turn dual watch on or off | The DUAL app, <kbd>OK</kbd>. |
| Go back to the channels from the VFO | Hold <kbd>SK1</kbd>. |
| Step through several zones as one | Tick them with <kbd>0</kbd> in ZONES (channel mode, below). |
| Set a repeater offset and tones | Settings \> Channel \> Offset (or ARS, the automatic repeater shift); Settings \> FM \> CTCSS or DCS. These set the VFO; a channel keeps its own. |
| Save a VFO frequency as a channel | TOOLS \> Save VFO: it goes into Memories. Or in one of your zones, <kbd>5</kbd> adds what the radio is on. |

<a id="channels"></a>

## Zones, channels and the VFO

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/zones.png" width="200" alt="ZONES: WaveX, Home, Repeaters, DMR, Listening."><br><sub>ZONES: WaveX, Home, Repeaters, DMR, Listening.</sub></td><td align="center" valign="top" width="220"><img src="guide/chlist.png" width="200" alt="A channel list (your own zone, Home)."><br><sub>A channel list (your own zone, Home).</sub></td></tr>
</table>

**Zones.** The ZONES app lists them: WaveX's own zone (40 channels; Settings \> Zones & region can hide it), Memories and Repeaters (when they hold channels), your own zones, and the zones the previous firmware left on the radio (marked "old", read only; Settings can hide them too).

| In the zone list | What it does |
|---|---|
| <kbd>OK</kbd> | Open the zone's channels. |
| <kbd>&#35;</kbd> | A new zone of your own. |
| <kbd>&#42;</kbd> twice | Delete one of your zones. |
| <kbd>7</kbd> | Rename one of your zones (digits type letters, <kbd>&#35;</kbd> deletes, <kbd>OK</kbd> saves). |
| <kbd>5</kbd> | On an old zone: copy it into a zone of your own that you can edit. |
| <kbd>0</kbd> | Tick or untick the zone for channel mode (below). |

<kbd>&#42;</kbd> on a zone that cannot be deleted says why, for example "Built in. Settings can hide it".

### Channel mode: several zones as one

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/zones_ch.png" width="200" alt="Repeaters and DMR ticked: Up / Down go through both."><br><sub>Repeaters and DMR ticked: Up / Down go through both.</sub></td></tr>
</table>

Tick the zones you use with <kbd>0</kbd> in the zone list: a box at the left of each zone shows it. On the home screen, <kbd>Up</kbd> / <kbd>Down</kbd> and the knob then go on from the last channel of one ticked zone into the first channel of the next, and a "CH" message names the zone you are in. Scan \> My zones scans the ticked zones. A tick stays with the zone.

- Hold <kbd>SK1</kbd> on the VFO: straight back to the channels, from any mode.
- Hold <kbd>SK1</kbd> on a channel: the first channel of the next ticked zone (with two or more ticked).
- A quick press of <kbd>SK1</kbd> still steps through the modes as before.

| In a channel list | What it does |
|---|---|
| <kbd>OK</kbd> | Listen to that channel. |
| <kbd>P1</kbd> <kbd>P2</kbd> | The previous or next zone. |
| <kbd>3</kbd> <kbd>9</kbd> | A page up or down. |
| <kbd>1</kbd> | Find a channel by name, in every zone. |
| <kbd>7</kbd> | The priority channel (on or off). It is used when Settings \> Scan & more \> Priority ch. is On. |
| <kbd>4</kbd> | Leave the channel out of scans, or put it back ("skip" shows on the row). |
| <kbd>&#35;</kbd> | Your zones: edit the channel. Memories: rename it. |
| <kbd>5</kbd> | Your zones: add a channel after this one, from what the radio is on now. |
| <kbd>&#42;</kbd> | Your zones: delete (press twice). Memories: delete. |
| <kbd>2</kbd> <kbd>8</kbd> | Your zones: move the channel up or down. |
| <kbd>0</kbd> | Share the channel over DMR to the talk group you are on (in DMR). <kbd>8</kbd> in Memories saves a channel someone shared. |

### The channel editor

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/ched.png" width="200" alt="Editing a channel."><br><sub>Editing a channel.</sub></td><td align="center" valign="top" width="220"><img src="guide/ched2.png" width="200" alt="Further down: mode, width, tones."><br><sub>Further down: mode, width, tones.</sub></td></tr>
</table>

Rows: Name, Receive, Transmit (<kbd>&#35;</kbd> makes it receive only), Mode (FM, AM (RX), SSB (RX), DMR, NXDN, P25, NXDN96, dPMR, YSF, M17, D-STAR), Width, RX tone, TX tone, Talk group, Color code, Timeslot, Call (Group or Private), RX list, Squelch, Power, Scan (Yes or Skip).

- <kbd>Up</kbd> / <kbd>Down</kbd>: the row. <kbd>OK</kbd>, <kbd>P1</kbd>, <kbd>P2</kbd>: change it. Digits type; <kbd>&#42;</kbd> is the decimal point in a frequency.
- <kbd>Back</kbd>: save and leave. <kbd>&#42;</kbd> (when not typing a frequency): cancel.

A channel can have its own squelch and power; they win over the home screen's. Pressing <kbd>P1</kbd> / <kbd>P2</kbd> on such a channel says "This channel has its own squelch".

### Finding a channel

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/find.png" width="200" alt="Find: N O A A typed, the NOAA channels found."><br><sub>Find: N O A A typed, the NOAA channels found.</sub></td></tr>
</table>

<kbd>1</kbd> in a channel list (or TOOLS \> Find channel). Type part of a name, letters as on a phone keypad; every zone is searched. <kbd>OK</kbd> listens, <kbd>Up</kbd> / <kbd>Down</kbd> pick, <kbd>Back</kbd> deletes a letter.

### The VFO

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/home_vfo.png" width="200" alt="The VFO (SK1 from a channel)."><br><sub>The VFO (SK1 from a channel).</sub></td><td align="center" valign="top" width="220"><img src="guide/home_type.png" width="200" alt="Typing a frequency."><br><sub>Typing a frequency.</sub></td><td align="center" valign="top" width="220"><img src="guide/home_chtype.png" width="200" alt="Typing a channel number: OK goes, * makes it MHz."><br><sub>Typing a channel number: OK goes, * makes it MHz.</sub></td></tr>
</table>

<kbd>SK1</kbd> on a channel opens the VFO in FM on the same frequency. Type up to seven digits (<kbd>1</kbd><kbd>4</kbd><kbd>6</kbd><kbd>5</kbd><kbd>2</kbd><kbd>0</kbd><kbd>0</kbd> is 146.5200 MHz); <kbd>&#35;</kbd> or <kbd>OK</kbd> ends it early, <kbd>Back</kbd> deletes. A frequency out of range says "Out of range".

**New in 1.3**: a frequency typed on the VFO, one taken from an app (Recent, Scope, Hunt, CB, Freq counter, SSTV) and the VFO opened from a channel start without the last offset, tone or code. A message says what was turned off, for example "Offset and tone turned off". <kbd>Up</kbd> and <kbd>Down</kbd> keep what you set afterwards. Settings \> Channel \> ARS (automatic repeater shift) sets the usual repeater split for a typed frequency, by the band plan of your region (Settings \> Zones & region \> Region): Region 1, the IARU plan (145.600-145.7875 MHz: -600 kHz; 438.650-439.425 MHz: -7.6 MHz; 430.025-430.375 MHz: +1.6 MHz); Region 2, the US plan (2 m: 600 kHz; 442-445 MHz: +5 MHz; 447-450 MHz: -5 MHz); Region 3, only 146.61-147.4 MHz. It follows the VFO as you move it with Up / Down, and takes the offset off again outside the repeater range when it put it (one set by hand stays).

Settings \> Scan & more \> Wide receive lets the VFO receive up to 1300 MHz (receive only); then <kbd>&#42;</kbd> while typing allows four MHz digits.

### Channels from the PC

The [zone editor](https://wavexradio.com/dm32/zones) makes zones and channels, imports CHIRP and CSV files and receive talk group lists, and writes them over the cable. The repeaters near you come from the [Repeaters](https://wavexradio.com/dm32/repeaters) page and show as the Repeaters zone.

<a id="scan"></a>

## Scanning

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/home_scan.png" width="200" alt="Scanning: the SCAN pill."><br><sub>Scanning: the SCAN pill.</sub></td><td align="center" valign="top" width="220"><img src="guide/chlist_skip.png" width="200" alt="A channel left out of scans: skip."><br><sub>A channel left out of scans: skip.</sub></td></tr>
</table>

<kbd>&#35;</kbd> on the home screen starts and stops the scan (or the SCAN app, <kbd>OK</kbd>). It stops on a signal. Tap <kbd>Back</kbd> on the home screen to stop scanning and stay on the current channel. If you are entering a frequency or channel number, <kbd>Back</kbd> deletes a digit.

- <kbd>Up</kbd> / <kbd>Down</kbd>: on to the next one, that way.
- <kbd>&#42;</kbd>: skip this channel until the radio is turned off ("Skipped. \* again: for good"); <kbd>&#42;</kbd> again within 3 s leaves it out for good.
- <kbd>4</kbd> in a channel list leaves a channel out, or puts it back.
- Settings \> Scan & more: **Resume** (Carrier, 5 s, Stop), **Scan** (This zone, My zones, All zones), **Priority ch.**, **Scan at start**.

<a id="ab"></a>

## Sides A and B, dual watch

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/home_sideb.png" width="200" alt="Side B in use."><br><sub>Side B in use.</sub></td><td align="center" valign="top" width="220"><img src="guide/dual.png" width="200" alt="The DUAL app."><br><sub>The DUAL app.</sub></td><td align="center" valign="top" width="220"><img src="guide/home_dual.png" width="200" alt="Dual watch on."><br><sub>Dual watch on.</sub></td></tr>
</table>

The red **A** or **B** shows the side in use. Each side keeps its own channel or VFO frequency and mode. <kbd>&#42;</kbd> swaps them; the second card shows the other side.

**Dual watch** (the DUAL app, <kbd>OK</kbd>) listens to the other side too and switches to it when it hears something. In the app <kbd>Up</kbd> / <kbd>Down</kbd> pick the other side's channel and <kbd>P1</kbd> / <kbd>P2</kbd> its zone. PTT talks on side A, and dual watch carries on when you let go. It stays on after the radio is turned off and on.

<a id="talk"></a>

## Talking

Hold <kbd>PTT</kbd> and talk; let go to listen. The name turns to "TX" in red, with the power and the seconds.

**Where it transmits** (the standard install): FM, DMR, P25 (conventional), NXDN, YSF, M17 and D-STAR on the 2 m (144-148 MHz) and 70 cm (420-450 MHz) ham bands. Galena has no GMRS: the GMRS and FRS frequencies never transmit, in any install. CB, the air band, AM, SSB and dPMR are receive only. It never transmits on a trunked system, and it never transmits encrypted: Galena has no encryption.

> You need an amateur licence for the ham bands.

- **Power**: Settings \> Channel \> TX power (Low, Mid, High); a channel can have its own.
- **Time limit**: Settings \> Channel \> TX limit (Off, 30 s to 5 min). When it runs out: "Transmit timeout". Settings \> Lock & power \> PTT latch (one press talks, the next stops) works only with a TX limit set.
- **Repeater offset**: Settings \> Channel \> Offset (+600k, -600k, +5M ... or Custom, typed in kHz), or ARS (automatic repeater shift).
- **CTCSS / DCS**: Settings \> FM \> CTCSS or DCS, each a page with Receive and Transmit. <kbd>&#35;</kbd> turns a row off. These set the VFO; a channel keeps its own.
- **1750 Hz**: press <kbd>SK1</kbd> while transmitting.
- **DTMF**: on FM, <kbd>0</kbd>-<kbd>9</kbd>, <kbd>&#42;</kbd> and <kbd>&#35;</kbd> while transmitting; or TOOLS \> DTMF dialer.
- **Busy lock** and **High power** (Full, or 5 W for the High setting) are in Settings \> Channel; **Roger** (Off, On, Long, Low, Melody), **Roger level**, **Mic TX**, **MDC ID** and the **DTMF lead-in** in Settings \> FM. There is no VOX in 1.6: it is being rebuilt.

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/set_ctcss.png" width="200" alt="Settings &gt; FM &gt; CTCSS: Transmit 100.0."><br><sub>Settings &gt; FM &gt; CTCSS: Transmit 100.0.</sub></td></tr>
</table>

### When the radio will not transmit

It shows why, as a message:

| Message | Why |
|---|---|
| No transmitter below 136 MHz / No transmitter on this frequency | The radio transmits on 136-174 and 400-470 MHz only (CB is receive only). |
| Not in this install's TX bands | Outside the bands this install transmits on. |
| Marine VHF: receive only | Marine channels are receive only. |
| 406.0-406.1 MHz: distress beacons | Never transmitted. |
| TX synthesizer did not lock | Try again; Radio check counts it. |
| Receive-only channel | The channel has no transmit frequency. |
| AM is receive only / SSB is receive only / dPMR: receive only | That mode does not transmit. |
| Channel busy | Busy lock is on and a signal is there. |
| Listen-only install | This install was made listen only. |
| Set your DMR ID (Contacts) | DMR needs your ID: CONTACTS \> My DMR ID. |
| Set your radio ID (Contacts) | P25 needs your radio ID. |
| Set your callsign (APRS app) | YSF, M17, D-STAR and APRS send your call sign: set it in APRS. |
| No AMBE voice in this build | DMR, NXDN, YSF and D-STAR voice needs code that Galena leaves out ([why](#digital)). P25, M17 and FM transmit. |
| Talking on a trunked system needs registration | P25 trunking is on: it is receive only. |
| Transmit timeout | The TX limit ran out. |
| Radio chip not locked | The radio part did not start right: turn the radio off and on. |

<a id="digital"></a>

## DMR and the digital modes

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/home_dmr.png" width="200" alt="DMR: a call on TG 91, shown but silent."><br><sub>DMR: a call on TG 91, shown but silent.</sub></td><td align="center" valign="top" width="220"><img src="guide/contacts.png" width="200" alt="CONTACTS: your IDs, then the talk groups."><br><sub>CONTACTS: your IDs, then the talk groups.</sub></td></tr>
</table>

Pick a mode with <kbd>SK1</kbd> on the VFO, in Settings \> Channel \> Mode, or on a channel in the zone editor. 

**No AMBE voice.** DMR, NXDN, YSF DN, dPMR and D-STAR carry their voice in AMBE, and a US patent on it (US 8,359,197) is listed as running until May 2028. Galena leaves the AMBE code out until then. In these modes:

- calls, IDs, call signs, texts, positions and data work;
- received voice is silent, and the call's card says "(silent)";
- PTT is refused with "No AMBE voice in this build", and so are reflector commands that key up a voice call on DMR, NXDN and D-STAR. WIRES-X commands on YSF are data and still go out.

P25, M17, FM and the receive-only YSF VW mode have voice. Where the rest of this guide says that a call plays or that you can talk in one of the AMBE modes, it describes WaveX with that code.

**Side load a codec.** If you already have a voice codec module, the Companion app or the offline web page can load it into the radio's codec slot. The radio checks it at start-up; Settings > DMR & digital > Voice codec shows its name and status and can turn it off until restart. The same page has a **Voice tables** line: Galena ships no TETRA voice tables, and the web page or app can load your own legally obtained ones, which a clear TETRA call then plays while an encrypted call stays silent. Use this to side load a legally obtained or licensed codec. The module format is [docs/CODEC-MODULE.md](CODEC-MODULE.md).

### DMR

- **Your DMR ID**: CONTACTS \> My DMR ID (type it, <kbd>OK</kbd>), or the [WaveX CPS](https://wavexradio.com/dm32/cps). Your call sign goes in APRS.
- **Color code, timeslot, talk group**: Settings \> DMR & digital (Talkgroup: 91, 93, 3100 ... or Custom), or the channel.
- Every DMR call on the channel's color code and timeslot plays, whatever the talk group; a channel's RX list narrows that down.
- **Talk groups**: CONTACTS lists them; <kbd>OK</kbd> on one calls it on the DMR channel you're on (until you pick another channel), or on the VFO in DMR from anywhere else. After a group call on the VFO, <kbd>SK2</kbd> talks back to that talk group.
- **Talk group names** show on the home screen: your own names first (from the zone editor), then the built-in ones. Caller names need the DMR ID database from the [WaveX CPS](https://wavexradio.com/dm32/cps) (or the classic [My radio](https://wavexradio.com/dm32/radio) page).
- **Private calls**: the CALL app, like a phone.
- **Texts**: the TEXT app sends DMR texts while the radio is in DMR.
- **Talker alias and position**: a call that carries the sender's talker alias (any of the four ETSI formats: 7-bit, ISO 8-bit, UTF-8, UTF-16) shows it in place of an ID with no name in the database, and a GPS Info in the call adds the sender's distance and direction once your radio has its own GPS fix. Characters outside plain ASCII show as `?`. Receive and display only.
- **Other makes**: radio checks, call alerts and texts from Baofeng's own firmware, Anytone, TYT and Motorola are answered while Settings \> DMR & digital \> **DMR replies** is On (only for this radio's ID). **Text format** sets how your texts go out: Standard (Anytone, TYT, Baofeng), ETSI or Motorola. Texts between WaveX radios work whatever it is set to.
- **Roaming**: Settings \> DMR & digital \> Roaming On, or Keep TG; Roam below and Roam after say when it looks for a stronger repeater. SK2 key = Roam now moves at once.
- **Tier III trunking** (receive): tune the control channel in DMR, then Settings \> DMR & digital \> Trunking = All calls or My group.

### P25

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/home_p25.png" width="200" alt="A P25 call: NAC 293, TG 100."><br><sub>A P25 call: NAC 293, TG 100.</sub></td><td align="center" valign="top" width="220"><img src="guide/p25live.png" width="200" alt="The P25 app."><br><sub>The P25 app.</sub></td></tr>
</table>

Conventional P25 (Phase 1) receives and transmits on the ham bands; set your radio ID in CONTACTS first. The P25 app (DIGITAL \> P25 trunking) shows calls and can follow trunked systems (receive only).

- <kbd>OK</kbd>: P25 on or off. <kbd>&#42;</kbd>: the talk group you send to. <kbd>&#35;</kbd>: the NAC.
- <kbd>0</kbd>: trunking on or off. <kbd>1</kbd>: filter (every talk group, yours first, or yours only). <kbd>2</kbd> / <kbd>3</kbd>: add this control channel to the systems / clear the list.
- To watch one P25 control channel, stop scanning and turn off call following. Tune the channel and press <kbd>6</kbd> in the P25 app. **Monitor only** keeps the receiver on that frequency while the block and call counts update. If the signal drops, the radio waits there for it to return. Press <kbd>6</kbd> again to stop monitoring. Press <kbd>0</kbd> after that to follow calls.
- In a trunk call: <kbd>4</kbd> skips that talk group, <kbd>5</kbd> holds it.
- Encrypted calls are muted, and the scan passes them.

### NXDN, YSF, M17, D-STAR, dPMR

- **NXDN** and **NXDN96**: your ID, talk group and RAN in CONTACTS (My NXDN ID, NXDN talk group, NXDN RAN).
- **YSF**: sends your call sign. A YSF channel can carry its own DG-ID (1-99, the channel editor's DG-ID row). DIGITAL \> WIRES-X connects to a room on a YSF channel.
- **M17** and **D-STAR**: send your call sign (set it in APRS).
- **dPMR**: receive only; it shows the caller's ID and the called ID.
- All of them transmit only on the 2 m and 70 cm ham bands.

<a id="fm"></a>

## FM broadcast radio

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/fm.png" width="200" alt="The FM radio."><br><sub>The FM radio.</sub></td></tr>
</table>

<kbd>SK2</kbd> on the home screen (or the FM app). It pauses while you transmit.

- <kbd>Up</kbd> / <kbd>Down</kbd>: seek the next station.
- <kbd>P1</kbd> / <kbd>P2</kbd> or the channel knob: 0.1 MHz.
- Digits: <kbd>1</kbd><kbd>0</kbd><kbd>1</kbd><kbd>1</kbd> or <kbd>9</kbd><kbd>9</kbd><kbd>9</kbd> types 101.1 or 99.9; <kbd>&#35;</kbd> or <kbd>OK</kbd> goes there; <kbd>&#42;</kbd> deletes a digit.
- <kbd>OK</kbd>: on or off. <kbd>SK2</kbd>: stop, back to the radio.
- <kbd>&#35;</kbd>: save the station as a preset (up to 10). <kbd>&#42;</kbd>: the presets (<kbd>Up</kbd> / <kbd>Down</kbd> pick, <kbd>OK</kbd> or a digit tunes, <kbd>&#42;</kbd> deletes, <kbd>Back</kbd> closes).

The app also reads what the station sends with RDS (RBDS in the US): its name and
radio text, the programme type (the US or European names), PI code, and TP or TA
when it carries traffic. RT+ shows the artist and title as their own line. With no
GPS time, an RDS clock time sets the radio's clock; CLOCK then says "From FM radio
(RDS)". A traffic announcement is announced once, and another network's traffic by
name and frequency. If the signal has been weak for four seconds, the radio tries
each of the station's alternative frequencies in turn and stays on the strongest
when it is clearly better and confirms the same PI there; otherwise it returns.
It does not try again for twenty seconds, and a manual tune cancels it.

<a id="apps"></a>

## The apps

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/apps1.png" width="200" alt="Apps, page 1."><br><sub>Apps, page 1.</sub></td><td align="center" valign="top" width="220"><img src="guide/apps2.png" width="200" alt="Apps, page 2."><br><sub>Apps, page 2.</sub></td><td align="center" valign="top" width="220"><img src="guide/apps3.png" width="200" alt="Apps, page 3."><br><sub>Apps, page 3.</sub></td></tr>
</table>

<kbd>OK</kbd> on the home screen. Three pages of nine tiles and a row of four at the bottom: CALL, TEXT, RADIO (home) and SETUP (Settings).

- <kbd>1</kbd>-<kbd>9</kbd>: open that tile. <kbd>0</kbd>: the next page.
- <kbd>P1</kbd> / <kbd>P2</kbd>: left and right. <kbd>Up</kbd> / <kbd>Down</kbd>: rows. <kbd>OK</kbd> opens. <kbd>Back</kbd>: home.
- Page 1: DIGITAL, SCOPE, SCAN, CONTACTS, ZONES, CHANNELS, RECENT, APRS, SAT.
- Page 2: WEATHER, REPEAT, FM, PAGER, DUAL, CLOCK, SIGNALS, HUNT, GAMES.
- Page 3: TOOLS, GPS, CB, SSTV, MESSAGES.

<kbd>Back</kbd> leaves an app.

### DIGITAL

The digital voice apps in one place: **P25 trunking** (the P25 app), **Reflectors** (rooms through a hotspot or repeater with Pi-Star: M17, D-STAR, YSF and DMR, with XLX and Link status on DMR), **WIRES-X** and **DMR check** (<kbd>0</kbd>: the raw page; <kbd>OK</kbd> clears it). <kbd>Back</kbd> from any of them returns here.

### SCOPE

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/scope.png" width="200" alt="SCOPE around 146.520."><br><sub>SCOPE around 146.520.</sub></td></tr>
</table>

The band around the frequency, as bars and a waterfall, with a scale, the level in S units, a peak hold and the noise floor.

- <kbd>Up</kbd> / <kbd>Down</kbd>: move.
- <kbd>1</kbd> / <kbd>3</kbd>: narrower or wider. <kbd>5</kbd>: centre on the marker.
- <kbd>&#42;</kbd> / <kbd>&#35;</kbd>: move the marker. <kbd>P1</kbd> / <kbd>P2</kbd>: the next signal.
- <kbd>0</kbd>: pause. <kbd>OK</kbd>: listen at the marker.

### SCAN, ZONES, CHANNELS

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/scan_app.png" width="200" alt="The SCAN app."><br><sub>The SCAN app.</sub></td></tr>
</table>

SCAN: <kbd>OK</kbd> starts or stops, <kbd>Up</kbd> / <kbd>Down</kbd> the next. ZONES and CHANNELS: see [Zones, channels and the VFO](#channels).

### CONTACTS

Rows: My DMR ID, My NXDN ID, NXDN talk group, NXDN RAN, My MDC ID, Emergency calls, then the talk groups. <kbd>OK</kbd> on an ID row types it; <kbd>OK</kbd> on a talk group calls it on the DMR channel you're on, or on the VFO in DMR.

### RECENT

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/recent.png" width="200" alt="RECENT."><br><sub>RECENT.</sub></td></tr>
</table>

Every signal heard, newest first. <kbd>OK</kbd>: go to that frequency. <kbd>&#35;</kbd>: call that ID.

### APRS

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/aprs.png" width="200" alt="APRS: stations heard (made-up examples)."><br><sub>APRS: stations heard (made-up examples).</sub></td><td align="center" valign="top" width="220"><img src="guide/aprs_map.png" width="200" alt="The map (0)."><br><sub>The map (0).</sub></td><td align="center" valign="top" width="220"><img src="guide/aprs_card.png" width="200" alt="A station&#x27;s card."><br><sub>A station&#x27;s card.</sub></td></tr>
</table>

Stations heard with their distance, and your own beacons. It transmits on the APRS frequency of Settings \> Zones & region \> APRS.

- <kbd>OK</kbd>: the station's card. <kbd>1</kbd>: messages. <kbd>2</kbd>: My beacon. <kbd>5</kbd>: your group. <kbd>0</kbd>: the map. <kbd>9</kbd>: setup (Packet sound Off keeps packets off the speaker).
- The map uses the shorter distance east or west across the date line for station placement and automatic range.
- <kbd>P2</kbd>: send a beacon now. <kbd>&#42;</kbd>: your call sign. <kbd>&#35;</kbd>: how often it beacons.

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/aprs_msg.png" width="200" alt="APRS messages."><br><sub>APRS messages.</sub></td><td align="center" valign="top" width="220"><img src="guide/aprs_setup.png" width="200" alt="APRS setup."><br><sub>APRS setup.</sub></td></tr>
</table>

### SAT

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/sat.png" width="200" alt="The next passes."><br><sub>The next passes.</sub></td><td align="center" valign="top" width="220"><img src="guide/sat_pass.png" width="200" alt="A pass: pointing and tuning."><br><sub>A pass: pointing and tuning.</sub></td></tr>
</table>

The satellites sorted by the next pass, with a countdown. Orbits come from the [Satellites](https://wavexradio.com/dm32/satellites) page.

- <kbd>OK</kbd>: the satellite: the pass to the second, then <kbd>Up</kbd> / <kbd>Down</kbd> for the sky and the pointing pages.
- <kbd>OK</kbd> again: tune the radio, with Doppler correction on both links. <kbd>&#42;</kbd> / <kbd>&#35;</kbd>: trim. <kbd>0</kbd>: the 74.4 Hz tone that arms SO-50.

### WEATHER

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/weather.png" width="200" alt="WEATHER: the NOAA channels, strongest first."><br><sub>WEATHER: the NOAA channels, strongest first.</sub></td></tr>
</table>

Four pages, <kbd>P1</kbd> / <kbd>P2</kbd>: NOAA (the seven channels with their signal; <kbd>OK</kbd> listens), Alerts (the SAME alerts heard, newest first), APRS (weather stations heard, nearest first) and Area (up to four 6-digit SAME county codes: with any set, only alerts for them sound). Settings \> Scan & more \> Weather alert listens for the alert tone.

### REPEAT

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/repeat.png" width="200" alt="REPEAT before a list is loaded."><br><sub>REPEAT before a list is loaded.</sub></td></tr>
</table>

The repeaters nearest you by GPS. Load them from [Repeaters](https://wavexradio.com/dm32/repeaters); until then "No repeaters yet". <kbd>OK</kbd> listens with the offset and tone set.

### PAGER

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/pager.png" width="200" alt="PAGER."><br><sub>PAGER.</sub></td></tr>
</table>

POCSAG and FLEX pages (Settings \> Display & sound \> Pager mode, Page alert). <kbd>P1</kbd> / <kbd>P2</kbd>: the pager channel. <kbd>OK</kbd>: read. Your channel comes back when you leave.

### DUAL

Dual watch: see [Sides A and B](#ab).

### CLOCK

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/clock.png" width="200" alt="CLOCK."><br><sub>CLOCK.</sub></td></tr>
</table>

The time and date from the GPS, and a stopwatch. The radio has no clock battery: after a power-off the time comes back from the GPS or APRS, or type it (<kbd>Down</kbd>). <kbd>OK</kbd>: start or stop. <kbd>&#42;</kbd>: reset. <kbd>&#35;</kbd>: the timer (digits set its minutes, <kbd>OK</kbd> starts).

### SIGNALS

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/signals.png" width="200" alt="SIGNALS."><br><sub>SIGNALS.</sub></td></tr>
</table>

What the FM decoders heard: DTMF, MDC-1200 and Morse. Turn on Settings \> DMR & digital \> Decoders first. Press <kbd>&#42;</kbd> to clear the history. The first new MDC-1200 burst after clearing updates Home on its next refresh. Home shows the last MDC-1200 unit ID it heard on its bottom status line while Settings \> DMR & digital \> Decoders is on, the screen is on FM receive and nothing is being typed, shown as a message or transmitted. Home shows a matching local name if it fits. Otherwise it tries the four hex digits, then omits the suffix if the line is still too wide. Signals keeps the numeric ID and operation and shows the name beside the heading when it fits.

The PC page has four optional MDC name rows in the ID database section. Each row pairs a unique hexadecimal unit from `0001` through `FFFF` with a label of up to seven printable ASCII characters. A DMR contact with the same number is independent. The names live in the database header, outside the settings file.

**Writing the ID database replaces both lists.** An upload with only MDC names removes DMR contacts. Leaving all four rows empty, using an older uploader, or clearing the database removes MDC names. Keep the original contact files and a separate copy of the names. Older firmware ignores the names. This feature has only been tested in simulation.

### HUNT

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/hunt.png" width="200" alt="HUNT, waiting."><br><sub>HUNT, waiting.</sub></td></tr>
</table>

Finds a nearby transmitter: it sweeps VHF and UHF and shows the strongest. <kbd>OK</kbd>: listen there; the radio then finds the signal's mode (DMR, P25, NXDN, YSF, M17 or D-STAR) from frames it can decode, or stays on FM. <kbd>&#35;</kbd>: fox mode (one frequency, strength only). It keeps the six strongest signals it found: <kbd>1</kbd>-<kbd>6</kbd> listens there, <kbd>&#42;</kbd> clears the list. <kbd>0</kbd>: the attenuator, for a transmitter close by.

### GAMES

A few small games.

### TOOLS

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/tools.png" width="200" alt="TOOLS, the top of the list."><br><sub>TOOLS, the top of the list.</sub></td><td align="center" valign="top" width="220"><img src="guide/tools2.png" width="200" alt="Further down."><br><sub>Further down.</sub></td><td align="center" valign="top" width="220"><img src="guide/tools3.png" width="200" alt="The end of the list."><br><sub>The end of the list.</sub></td></tr>
</table>

- **Signal graph**: dBm on this frequency over the last 20 s, even with the squelch shut. <kbd>OK</kbd>: auto or fixed scale.
- **Tone scan**: which CTCSS tone a station sends (it must be talking). <kbd>OK</kbd> keeps it.
- **Reverse**, **Talkaround**: <kbd>OK</kbd> turns them on or off on a repeater channel ("No repeater split here" otherwise).
- **Morse**: type a message; <kbd>OK</kbd> plays it here, <kbd>&#35;</kbd> sends it on the air (FM). <kbd>Down</kbd>: the CW beacon, the fox and ARTS (all Off until you set them).
- **S-meter**: a needle. <kbd>OK</kbd>: reset the peak. <kbd>&#35;</kbd>: antenna check (save antenna A, then swap).
- **Waypoints**: three places, with an arrow, distance and bearing. <kbd>1</kbd>-<kbd>3</kbd> pick, <kbd>OK</kbd> saves here, <kbd>&#35;</kbd> GO TO, <kbd>&#42;</kbd> deletes.
- **SSDV images**: pictures sent in FSK (as the APRS LoRa+ tracker sends them), drawn as they come; the last one is kept.
- **DTMF dialer**: type digits, <kbd>OK</kbd> sends them on the air (FM).
- **Network**: the radio on your computer's network over the cable ([Network](https://wavexradio.com/dm32/network)).
- **GPS track**: the track as a GPX file over the cable (Settings \> Scan & more \> GPS track sets how often).
- **Freq counter** (experimental): finds a strong transmitter nearby; <kbd>OK</kbd> tunes to it.
- **VOR ident**: the VORs nearest you with distance and bearing; <kbd>OK</kbd> tunes one and checks its Morse identifier, with your radial worked out from the GPS; <kbd>&#35;</kbd> sends the compass there. Without a GPS position: tune a VOR (108-118 MHz) and its identifier shows.
- **Find channel**, **Reference** (phonetic alphabet, Q codes, band plans, tones), **Flashlight** (any key ends it).
- **Save VFO**: the VFO frequency into Memories ("In Memories as ch N").
- **Clone to radio**: this radio's settings and channels to another WaveX DM-32 over a radio-to-radio cable.
- **Key test**: every key drawn as a tile; press one and it turns green, then blue once it has worked. No key transmits, and the side keys and their holds do nothing. Back three times leaves.
- **Radio check**: what the radio's chips report, for a bug report. WIRES-X, Reflectors and DMR check are in DIGITAL. **DMR check**: what the DMR modem received and sent, for a DMR bug report (a photo of it tells a lot). **About WaveX**.

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/graph.png" width="200" alt="Signal graph."><br><sub>Signal graph.</sub></td><td align="center" valign="top" width="220"><img src="guide/tonescan.png" width="200" alt="Tone scan."><br><sub>Tone scan.</sub></td><td align="center" valign="top" width="220"><img src="guide/smeter.png" width="200" alt="S-meter."><br><sub>S-meter.</sub></td></tr>
<tr><td align="center" valign="top" width="220"><img src="guide/waypt.png" width="200" alt="Waypoints."><br><sub>Waypoints.</sub></td><td align="center" valign="top" width="220"><img src="guide/dtmf.png" width="200" alt="DTMF dialer."><br><sub>DTMF dialer.</sub></td><td align="center" valign="top" width="220"><img src="guide/morse.png" width="200" alt="Morse."><br><sub>Morse.</sub></td></tr>
<tr><td align="center" valign="top" width="220"><img src="guide/ref.png" width="200" alt="Reference."><br><sub>Reference.</sub></td></tr>
</table>

### GPS

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/gps.png" width="200" alt="GPS: the simulator&#x27;s made-up fix."><br><sub>GPS: the simulator&#x27;s made-up fix.</sub></td><td align="center" valign="top" width="220"><img src="guide/compass.png" width="200" alt="The compass while moving."><br><sub>The compass while moving.</sub></td></tr>
</table>

Satellites, signals, position, grid, altitude and speed. Settings \> Scan & more \> GPS turns the GPS on or off.

- <kbd>Up</kbd> / <kbd>Down</kbd>: the satellite page or the compass.
- <kbd>OK</kbd>: units. <kbd>&#35;</kbd>: the position format.
- Compass: <kbd>&#35;</kbd> north up, <kbd>0</kbd> true or magnetic, <kbd>&#42;</kbd> ends GO TO.

### CB

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/cb.png" width="200" alt="CB, receive only."><br><sub>CB, receive only.</sub></td></tr>
</table>

The 40 CB channels, receive only, in AM. <kbd>OK</kbd>: listen. Settings \> Zones & region \> CB band picks the band plan.

### SSTV

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/sstv.png" width="200" alt="SSTV, waiting for a picture."><br><sub>SSTV, waiting for a picture.</sub></td></tr>
</table>

Receives slow-scan TV pictures (Martin, Scottie, PD, Robot, SC2, B&W) and draws them as they come; each starts from its VIS code. Digits type the frequency.

<kbd>&#35;</kbd>: the send page. <kbd>Up</kbd> / <kbd>Down</kbd>: the mode (Robot 36/72, Martin M1/M2, Scottie S1/S2). <kbd>&#42;</kbd>: the picture (your start-up picture, whole or filling the frame, or a test card). <kbd>OK</kbd> or <kbd>&#35;</kbd>: send it, then your callsign in Morse. Any key stops it. It sends only in FM on the ham bands (not 145.8-146.0 or 435-438 MHz) and needs your callsign (APRS app). <kbd>Back</kbd>: the receive page.

### MESSAGES

The **Inbox**, APRS messages, the Pager and Text. The Inbox keeps everything received as text (APRS messages and bulletins, POCSAG and FLEX pages, DMR, WaveX, D-STAR and M17 texts): the 16 newest until power-off, three to a screen. <kbd>OK</kbd> shows a message whole; <kbd>&#35;</kbd> opens it in its own app. The tile's red badge counts the new ones.

### CALL

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/call.png" width="200" alt="CALL: a DMR ID typed."><br><sub>CALL: a DMR ID typed.</sub></td></tr>
</table>

DMR private calls, like a phone. It tunes the call channel (Settings \> DMR & digital \> Call freq) and puts the radio back when you leave.

- Digits: the DMR ID. <kbd>OK</kbd>: call (WaveX's ringing call on the Call freq).
- <kbd>P2</kbd> with an ID typed: a standard DMR private call on the DMR channel or VFO you are on, which any make hears. <kbd>P2</kbd> with nothing typed: redial.
- <kbd>P1</kbd>: group or recent calls. <kbd>Back</kbd>: delete.
- <kbd>&#42;</kbd>: radio check. <kbd>&#35;</kbd>: call alert.

### TEXT

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/text.png" width="200" alt="TEXT on FM."><br><sub>TEXT on FM.</sub></td></tr>
</table>

DMR texts while the radio is in DMR; otherwise texts with WaveX UV-32 and AR-5RM radios on the same frequency.

- Digits type letters like a phone.
- <kbd>OK</kbd>: send. <kbd>&#42;</kbd> or <kbd>&#35;</kbd>: delete.
- <kbd>P1</kbd> / <kbd>P2</kbd>: quick texts.

<a id="settings"></a>

## Settings

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/set_groups.png" width="200" alt="Settings: the groups."><br><sub>Settings: the groups.</sub></td><td align="center" valign="top" width="220"><img src="guide/set_channel.png" width="200" alt="Settings &gt; Channel."><br><sub>Settings &gt; Channel.</sub></td></tr>
</table>

<kbd>OK</kbd>, then SETUP. <kbd>Up</kbd> / <kbd>Down</kbd> pick a group, <kbd>OK</kbd> opens it. In a group: <kbd>OK</kbd> or <kbd>P2</kbd> the next value, <kbd>P1</kbd> the one before, <kbd>&#35;</kbd> off (or the first value), <kbd>Back</kbd> out. Settings are kept when the radio is off.

| Group | Rows |
|---|---|
| Channel | Mode (FM, DMR, NXDN, P25, NXDN96, dPMR (RX), YSF, M17, D-STAR, SSB (RX), AM (RX)), Squelch, Step (2.5k to 25k), Width (Narrow, Wide), Offset, ARS (the repeater offset from your region's band plan), TX power, High power (Full, 5 W), TX limit, Busy lock. |
| FM | CTCSS and DCS (pages with Receive and Transmit), Roger (Off, On, Long, Low, Melody), Roger level (High, Mid, Low), Mic TX (0-7), RX gain (-6 to +6 dB), MDC ID (Off, Start, End, Both), DTMF lead-in. |
| DMR & digital | Color code, Timeslot, Talkgroup, Trunking (Off, All calls, My group, Con+ listen, Con+ follow, CP listen, CP follow, XPT listen, XPT follow), Roaming (Off, On, Keep TG), Roam below, Roam after, Talk tone, Mic TX (As FM or 0-7), RX AGC (Off, Auto), RX gain, Decoders (DTMF, MDC, Morse on FM), Call freq (the CALL app's channel), Share GPS (your position after a DMR transmission, at most every 2 minutes), Send alias, DMR replies (On, Off), Text format (Standard, ETSI, Motorola), Voice codec (the loaded module: name, status, Turn off until restart). |
| Display & sound | Theme (with Outdoor), Brightness, Beep level (Mid, Low, High), Backlight, When idle (Dim, Dim + signal, Dark), LED (Off, RX / TX, RX/TX + blink, All), Clock (12 h, 24 h), Time zone (<kbd>&#35;</kbd>: the UTC offset), Start-up sound, End beep, Pager mode (POCSAG + FLEX, POCSAG only, FLEX only), Page alert, Zone name (Off, On). |
| Lock & power | Auto lock, Power-on PIN (four digits asked at power-on), Auto off, Sleep timer, Battery saver, Watchdog, PTT latch, Battery trim. |
| Scan & more | Resume (Carrier, 5 s, Stop), Scan (This zone, My zones, All zones), Priority ch., Scan at start, Weather alert, GPS track, Pass alarm, Wide receive (to 1300 MHz, receive only), Freq trim (-5.0 to +5.0 ppm in 0.1 ppm steps), GPS, Text alerts, Cable. |
| Keys | SK1 key, SK2 key (with Roam now), SK1 hold, SK2 hold, P1 hold, P2 hold (see [The keys](#keys)). |
| Zones & region | WaveX zone and Old zones (shown or hidden), Time zone, Region (Auto from the GPS, or IARU Region 1, 2, 3: for what the radio sends by itself), APRS (the frequency for your region, or Custom: <kbd>&#35;</kbd> on the row types any 144.000-148.000 MHz), APRS path, CB band. |
| About | The version and the radio's ID. |

**Cable** (Scan & more): PC link (for the PC pages), Hotspot, KISS TNC, CAT, NMEA out, Network. It must be PC link for the PC pages.

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/set_fm.png" width="200" alt="FM."><br><sub>FM.</sub></td><td align="center" valign="top" width="220"><img src="guide/set_dmr.png" width="200" alt="DMR &amp; digital."><br><sub>DMR &amp; digital.</sub></td><td align="center" valign="top" width="220"><img src="guide/set_display.png" width="200" alt="Display &amp; sound."><br><sub>Display &amp; sound.</sub></td></tr>
<tr><td align="center" valign="top" width="220"><img src="guide/set_lock.png" width="200" alt="Lock &amp; power."><br><sub>Lock &amp; power.</sub></td><td align="center" valign="top" width="220"><img src="guide/set_scan.png" width="200" alt="Scan &amp; more."><br><sub>Scan &amp; more.</sub></td><td align="center" valign="top" width="220"><img src="guide/set_keys.png" width="200" alt="Keys."><br><sub>Keys.</sub></td></tr>
<tr><td align="center" valign="top" width="220"><img src="guide/set_zones.png" width="200" alt="Zones &amp; region."><br><sub>Zones &amp; region.</sub></td></tr>
</table>

<a id="pc"></a>

## The PC pages

All from Chrome or Edge on a computer with the programming cable (the Baofeng two-pin K-plug USB cable). Turn the radio on normally and set Settings \> Scan & more \> Cable = **PC link**. Close CHIRP and Baofeng's software first. If Windows says it cannot open the port, quit RGB lighting software (SignalRGB) too.

| Page | What it is for |
|---|---|
| Galena installer (`build/wavex-dm32-installer.html`, made by `tools/make_flasher.py`; see the README) | Install or update Galena. There is no Galena release yet. The upstream WaveX installer and builder install WaveX: do not use them, because only Galena has no GMRS. |
| [Zone editor](https://wavexradio.com/dm32/zones) | Zones and channels, CHIRP and CSV import, receive talk group lists. |
| [WaveX CPS](https://wavexradio.com/dm32/cps) (beta) | Everything in one place: zones and channels, repeaters, satellites, contacts and IDs, settings, Studio and the live screen, with undo and backups. For WaveX 1.4.1 and newer. |
| [My radio](https://wavexradio.com/dm32/radio) (classic) | Settings, call sign and IDs, trunking plans, the DMR ID database, a remote control. Still works with older WaveX versions. |
| [Channel Manager](https://wavexradio.com/dm32/manager) (beta) | Zones, channels and settings without the internet: one HTML file, or a Windows program. |
| [Backup](https://wavexradio.com/dm32/backup) | Save the radio's memory before installing, and restore it later. |
| [Repeaters](https://wavexradio.com/dm32/repeaters) | The repeaters near you, by ZIP code, location or a file. |
| [Satellites](https://wavexradio.com/dm32/satellites) | Fresh orbits for SAT. |
| [Studio](https://wavexradio.com/dm32/studio) | Theme, brightness, start-up sound, boot picture. |
| [Radio check](https://wavexradio.com/dm32/check) | Version, battery, GPS, signal and what the radio holds. |
| [Network](https://wavexradio.com/dm32/network) | The radio on your computer's network over the cable. |

<a id="trouble"></a>

## Troubleshooting

Find what you see. For anything else, open TOOLS \> Radio check, take a photo of it, and post it with what you did in a [GitHub issue](https://github.com/uv32-wavex/wavex-dm32/issues) or the [Community](https://wavexradio.com/community) page.

<details>
<summary>PTT shows a message and nothing goes out</summary>

See the table in [When the radio will not transmit](#talk). The usual ones: "Out of TX band" (outside 2 m and 70 cm), "Set your DMR ID (Contacts)", "Set your callsign (APRS app)", "No AMBE voice in this build".

</details>

<details>
<summary>&quot;No AMBE voice in this build&quot;, or a digital call that stays silent</summary>

This is how Galena is built, not a fault. DMR, NXDN, YSF DN, dPMR and D-STAR voice needs AMBE code that Galena leaves out ([why](#digital)). The radio shows who is calling and receives texts, but plays nothing and does not transmit voice in those modes. Use P25, M17 or FM to talk. If you have a codec module, Settings > DMR & digital > Voice codec shows whether one is loaded (see [Side load a codec](#digital)).

</details>

<details>
<summary>The keys do nothing: &quot;Hold Back to unlock&quot;</summary>

The keys are locked. Hold <kbd>Back</kbd> for 1.5 s. Settings \> Lock & power \> Auto lock locks them by itself after a while.

</details>

<details>
<summary>No sound on a channel that should be heard</summary>

- The meter is grey and says "no tone" or "no code": the receive tone or code does not match. Hold <kbd>&#42;</kbd> (Monitor) to hear it, or change the channel's RX tone.
- Lower the squelch with <kbd>P1</kbd>. "This channel has its own squelch": change it in the channel editor.
- Check the volume knob.

</details>

<details>
<summary>&quot;Offset and tone turned off&quot;</summary>

Since 1.3 the VFO starts clean when you type a frequency or come from a channel. Set the offset and tone again, or turn on Settings \> Channel \> ARS.

</details>

<details>
<summary>A channel number or frequency does not take</summary>

"No channel N": the zone has no channel with that number. "Out of range": the frequency is outside what the radio receives (Wide receive goes further).

</details>

<details>
<summary>&quot;No channels loaded&quot;</summary>

There are no channels to go back to: write zones from the [zone editor](https://wavexradio.com/dm32/zones), or show WaveX's zone again in Settings \> Zones & region.

</details>

<details>
<summary>Scan skips channels or never stops</summary>

Channels left out with <kbd>&#42;</kbd> (for good) or <kbd>4</kbd> show "skip" in the list: <kbd>4</kbd> puts them back. Check Settings \> Scan & more \> Scan (which zones) and Resume.

</details>

<details>
<summary>The clock has no time after the radio was off</summary>

The DM-32 has no clock battery, so the time is lost at power-off. It comes back from the GPS (outdoors) or from APRS, or type it in the CLOCK app (<kbd>Down</kbd>). While the radio is on, the clock keeps counting after the GPS drops.

</details>

<details>
<summary>Where is VOX?</summary>

VOX is not in 1.5 or 1.6: it is being rebuilt on the microphone level Baofeng's own firmware uses. A VOX level set in 1.4 is turned off. Use PTT (or PTT latch, with a TX limit set).

</details>

<details>
<summary>Another make's radio check or call alert gets no answer</summary>

Settings \> DMR & digital \> DMR replies must be On (it is by default). The radio answers only its own DMR ID (CONTACTS \> My DMR ID). If texts from another make show as odd characters, or yours do on it, try Settings \> DMR & digital \> Text format: Standard for Anytone, TYT and Baofeng's own firmware, Motorola for Motorola radios.

</details>

<details>
<summary>An APRS beacon or the CW beacon waits: &quot;Duty cycle&quot;</summary>

What the radio sends by itself waits when it has been on the air for 3 of the last 6 minutes (the radio's 50 % duty limit). PTT is never held back.

</details>

<details>
<summary>&quot;FM chip didn&#x27;t answer&quot;</summary>

The broadcast FM chip did not answer. Turn the radio off and on. If it stays, run TOOLS \> Radio check and report it.

</details>

<details>
<summary>&quot;Use VFO first (SK1)&quot; or &quot;Memories are full&quot;</summary>

TOOLS \> Save VFO saves only from the VFO: press <kbd>SK1</kbd> first. When Memories are full, delete one (CHANNELS, Memories, <kbd>&#42;</kbd>).

</details>

<details>
<summary>&quot;No repeater split here&quot;</summary>

Reverse and Talkaround need a channel with a repeater offset.

</details>

<details>
<summary>&quot;Wrong PIN&quot;</summary>

Settings \> Lock & power \> Power-on PIN asks for four digits at power-on. Type them again; <kbd>Back</kbd> deletes a digit.

</details>

<details>
<summary>The PC page cannot open the port</summary>

- Use Chrome or Edge on a computer. Set Settings \> Scan & more \> Cable = PC link.
- Close CHIRP, Baofeng's software and RGB lighting software (SignalRGB), and other WaveX pages that are connected.

</details>

<details>
<summary>The screen says &quot;WaveX stopped&quot;</summary>

<table>
<tr><td align="center" valign="top" width="220"><img src="guide/crash.png" width="200" alt="The crash screen."><br><sub>The crash screen.</sub></td></tr>
</table>

Something went wrong inside the firmware. Take a photo of the screen (the error number and address help), then turn the radio off and on. Post the photo with what you were doing.

</details>

<a id="stock"></a>

## Going back to stock

1. In Galena's installer (`build/wavex-dm32-installer.html`), pick **A firmware file** and choose Baofeng's own firmware, the version your radio came with: **NRFB 01.050** if Tools \> Radio check shows RF section B (FD6818B), otherwise NRF 01.049 or 01.049. Baofeng publishes them.
2. With Baofeng's firmware running, open the [backup page](https://wavexradio.com/dm32/backup) and use **Restore** with the backup you made of this radio: your channels, contacts and settings come back. The calibration isn't written, and another radio's backup is refused.
3. If another radio's calibration got onto yours (someone else's backup restored with another tool, and the radio transmits off frequency), Restore with your own backup offers to put your radio's calibration back.

Settings \> About shows the radio's ID; the backup page shows the same ID and puts it in the backup's file name, so you can tell your radios' backups apart. A backup is a copy of the memory chip, not firmware: the install page can't install it.

---

WaveX is free, open-source firmware (GPL-3.0). Not affiliated with Baofeng. Transmit only where you are licensed to.

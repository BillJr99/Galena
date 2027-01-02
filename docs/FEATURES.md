# WaveX DM-32 features

[x] works on the radio  [b] built and checked in the simulator, not yet on the radio  [ ] to do

## 1.8
- [b] D-STAR (queztor, #175, #248, #251, #252, #254): the M17 and D-STAR speaker shuts 200 ms after the last voice frame; clearer receive, a narrower transmit signal (1000 Hz deviation, stepped in Tools > Radio check, key 8) that an IC-9700 reads better, whole text messages only, and the caller as CALL/SUFX. Tests: tests/dstar_test.c (the CALL/SUFX header and a whole text) and tests/dstar_text_test.c (the in-order blocks); bench steps G32 docs/BENCH-TESTS.md.
- [b] WIRES-X rooms and PTT side B (#207, #243, #204): DIGITAL > WIRES-X lists the node's rooms (all, FCS, or a search by name), 20 at a time, and connects to a room by its exact ID; SK1/SK2 hold set to "PTT side B" talks on side B while held. Bench step G39 docs/BENCH-TESTS.md.
- [b] WaveX 1.8 performance fixes: on an empty channel the dPMR sync hunt runs only while a carrier is there, so keys stay quick and a call still opens; the channel knob's quadrature decoder queues clicks through long draws and sector erases, and several VFO clicks make one retune (src/fsk4.c, src/fsk4.h, src/knob.h, src/main.c, src/lcd.c, src/flash.c, src/radio.c, src/ui.c; tests/fsk4_idle_test.c, tests/knob_test.c, tests/knob_queue_test.sh); bench G42 docs/BENCH-TESTS.md.
- [b] Zone name over the channel name on Home (Settings > Display & sound > Zone name, Off by default, channels only), the S-meter holds its peak for 2 s and reads the digital-call level ten times a second, and Hunt sweeps in 50 kHz coarse steps, a settled 10 kHz pass and a last settled 2500 Hz pass (within 1250 Hz) (src/ui.c, src/radio.c; tests/w18_ui_test.sh, tests/detect_ctx_test.sh); bench G43 docs/BENCH-TESTS.md.
- [b] Ham Q-code quick texts and MY POSITION (grid and position from the GPS) in the Text app, a station card's type across the full width, and APRS beacon times from 2 to 60 min. Setup and # walk one order list that skips EMERGENCY; 7, 8 and 9 all show 2 min, and a stored index the radio does not know counts as Off (src/ui.c, src/aprs.c, src/aprs_ui.inc; tests/w18_text_test.sh, tests/aprs_core_test.c); bench G44 docs/BENCH-TESTS.md.

**No AMBE voice in Galena.** The list below is WaveX's. Galena leaves out the AMBE voice code because a US patent on it is listed as running until May 2028: DMR, NXDN, YSF DN, dPMR and D-STAR voice is silent on receive and PTT is refused in those modes. Their IDs, texts and data work, and so does voice in P25, M17, YSF VW (receive) and FM.

## TETRA

- [b] [Tools > TETRA receive](screenshots/app-a-tetra.png) monitors one trunked downlink or direct channel. It shows signalling, and plays speech only with your own side-loaded voice tables on a clear call. G38 covers rate, polarity, lost blocks and return to the previous mode; G41 the optional voice tables.

## 1.7
- [b] Scan: about 20 ms a channel in zone and VFO scans (the receiver is read once the synthesizer locks; a signal, or a reading before the lock, holds the stop), Home names the channel the scan is on, and stopping a scan that is still searching goes back to the channel it started on (src/radio.c, src/rf.c; tests/scan_test.sh, tests/rf_test.c)
- [b] FM CTCSS tail at the end of a transmission: per channel, Off (as before), 180 or 120 degrees (the HR_C7000's phase reverse) or 55 Hz (another tone in the second slot); a received tone going shuts the speaker at once, and WaveX 1.7's no-squelch-tail rule still shuts a strong carrier that goes (src/rf.c, src/c7000.c, src/wx11.inc; tests/rf_test.c, tests/chfields_test.c, tests/editor_rows_test.sh)

## 1.6
- [b] Connect Plus (experimental, receive only): listens to a MOTOTRBO Connect Plus control channel and counts its CSBK messages by opcode, with a good/bad CRC split for the unconfirmed FID 0x06 mask; following stays off until the LCN plan is filled (src/conplus.c). No TX.
- [b] Capacity Plus (receive only): follows a rest channel, follows a listed group call through the talkgroup filter, and returns to the rest (src/capplus.c, src/t3.c). The current zone's channels are the repeater table (place n = repeater n, colour code per channel); the PC page's DMR plan is the fallback, and the status line names the source. Listen and follow modes, bench capture `GTC2`. No TX.
- [b] Hytera XPT (receive only): waits on the free repeater, follows a listed group call through the talkgroup filter, and returns to the free repeater (src/capplus.c, src/t3.c). The zone repeater table and colour codes as Capacity Plus. Listen and follow modes, bench capture `GTC2`. No TX.
- [x] MESSAGES home tile: Inbox of everything received as text (APRS messages and bulletins, POCSAG, FLEX, DMR, WaveX, D-STAR and M17 texts; 16 newest until power-off, the same sender and text within ten minutes once), APRS messages, Pager and Text; badge with the new count; opening it clears the top bar's message icon (EA7JRS, #133)
- [x] DIGITAL home tile in P25's place: P25 trunking, Reflectors, WIRES-X, DMR check (out of TOOLS); M17, D-STAR and P25 receive share 11.6 KB (src/dvmem.h) (EA7JRS, #124)
- [x] DMR texts: banner with the sender (callsign from the ID database), screen wakes, message icon with the count until Text is opened (#136, bug 41)
- [x] DMR private calls: the screen wakes; not answered in 20 s: "Missed private call", chime, Recent calls entry, phone icon with the count (#136, bug 42)
- [x] Call app: typed ID + P2 = a standard DMR private call on the DMR channel or VFO in use; OK stays WaveX's ringing call on the Call freq (#136, bug 44)
- [x] DMR repeater counted as up only while heard on its colour code; OK beep, failure tones, "Repeater lost" (David Arroyo, #143)
- [x] Reflectors on DMR: XLX through DMRGateway (Base 64000), Link status (EA7JRS, #146)
- [x] YSF: each channel its own DG-ID (the channel's TG / ID field, 1-99); Edit channel shows DG-ID; Reflectors shows "(channel)"; WIRES-X commands with DG-ID 00 on such a channel (#142, bug 46; EA7JRS, #145)
- [x] C4FM GPS: Yaesu positions from the voice frames to the APRS list, the group watch and the home screen; Share GPS (Off by default) sends ours in YSF (EA7JRS, #99)
- [x] D-STAR: end-of-transmission pattern read (the call stops at once); six voice frames in a row that only noise decodes to mute the rest until a sync; the sync's polarity taken from the signal; lock kept over a missed sync (EA7JRS, #102, #112)
- [x] D-STAR reflectors: 295 REF, 612 XRF, 548 DCS (EA7JRS, #147)
- [x] APRS: Custom frequency (144.000-148.000 MHz, x[102..103]) (#111); third slicer on high-passed audio, one/two-bit FCS repair only when it reads as APRS (EA7JRS, #96, #116); symbol names, group messages, ALL/QST/CQ as bulletins, -12 stations not offered for messages (EA7JRS, #144)
- [x] ARS: the repeater offset from the region's band plan, Settings > Channel > ARS (was Auto offset), Off by default (EA7JRS, #98)
- [x] GPS: course smoothed from 10 km/h, 15 m steps when slow, kept when still; fixes averaged standing still; error in m or ft (EA7JRS, #149)
- [x] Dual watch with side B's whole state (channel, tone, squelch, decoder); B kept 5 s; a talk group picked on a DMR channel stays on the channel; Recent calls opens a channel; SSTV restores the radio (EA7JRS, #137)
- [x] Beep level (Mid, Low, High; x[45] bits 1-2); DTMF pair set before it starts; compass waits while receiving; Pager says receive only (EA7JRS, #140)
- [x] Per-mode transmit fields stored in the channel record: a P25 TX NAC, an NXDN TX RAN, and on YSF a TX DG-ID, WIRES-X room and DN or VW choice. A field not set reads as the radio's setting, so an older channel behaves as before. On a channel the transmitter sends the channel's own value; on the VFO it sends Settings > DMR & digital. A receive Any (NAC F7E / RAN 0) with the transmit field at Same sends the Settings value, never the wildcard.
- [x] Companion repeater list: import from CHIRP CSV or RepeaterBook CSV, sorted nearest first by distance from your GPS or the address in Settings, and the U.S. band plan is skipped when you are outside the U.S. Repeaters out of the radio's bands stay listed but cannot be tuned.
- [x] Channel editor rows for the WaveX 1.7 digital settings: Edit channel shows TX NAC on P25, TX RAN on NXDN, DG-ID TX, WIRES-X room and Voice (DN or VW) on YSF. A row never appears on a mode without that field.
- [x] Bench mode telemetry: one fixed 16-byte record over the cable with the uptime, the stack headroom, the start cause and count, the last crash vector and count, the supply millivolts, the GPS fix flags and the digital CRC-bad counter; a reading not known yet carries its not-known code. The companion Bench screen formats the same fields.
- [x] A refused transmission says why: no transmitter below 136 MHz (CB), marine receive only, 406.0-406.1 never, listen-only install, synthesizer not locked (EA7JRS, #135)
- [x] the CB app: # switches AM / FM (x[45] bits 3-4) (EA7JRS, #121)
- [x] FM radio presets kept over power-off (x[169..177], 8 presets; 1.5 wrote the last Settings rows over them)
- [x] DMR with Decoders On: no FM decoder on the DMR audio (#104)
- [x] FLEX fed every audio chunk again (remko janse, #115)
- [x] DMR check, key 0: raw page (last data header, first 48 octets of the packet, last three CSBKs) (#75)
- [x] CAT / rigctld: split, CTCSS, mode; saved 20 s after the last change (EA7JRS, #110)
- [x] Low-stack warning: kept in the crash log over a restart, a toast once, Radio check "Stack low" (EA7JRS, #119)
- [x] Flicker-free Settings and list rows (Eric, #141); Inbox and Pager rows three to a screen with the message on two lines; titles that don't fit drawn a size smaller
- [x] Quick settings (remko janse, PR #153): SK2 held (the default on a new radio) opens a short Settings page with the channel's own talk group, timeslot and colour code (P25 / NXDN / dPMR talk group, an FM split's repeater) and a More settings page (GPS, cable, power, width, backlight, auto off, brightness). A change counts for that channel until another is picked; # puts back what the channel says (src/ui.c, src/radio.c, src/wx11.inc)
- [x] DMR+ reflectors (EA7JRS, PR #105): DIGITAL > Reflectors on DMR links a reflector 4001-4999 with a short private call, asks the link (5000) and unlinks (4000), and a Gateway prefix row (None, 1-9) steers those calls through DMRGateway to the DMR+ network; the prefix shares the M17 settings byte's bits 4-7 (src/gw.inc)

## 1.5
- [x] DMR with Baofeng's own firmware and other makes (#75): private call requests, radio checks (ETSI and Motorola forms) and call alerts answered; confirmed data acknowledged; Motorola TMS texts read and acknowledged; texts with their own header read. Settings > DMR & digital > DMR replies (On: answers only this radio's ID) and Text format (Standard, ETSI, Motorola); WaveX texts as in 1.4
- [x] Radio check and call alert sent as the standard CSBKs; a request's copies shown once
- [x] P25 receiver: integrate-and-dump C4FM, soft-decision Golay (Chase), syndrome table, NID flywheel; Radio check shows P25's DSP by part (EA7JRS, #85)
- [x] P25: the scan passes encrypted calls; encrypted voice muted
- [x] P25: the control channel's grants are counted, and a Phase 2 (TDMA) grant is counted and never followed
- [x] P25: the caller's name from the low speed data of a Phase 1 call, shown in place of the ID; a stored channel's Send name row sends our name the same way, off by default
- [x] P25: a patch (supergroup) that holds the channel's talk group is followed, Motorola and Harris Phase 1, receive only
- [x] DMR roaming from Settings: Roaming On / Keep TG, Roam below, Roam after, Roam now (SK2 key); the card back on the channel's talk group after a call; DTMF lead-in (EA7JRS, #77, #66)
- [x] dPMR receive: the caller's and the called ID from CCHs with a good CRC (#83)
- [x] SSTV transmit: Robot 36/72, Martin M1/M2, Scottie S1/S2 with the VIS code, the start-up picture (whole or filling the frame) or a test card, the callsign in a bar and in Morse; FM, ham bands, not the satellite sub-bands; PC loopback test through the receiver
- [x] SSTV receive starts on the VIS code in its mode; a Morse ID is no line sync; SSTV keeps the radio in FM while open (EA7JRS, #90, #88)
- [x] FLEX pager 1600 bps 2-level (P2000), capcode filter, Pager mode and Page alert rows (remko janse, #60)
- [x] FM radio presets: 10, # saves, * lists (remko janse, #65); RDS name piece by piece, PI from corrected blocks, 2B radio text; WaveX 1.7 (EA7JRS): programme type, TP/TA, RT+ artist and title, the clock time as a time source, EON traffic by network, and alternative frequencies tried when the signal is weak
- [x] Weather: SAME alerts for up to four counties, an alerts page, the NOAA channels with S-meters, APRS weather (EA7JRS, #56)
- [x] Satellites: sorted by the next pass, pass to the second, sky and pointing pages, Doppler on both links, SO-50's 74.4 Hz (EA7JRS, #48)
- [x] APRS by satellite (145.825, ARISS path), Japan 1200, South Korea (EA7JRS, #52); APRS QSY (#70); APRS+ themes (#58)
- [x] APRS group watch: in / out of range, radar, ping and poll (answered only with Answer queries on), man down, emergency signal (EA7JRS, #71); My beacon page; Packet sound; the emergency signal is FM only (the position over DMR stays)
- [b] APRS decodes with dual watch or the battery saver on (#188); a weather station's card keeps its gust and rain, and key 9 drops a station from the heard list (#222, #221)
- [b] An FM channel on 27 MHz keeps FM; the CB AM band setting follows the VFO and the scan (#202)
- [b] RDS: an EBU accented letter shows as the same letter without its accent (#210)
- [x] Scope: frequency scale, marker, S units, peak hold, noise floor, a waterfall scaled to it, pause (EA7JRS, #53)
- [x] Hunt: a list of the six strongest signals found (1-6 listens, * clears); attenuator (0)
- [x] VOR: the nearest VORs (OurAirports), tune, ident check, the radial from the GPS (EA7JRS, #54)
- [x] SSDV images in FSK, 4800 / 2400 Bd, kept in flash (EA7JRS, #68)
- [b] Tone finder: CTCSS and DCS from the flat audio, a steady-tone test so a talker's sliding voice is not taken for a tone, the radio chip's own scan as a second opinion, the code read the right way up on either RF section with # to turn it by hand, and OK, Back, PTT, screen dark or a cable write all putting the channel and squelch back (WaveX 1.8 #220, #241; EA7JRS #45)
- [x] Morse app: CW beacon, fox and ARTS (EA7JRS, #44, #72), all Off until set; the send, beacon, fox and ARTS are FM only
- [x] Repeaters with their mode (48-byte records), tools/repeaters.html (EA7JRS, #69)
- [x] IARU region (Auto from the GPS, or set) for what the radio sends by itself (EA7JRS, #50)
- [x] Audio: Mic TX for FM and for the digital modes, FM RX gain, digital RX AGC and RX gain (EA7JRS, #78, #76); Roger Off / On / Long / Low / Melody and Roger level
- [b] Mic meter while transmitting in the digital modes
- [x] Transmit: High power Full (default, as stock) or 5 W; never 406.0-406.1 MHz; factory range to 470 MHz; 50 % duty over 6 min for automatic sends (EA7JRS, #86); Freq trim in 0.1 ppm (#67)
- [x] Outdoor theme (#75), LED patterns (EA7JRS, #57), screens drawn without clearing first (EA7JRS, #80, #74), Settings rows in one size, the Apps screen ring (Eric, #93)
- [x] Waypoints with an arrow, N E S W, distance and bearing; the compass asks to move for a heading; Time zone: # opens the UTC offset; the clock keeps counting when the GPS drops (EA7JRS, #46)
- [x] Call app keeps P1, P2, Back and OK while transmitting; hands-free talk ends after 3 min with no TX limit; Key lock on a held key unlocks too; GPS app * turns the GPS on and off
- [x] Signal path built at -O2 with queue barriers (EA7JRS, #81)
- [x] make demo: the browser emulator served locally (Eric, #51)
- [ ] VOX: taken out of 1.5 while it is rebuilt on the mic level the factory firmware reads (ADC channel 1); a level kept from 1.4 is cleared

### 1.5 in detail: DMR roaming (EA7JRS, #77; issue #66)
- [x] Roaming now works from Settings: it used to start only after Trunking had been used, and on DMR it judged the repeater by the last FM reading (so a look began only after a wake-up wasn't answered)
- [x] Settings > DMR > Roaming: Off / On / Keep TG: with Keep TG the talk group, slot and call type you were on go with you from repeater to repeater (the card says "TALKGROUP (roaming)"); a channel picked by hand ends it
- [x] Roam below (-90 to -115 dBm) and Roam after (5 s to 2 min); a change only for a repeater 6 dB better (or when this one isn't heard); at most 32 repeaters looked at (the Repeaters zone is nearest first)
- [x] A repeater that didn't answer a wake-up is left out for 5 minutes and the next best is taken
- [x] SK2 key: Roam now
- [x] The card goes back to the channel's talk group when a call ends with no destination (it showed TG 0)
- [x] Settings > FM > DTMF lead-in: 0.3 to 2 s of carrier before the dialer's first digit (repeaters, EchoLink)
- tests/roam_test.sh (needs build/sim): 10 checks

### 1.5 in detail: audio settings that say RX or TX (EA7JRS, #78; issue #76)
- [x] Settings > FM > "Mic TX" (it was "Mic"): the microphone gain, for FM and, unless set apart, the digital modes
- [x] Settings > DMR & digital > "Mic TX": the digital modes' own microphone gain (As FM, or 0-7), set when you key up in a digital mode
- [x] Settings > DMR & digital > "RX AGC" (it was "Digital level"), and "RX gain": the decoded voice's fixed gain when the AGC is off (-6 to +12 dB)
- [b] Transmitting FM, the home meter shows the microphone (the FD6818's mic amplitude, 6 dB a segment) in the S-meter's colours instead of the power level in red

## 1.4
- [x] P25 receive: damaged voice frames repeated or muted (TIA-102.BABA), no squawks; receive audio collected by a timer interrupt, no drop-outs while the screen updates; same repeat and mute on NXDN, YSF, dPMR
- [x] Digital transmit (P25, NXDN, YSF, M17, D-STAR) keeps up when the main loop is slow; P25 voice unit built in the slot interrupt when the queue runs low; PTT again while an over ends starts a new one
- [x] NXDN: a call needs a VCALL with a good CRC (or a whole SACCH superframe), 4800 and 9600; no false calls on noise
- [x] YSF: standard wide deviation and a lead-in preamble (hotspots and repeaters decode it) (W4PFI, #63)
- [x] DIGITAL > Reflectors: D-STAR / M17 / P25 / NXDN / YSF / DMR gateway commands; D-STAR Route: Gateway header for MMDVMHost (EA7JRS, #59)
- [x] Air band always AM; HUNT finds the mode from decoded frames; a channel made from the VFO keeps the mode
- [b] Settings > Decoders no longer stops P25 / NXDN / YSF / M17 / D-STAR / dPMR receive; the APRS app listens in FM on the APRS frequency
- [x] DMR unchanged from 1.3

## 1.2
- [b] FM receive plays with Text alerts on (it was silent unless dual watch, scan or an app was open)
- [b] Squelch: only the noise reading opens it; the signal level only holds it open, from the radio's own quiet reading; SQ 4 for new installs; P1/P2 squelch kept after power-off
- [b] DMR: a call ends 1 s after its last voice (empty slots no longer count); 1.1.2's timing after transmitting
- [b] VOX listens to the mic; PTT takes over; 60 s limit; VOX TX on the home screen
- [b] YSF, NXDN, P25, M17, D-STAR: the carrier drops when PTT is released
- [b] Dual watch: side B shows only while heard; PTT doesn't turn it off. Battery saver listens between naps
- [b] SK1 cycles every mode again; YSF and D-STAR channels show their own mode
- [b] Per channel: squelch, power, AM / SSB receive, DMR receive talk group list (16 lists of 12 groups)
- [b] Zones: delete (* twice), copy an old radio zone (5), the zone in use kept when zones are added or deleted; Repeaters zone up to 250
- [b] Settings > Zones & region: hide WaveX's or the old zones, 27 time zones, APRS frequency and path, CB regions
- [b] Channel number entry on the home screen; LED setting (with a standby blink); Green theme; Radio ID in About
- [b] APRS map; APRS and Pager put your channel back; Pager: DAPNET 439.9875 and your own frequency
- [b] Installer: "No keys" (beta) through the radio's boot ROM with RadioFoundry's universal loader (checked against its radio simulator); the DM-32's bootloader ID checked first, only 0xC000 up written, each sector checked by CRC; update mode's first answer skips the cable's leftover bytes
- [b] The backup page asks PSEARCH again when the cable loses the first answer, and treats password bytes FF FF as no password; the installer says its update-mode hello up to three times while the radio stays silent (#196, #185)
- [b] For developers: the simulator and the host tests keep the C library's own functions, so the tests build on Fedora too (#238)
- [b] Installer and builder: a red "still being worked on" box to tick before installing
- [b] Website: backup Restore and Radio ID; more CSV layouts and zone splitting; own contacts in the ID database

## 1.1.1
- [x] DM-32s with firmware 01.050 (FD6818B radio chip, section B): detected at start-up; squelch closes on an empty channel and the signal meter reads right (checked on a 01.050 radio)
- [b] Cable port: set up only while the line is quiet, divisor from the real clock; Radio check shows bytes heard on the cable and clock / divisor

## 1.1
- [b] Your own zones stored on the radio: up to 128 zones and 4,000 channels (FM, DMR, NXDN, P25, YSF, M17, D-STAR); edit, add, delete and move on the radio; a new zone with # in Zones; the website's editor (CHIRP/CSV import) at wavexradio.com/dm32/zones
- [b] Find any channel by name across every zone (Tools, or 1 in a channel list); priority channel (7); scan all zones
- [b] Settings > Keys: SK1 short, and SK1 / SK2 / P1 / P2 held, set to an app or action
- [b] Any repeater offset: +-600k, 1.6M, 3M, 5M, 7.6M, 12M, or a custom one you type; any DMR talk group (Settings > Talkgroup = Custom, or type it in the Call app and press Group)
- [b] GPS track logger with GPX export on the website; NOAA 1050 Hz weather alert watch; satellite pass alarm; sleep timer
- [b] Talker alias send (your call sign); battery saver; watchdog (off by default) and crash log in Radio check
- [b] Freq counter (experimental), VOR ident (Morse ID; the bearing needs audio this radio can't sample), antenna check in the S-meter

## Radio
- [x] Boots, screen, keys (incl. SK1, SK2, PTT), GPS, battery, clock, time zones with daylight saving
- [b] FM receive on both RF sections (A classic, B newer); squelch, signal meter, air band AM
- [b] FM transmit with your radio's factory calibration (page at 0xA7000): Low ~1 W, Mid ~5 W, High full; ramps; no PA unless the PLL locks
- [b] CTCSS (51 tones) and DCS (104 codes, N/I) both ways; offsets; 1750 Hz burst (SK1 while transmitting); roger beep; DCS tail; a per-channel CTCSS tail (Off, 180, 120, 55 Hz); TX limit; busy lock
- [b] Broadcast FM (SK2), NOAA weather, scan, dual watch, band scope
- [b] DMR Tier II receive and transmit: talkgroups, private calls, caller ID, color code, timeslot, codeplug TX contacts, your DMR ID (in Galena data and texts only, no voice)
- [ ] DMR through a repeater: TX timing aligned to the repeater (receive works; TX uses its own slot timing)
- [ ] NXDN 4800 receive (demodulator and frame decoder written, not yet in the menus), then transmit
- [ ] P25 Phase 1 receive and transmit, then trunking (needs the IMBE voice codec, written from scratch)
- [ ] DTMF, MDC-1200, VOX, DMR texts, hotspot, web channel editor
- P25 Phase 2: not planned (the HR_C7000 can't, and local Phase 2 systems are on 700/800 MHz, outside the DM-32)

## Channels
- [b] Your codeplug's zones and channels; WaveX zone (calling, NOAA, MURS, marine, air guard); Memories (Tools > Save VFO); repeaters for your area loaded from wavexradio.com, nearest first from GPS (or your last GPS position)
- [b] Settings saved across power-off (one 4 KB sector at 0xFFF000; nothing else in the data flash is written)

## Apps
- [b] APRS (decode, distances, beacons, callsign), Pager (POCSAG), Satellites (own SGP4, passes, Doppler tuning), Recent, Contacts, Tools (key test, radio check, save VFO)

## Compared with stock DM32_NRF_049 (FD6818)
- Receive set-up on section A matches stock, including the 0x09 table
- 0x07 "no tone" now 0x046F as stock
- Stock's 53/4B/27/29 sets, its transmit gain set (0x300E6E4 with 1), the tone blocks at 0x300EA48 / 0x300EFD0 (3B/3C/3D/41, 70/72/58-5C) and the 0x43 values 205C/2028 are not called anywhere in that build (checked: direct calls at every halfword, calls from its RAM code, and their addresses as data). Stock only uses 0x43 = 4048 and 3028, as WaveX does. On this radio transmitted tones come from the HR_C7000, not the FD6818
- Section B values can't come from the NRF file (it's the classic-section build); WaveX keeps the set-up known to work on B
- HR_C7000 FM transmit and mic: comparison with stock still open (stock writes the modem through helper functions; being traced)

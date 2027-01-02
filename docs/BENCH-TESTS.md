# Bench tests

> [!CAUTION]
> UNTESTED: Galena has never been tested on a real radio. Do not use it on a real radio. If you do, it is at your own risk: there is no warranty, and the author accepts no liability for damage, injury, license violations or legal trouble. Transmit only with a license for the band.

Steps to run on a real radio. Every step below is **unverified on hardware**: it was
written with the change and has not been run on a radio yet. Nothing here keys a
transmitter unless a step says so, and then only on an amateur band into a dummy load
or an allowed frequency.

The radio itself shows no untested warning. The README, the Android flasher and the web
flasher page carry it, so a radio with Galena on it gives no sign of its own.

One sitting with one radio: [BENCH-EVENING.md](BENCH-EVENING.md) orders every check below by
what is attached to the radio, so nothing is connected twice.

## galena-chirp-cable: CHIRP driver reads and writes the channel area over the cable

Unverified on hardware. Receive and write are both exercised; the write only sends pages
that differ from what the radio answered, and it reads each written page back. Nothing here
keys a transmitter.

1. Save an image first: open `tools/dm32-backup.html` in a browser with the radio on and its
   programming cable attached, and save the image it reads (or use the flasher's backup).
   Then read it with CHIRP. Expect the same channel names, frequencies, zones and digital
   mode (FM, DMR, NXDN, P25 or DV) the radio's own menu shows. CHIRP carries no color code,
   time slot or talk group.
2. Change one channel in CHIRP, write it back, and read it again. Expect only that page to be
   written (the driver says so in its progress) and the change to read back the same.
3. Write the same image twice. Expect the second run to write nothing, because it compares
   against the area it reads first.
4. Unplug the cable partway through a write. Expect the driver to stop with `errors.RadioError`
   naming the page, not an `OSError`, and the radio's own display unchanged.
5. Try a radio that is not a DM-32 (a DP-445 or another model). Expect a refusal after
   `PSEARCH`, with nothing written.

## galena-louder-voice: louder digital voice transmit

Every digital encoder takes the same mic chain (`src/mbe/miclimit.h`): a peak limiter, one
state per call, reset at key-up (DMR, D-STAR, M17, NXDN, YSF). P25, D-STAR and M17 feed it at
+12 dB. WaveX 1.8 lowers DMR, YSF and NXDN to +6 dB (`DIG_MIC_GAIN_Q8` 511 in `src/dmr.c`,
`src/ysftx.c` and `src/nxdntx.c`), which many microphones found too hot at +12 dB. No mode
amplifies before this point, so there is no double gain; P25 was already on it.

- `make test` builds and runs `tests/dig_miclimit_test.c`, which prints the deviation of the
  gain from unity and checks the clamp.
- **Not measured on a radio**: no step here measures loudness, deviation against a real
  transmitter, or audio quality on air. To measure, put a known tone into a dummy load,
  key into a service monitor or a second receiver on an allowed frequency, and read the
  deviation on an outside meter; the radio reports none. The expected limit is the limiter's
  ceiling in `src/mbe/miclimit.h` (`MICLIMIT_CEILING`, about -1.4 dBFS), which holds the mic
  peaks and so the deviation. Nothing here keys a transmitter by itself.

## galena-dmr-data-1217: DMR talker alias and GPS Info on receive

Unverified on hardware.

1. Receive only. On a local amateur DMR repeater, listen to a call from a station that sends a talker alias (it travels in the embedded link control, which is the path read). Expect
   the alias on the home screen in place of a bare ID when the DMR ID database has no name for that ID, filling in as
   the alias parts arrive.
2. Try senders with different alias formats if you can (7-bit, ISO 8-bit, UTF-8, UTF-16). Expect plain text, and one
   `?` for each character outside ASCII (not one for every byte).
3. Listen to a call from a station that sends GPS Info in its voice call, with your own GPS fix on. Expect the
   sender's distance and direction after the name.
4. A call with no alias and no GPS Info: expect the screen as before.

## galena-rf-fixes-1217: AFC off in FM receive (RadioFoundry #1958)

Unverified on hardware.

1. Tune a steady FM carrier with a CTCSS tone (a signal generator or a second radio
   into a dummy load, 100 Hz tone, 600 Hz deviation) and listen for 30 s on section A
   and on section B. Expect clean audio with no buzz building after about 2 s and no
   loss of the carrier.
2. Move the carrier 1.5 kHz and then 3 kHz off frequency. Expect the audio as clean as
   on frequency.
3. Weak signal: lower the carrier until the squelch is only just open. Expect no more
   drops than before the change.
4. Switch the channel to AM (air band), then back to FM. Expect AM unchanged and FM
   clean again.
5. Switch to DMR and back to FM. Expect DMR decoding unchanged and FM clean again.
6. Section B has no upstream measurement (RadioFoundry changed section A only). On a
   radio with the section B chip (ID 0x4829), repeat steps 1 to 3 and compare against a
   build from before this change. Confirm FM audio is no worse with the AFC off; if it
   is worse, revert the section B word and keep section A.

## galena-nxdn-p25-rx-1217: FM receive continuity

Unverified on hardware.

1. Weak FM call, squelch 1, dual watch on and off. Receive the same station for a minute each way and count audio
   dropouts. Expect no dropouts that a noise spike would cause (the code already holds a closing squelch for about
   a quarter of a second); compare against the previous build if you have it.
2. Check the tail: when the other station unkeys, expect the audio to close within about a quarter of a second, with
   no long noise burst and no clipped last word.
3. Check false opens: on an empty channel at squelch 1, expect no more opens than before.
4. Dual watch: key a second radio on side A's frequency just as a look at side B is due (the wait is 300 ms).
   Expect the call to play without a gap and side B not to be visited during it.

## galena-wafflecps-import-1217: stock DM-32UV codeplug import

Unverified on hardware.

1. Read a codeplug from a real DM-32UV with the stock CPS and save it as a `.data` file. Print it on the PC with
   `make cps-show FILE=<file>.data` (the host reader around `cps/stock_import.c`). Expect the radio name and ID, and
   every channel's name, receive and transmit frequency, mode (analog or digital), color code and time slot, and the
   zones with their members, to match what the stock CPS and the radio show.
2. Check a channel past number 84 and one past number 169 (the record pages change there), and a zone past number 28.
3. Try a file of the wrong size and a file saved for another model. Expect a refusal on stderr and a non-zero exit, and no crash.

## P25 control-channel monitor (galena-p25-monitor-1219)

Use a receive-only bench setup with a synthetic P25 control signal. Leave PTT alone.

1. Stop scanning and turn off call following. Tune the test channel, open DIGITAL > P25 trunking and press 6. Look for **Monitor only**.
2. Supply system and site information and a voice grant. Check the displayed identifiers and counts. The receiver should remain on the original frequency.
3. Remove the signal for six seconds with a second system in the list. Check that the display reports loss and that the receiver stays put. Restore the signal and check that the counters advance again.
4. Press 6 to exit, then 0 to follow calls. Check that the receiver waits for a new grant before changing frequency.

## galena-digital-rx-17: WaveX 1.7 receive (M17, NXDN, D-STAR)

Unverified on hardware. Receive only: no step here keys a transmitter.

1. Receive one real call per mode on each RF section (A and B): M17, NXDN 4800, NXDN 9600 and D-STAR. Expect the
   callsigns (D-STAR and M17 from the first frame, not a superframe later) and the voice to start from the first
   voice frame of the call, and no worse intelligibility than the image before this change at the same signal level.
2. M17: a call that starts while you are already listening on the channel. Expect the source and destination callsigns
   as soon as the LSF frame arrives, and the first voice frame to play.
3. NXDN 9600: a weak call at the edge of intelligibility. Expect more of the call to decode than before (the 9600
   root-raised-cosine filter and the soft-decision Viterbi), and no new noise or buzz.
4. D-STAR: a call that starts while you are listening. Expect the radio header (the calling station) at once and the
   first voice frame to play, not the second superframe. WaveX 1.7 has an open report about D-STAR audio quality
   (#248): compare what you hear against the current image on the same call and note any difference.
5. Noise alone on each mode: expect no callsign, no voice and no call started.

## APRS highway map

These checks are pending. Use a receive-only bench setup with simulated
GPS fixes and APRS station data. Keep beacons off. Do not transmit.

1. Compare otherwise identical builds with and without the highway layer.
   After a cold start, record the untouched stack bytes in Radio check.
   Use the same station list, screen theme and positions on both runs.
2. Set a fix at 39.955 N, 75.165 W. Open the APRS list and press **0**.
   Check automatic range with no distant stations, then select 1 km.
   Verify that roads stay inside the circle, that station symbols and calls
   remain readable and that the selected station, key help and OpenStreetMap
   credit fit on separate lines. Use **P1** and **P2**, then **0** to return.
3. Repeat at 39.955 N, 75.150 W. Record video of 30 changes between 1 km
   and 2 km. Count frames from each key press to the completed redraw.
   Record the frame rate, median and worst delay in both builds. Check
   for missed keys or audio interruptions.
4. Repeat with a full station list for five minutes. Check Radio check
   again and record the lowest untouched stack count and any stack warning
   or restart. Compare the two runs before accepting the release.
5. Check Group radar, a missing fix without a saved position, a distant fix
   and positions near each coverage edge. These views should show no roads
   or road credit. Verify the station controls still work.

## FM squelch tail and a digital channel's look (galena-rx-fixes-17)

Receive only. Leave PTT alone. Four checks, two for the squelch tail and two for a look at a digital channel.

1. **A strong station, then gone.** On an FM channel with a strong signal, unkey and let the signal stop. The audio should shut at once, with no quarter second of noise after the carrier goes.
2. **A weak station, then gone.** On a weak or fading station at the same squelch level, unkey: the audio should hold briefly and then stop, as before.
3. **Scan over a digital channel.** With a DMR channel in the scan list, start the scan. When it stops on the digital channel, the squelch opens but no 4FSK pop or buzz comes from the speaker.
4. **Dual watch on a digital B.** With a digital channel on side B in dual watch, the look at B is silent; entering B plays its audio as before.

## A transmission that is refused

Unverified on hardware. The owner does these by hand on a legal frequency into a dummy load; no agent keys the radio.

1. With hands-free (VOX) on, transmit and release five times. After each one, speak: hands-free must still key the radio.
2. If Radio check ever counts a synthesizer miss, listen on the same channel right after it: the audio should sound as before the miss.
3. Try to send a text burst on a channel where sending is not allowed, then press PTT on a digital voice channel that is not allowed: the radio must refuse both.

## Beacon retry on a busy channel (galena-sweep-fixes-1222)

The APRS query answer retries while the channel is busy, and gives up after 60 s (review item 2). Unverified on hardware.

1. Key the radio on the APRS frequency so another station holds the channel.
2. Send a `?APRS?` query from another radio.
3. Watch the answer: it waits and retries about every 5 s while the channel stays busy.
4. Key off; the answer should go out within about 5 s.
5. Hold the channel busy for more than 60 s: the answer gives up and no retry goes out.

Pass: the answer retries while busy, goes out when the channel clears, and stops after 60 s.

## galena-mdc-home: the last MDC-1200 unit ID on Home

Receive only. Unverified on hardware. Nothing here keys the radio.

1. Turn on Settings > DMR & digital > Decoders.
2. Feed a known MDC-1200 PTT ID burst into the radio on the bench: play it from a second receiver's speaker beside the radio, or inject the generated audio on the receive path. The radio only receives.
3. For an unlisted unit, Home shows `MDC` and the four hex digits of that unit ID. For a listed unit, check that its name appears when space permits, with the hex ID as a fallback. The Signals app shows the same ID with its PTT start/end mark. Home shows the line only on FM receive, while Decoders is on, and not while typing, a toast or a transmission; when the line is too wide beside the mode text it is left out there and stays on Signals.
4. Press `*` in Signals and return to Home. The old ID should disappear.
5. Feed a single burst with a different ID into the receive path. Without pressing a key or feeding another burst, check that Home displays the new ID on its next refresh.

Pass: the ID matches the burst sent, nothing transmits, and the DMR ID database is not consulted for the name.

## FM RDS extras: programme type, traffic, the clock time and alternative frequencies

Unverified on hardware.

`tests/rds_test.c` drives `src/rds.c` with synthetic groups on the host and checks PTY, TP / TA, the AF list,
the clock time (taken only when two groups a minute apart agree), RT+ items and EON. It cannot check what a real
station sends or that the radio hears it. On a radio:

1. Tune to a station with RDS. The FM app's second line shows its programme type (the US names in Region 2),
   and TP or TA when it carries them; the RDS line shows the name, text or the artist / title pair from RT+.
   A traffic announcement turns the line orange and says "Traffic news" once.
2. Compare the programme type against what the station actually is: a music station must not read News. Names
   differ between regions, so the same station reads its European name outside Region 2.
3. With no GPS fix, wait for an RDS clock time and open CLOCK: it should report "From FM radio (RDS)" as the
   source and show the right time. Nothing here sets the time zone from RDS; the radio uses its own setting.
4. For an alternative frequency, tune a station that lists one, let the signal fade until it is weak for about
   four seconds, then watch it move: a toast "AF <frequency>" appears, the new frequency holds for two seconds,
   and the radio goes back if the PI there is another station. A manual tune cancels the hunt, and it does not
   start again for twenty seconds.

Pass: every field matches what the station broadcasts, the radio never transmits, and no step keys a transmitter.

## M17 LSF META text and GNSS position

Unverified on hardware. Receive only: nothing here keys a transmitter.

`tests/m17_meta_test.c` drives `src/m17meta.c` and the LSF read in `src/m17.c` on the host: OpenRTX's GNSS
bit-field layout and its META text blocks read back right, and a voice LSF with subtype 1 or 0 applied to the
receiver sets `m17.gps`, `m17.gps_seq` and `m17_meta_text()`. It cannot check what a real call sends or that the
radio hears it. On a radio:

1. Receive an M17 call whose LSF carries a GNSS position (subtype 1). Expect the decoder to take the position
   from the first LSF, and a second position later in the call to replace it. No screen shows it in this slice.
2. Receive an M17 call whose LSF carries a text message (subtype 0), whole or in blocks. Expect the text to be
   assembled block by block in any order and read whole only when its last block arrives. A first block that
   differs from a finished text restarts it. No screen shows it.
3. Receive a call whose TYPE field marks the payload encrypted. Expect no text and no position to be read from
   its META.
4. Receive a call from a new source callsign after a text or position call. Expect the old text and the old
   position to be dropped.
5. End a call mid-text (EOT or the stream timeout). Expect the half-received text to be dropped while a finished
   text and position stay until the next station.

Pass: the position and text match what the call sent, an encrypted call reads neither, and nothing transmits.

## galena-bandplan-1231: the band plan note on the screen

Unverified on hardware. Nothing here keys the radio except step 2, which is into a dummy load on an
allowed frequency.

1. Receive only. Settings > Zones & region > Region: set Region 2. Tune the VFO to 144.100 MHz FM and look at Home:
   the note `CW / SSB / weak signal segment` / `Not for FM voice in Region 2` appears once. Tune to
   146.520 MHz FM: no note.
2. Key the PTT on 144.100 MHz into a dummy load: the same two lines appear and the radio still
   transmits. The note is advisory.
3. Set a digital mode on 144.390 MHz: the note names the data segment and `Not for digital voice`.
4. The note is the IARU band plan, a voluntary guideline and not a legal requirement; nothing is
   stopped.

Pass: the note matches the frequency and mode, appears once, and the radio transmits as before.

## galena-wavex-17-editor: per-mode channel editor rows

Unverified on hardware. Nothing here keys a transmitter.

The channel editor's rows follow the channel's mode, and every digital mode shows its own settings
(`src/chmode.h`). Stepping Mode rebuilds the rows: YSF shows Voice, DG-ID TX, DG-ID RX and Room; M17
shows CAN, Hear, Talk to and Reflector; D-STAR shows Route, To (UR) and Reflector; FM keeps Width, the
tones and Squelch; AM and SSB show only receive rows. A field left at Default is the radio's own setting,
so a channel made before this change works as it did.

On the PC simulator the same walk runs without a radio. `make test` builds `build/sim` and runs
`tests/editor_rows_test.sh`, which makes a YSF channel with the simulator's `ysfch:` token, opens it
with `#` in Channels, steps Mode with P2 through all eleven modes and back, checks each mode's row
labels, then types P25's NAC in hex (`293`) and reads it back. It also steps the TX NAC from Same to 293,
checks the DMR Talk group's Default label, walks the YSF Voice row to VW, saves, and confirms PTT refuses with
`YSF VW transmit is not supported`.

On a radio:

1. Open one of your own channels (# in Channels) and step Mode with P2 around the whole ring. Expect the
   rows to change with the mode, and the field in use to stay on Mode where it can.
2. On a YSF channel, check Voice (VW or DN), DG-ID TX, DG-ID RX and Room. On an M17 channel, check CAN,
   Hear, Talk to and Reflector. On a D-STAR channel, check Route, To (UR) and Reflector.
3. Type a value on a stepping row (P25's NAC, in hex) with OK, and press Back to save. Expect the saved
   value on the next visit. On the P25 TX NAC row, step once from Same to give the channel its own NAC.
4. On a YSF channel, set Voice to VW and press PTT: expect `YSF VW transmit is not supported`. Set it to DN
   and PTT behaves as it did.

Pass: the rows match the mode on a radio, and `sh tests/editor_rows_test.sh` reports 0 failed.

## galena-chmode-tx-1231: per-mode transmit fields

Unverified on hardware. Storage first, then the air. On a channel the transmitter sends the
channel's own P25 TX NAC or NXDN TX RAN; a field left at `Same` sends the channel's receive value,
and the VFO sends Settings > DMR & digital. The YSF DG-ID reaches the air and VW is enforced on PTT.

1. On a P25 channel, step TX NAC once from `Same` to a value of its own, press Back, reopen: TX NAC
   reads the value you set and NAC keeps its own.
2. On an NXDN or NXDN96 channel, step TX RAN once from `Same`, press Back, reopen: TX RAN reads the
   value and RAN keeps its own.
3. On a YSF channel, set DG-ID TX, DG-ID RX and Room, press Back, reopen: all three read back, and
   Voice still reads Default (the radio's YSF default, DN unless changed) until you set it.
4. Put the antenna port on a dummy load at the lowest power. Key by hand while a second receiver,
   close by or through an attenuator, listens on the frequency: expect the P25 NAC or NXDN RAN you
   set on the second receiver's call display.
5. On a YSF channel, key into the same load with a second receiver listening: expect the DG-ID you
   set on its YSF call display.
6. On the same YSF channel, set Voice to VW and press PTT: expect `YSF VW transmit is not supported`.
   Set it back to DN and PTT works again.

Pass: every field reads back after a save, the P25 NAC, NXDN RAN and YSF DG-ID go out as set, VW is
refused with its reason, and no transmission happens without a hand on the PTT.

## galena-repeater-list-1231: the companion repeater list, nearest first

Unverified on hardware. Nothing here keys a radio and nothing is written to it. The list lives in the
Companion app on the phone; a position is typed or read once from the radio's status answer over the
cable.

1. Open the Companion's repeater list and import a RepeaterBook CSV: expect the US 2 m and 70 cm rows
   nearest first from your position, and a skipped count that names the first out-of-band row.
2. Import a CHIRP CSV and compare: the same rows in the same order. A CHIRP file without Latitude
   and Longitude columns leaves its rows unpositioned, so they follow the positioned rows in name
   order.
3. Import a file with no usable row: expect a refusal and the saved list unchanged.
4. Type a latitude and longitude out of range: expect a refusal with the reason; a row whose own
   coordinates are out of range stays in the list and follows the positioned rows.
5. Read the radio's own position over the cable and check the order again.

Pass: the nearest-first order is right, out-of-band rows are counted and not shown, a bad file leaves
the saved list alone, and nothing reaches the radio.

## galena-bench-telemetry-1231: bench telemetry read and clear

Unverified on hardware. The cable command `v` returns the 16-byte record of docs/BENCH-TELEMETRY.md;
`v c` clears the reset count and returns the cleared record. The Companion reads the record with
**Read before** / **Read after** and never sends the clear, so send `v c` from a serial console on the
radio's USB serial port in programming mode, with the handshake in tools/dm32-backup.html.

1. Connect the cable and open the Companion Bench screen. Tap Read before, then Read after, on any
   card: both records show, and the diff names only the fields that changed.
2. Power the radio off and on, then Read after again: expect `resets` up by one and `cause` 1
   (power-on).
3. Send `v c` from the serial console, then Read after: expect `resets` 0.
4. Clear and read twice more: expect `resets` to stay 0 and `uptime` to keep counting across the two
   reads.
5. Compare the stack low water between the first and last read: expect it no higher than the first.

Pass: every field reads back, a power cycle raises the reset count, the clear zeroes it, and nothing
keys a transmitter.

## galena-codec-sideload-1231: a user-loaded voice codec module

Unverified on hardware. The only step that keys a transmitter is step 3, into a dummy load on an
allowed frequency. No real AMBE codec, source or binary is used, read or tested; a made-up module
that puts out a tone and fixed bits stands in.

1. With the slot empty, power on and open Settings > DMR & digital > Voice codec: the name is
   `none` and the status is `none`. Key a digital voice mode: PTT refuses with "No AMBE voice in
   this build" and the idle screens keep the "(silent)" mark.
2. Load a module with the Companion app or the offline web page (it keeps a verified backup of the
   old slot content first). Power on: the codec page shows the module's name and status `loaded`.
   Power on with SK2 held: the status is `skipped` and PTT refuses as with no module.
3. With the module loaded, key a digital voice mode into a dummy load on an allowed frequency: the
   call goes out, and the refusal texts and the "(silent)" mark follow the module rather than the
   no-codec texts. The band, power, timeout and encryption limits are unchanged.
4. On the codec page choose Turn off until restart and key again: the refusal returns until the
   next restart. The slot still holds the module, so a restart loads it again.

Pass: the module is used only when it is loaded and passes its self test, nothing transmits
without one, and the transmit limits are unchanged.
## galena-wavex-17-contacts: Contacts pages and your own DMR contacts

Unverified on hardware. Nothing here keys a transmitter.

The Contacts app has a page per mode (P1 / P2): your own DMR contacts (the built-in talk groups are put in on
the first start), P25 / NXDN / dPMR talk groups, YSF rooms, FM MDC IDs and the 16 receive lists. Each mode's
settings page holds your IDs and the radio's own values. OK on a contact uses it: on a channel of that mode
until you change channel, else on the VFO in that mode. # edits, * twice deletes.

On the PC simulator `make test` builds `build/sim` and runs `tests/contacts_test.sh`, which adds a contact,
uses it on a repeater channel, edits and deletes it, walks the built-in talk groups, the channel's own talk
group and the last caller, and checks the destination read back. `tests/contacts_host.c` checks the flash
sector: sorting, the ID limit, a duplicate ID, a 12-character name, a full list, a damaged sector, WaveX's own
single-sector list, and a write cut off after the erase (the other sector keeps the last good list).

On a radio:

1. Open Contacts on a DMR channel. Expect the built-in talk groups (Worldwide, Local, ...) and any contacts
   you made, in name order. OK on one: the channel's talk group changes and Home shows it.
2. # on a contact, change its name and ID, Back to save. Expect it in its new sorted place.
3. * twice on a contact deletes it. * once does not.
4. P1 / P2 to the P25 page, # on a talk group, name it, Back. Expect the name in Contacts and on the P25
   channel's talk group row.
5. P1 / P2 to the RX lists page, OK on a list, # to add a talk group, 0 to name the list, Back. Expect the
   list's groups and name.
6. Add 255 contacts. Expect the 256th refused with a clear message, and a duplicate ID refused.

Pass: the pages match the mode on a radio, and `sh tests/contacts_test.sh` and `./build/contacts_host` report
0 failed.

## galena-n2ugs-takes: Connect Plus receive (experimental)

Unverified on hardware. Receive only: nothing here keys a transmitter. The layout is the fact set in
`src/conplus.h`, where two public decoders agree (facts only, no code copied). The Con+ CRC mask is
unconfirmed, so the capture counts good and bad CRC separately.

1. Tune to a Connect Plus control channel (a system you own or are licensed to receive). Set Trunking
   to "Con+ listen". Read the status line: it shows "Con+ seen, not decoded". Read the bench capture
   over the cable (command `w`): note the messages seen, the per-opcode counts, and the CRC good/bad
   counts.
2. Leave it listening through several control-channel messages. Send back the capture: the raw count,
   the per-opcode counts, and the CRC good/bad split. The split answers whether the ETSI `0xA5A5`
   mask is right for FID `0x06`.
3. Fill the LCN-to-frequency plan (the PC page's DMR base, first LCN and spacing) from a real capture,
   then set Trunking to "Con+ follow". Read the status line and the capture after a grant: the last
   grant's LCN, timeslot, source and group, and the follow switch (the unmapped LCN when the LCN is
   not in the table).

Pass: the radio camps and counts without following in listen mode, the CRC good/bad split is recorded,
and a mapped grant is followed only with the follow switch on. Nothing transmits.

## galena-chtx-1231: the channel TX NAC and RAN on the air

Unverified on hardware. A channel's own P25 TX NAC or NXDN TX RAN goes out; a field left at `Same`
sends the channel's receive value, except a receive Any (NAC `F7E`, RAN 0), which sends the Settings >
Digital value so the wildcard never goes out by accident. An explicit transmit field of that same
value does go out. The VFO sends the setting.

1. On a P25 channel set TX NAC to 0 and key into a dummy load at the lowest power while a second
   receiver listens: expect NAC 0. Set it to FFF: expect FFF.
2. On an NXDN channel set TX RAN to 0 and then 63, keying into the load with a second receiver
   listening: expect RAN 0 and RAN 63 on its call display. Repeat on an NXDN96 channel.
3. With the channel's RAN at 0 (Any) and TX RAN at Same: expect the Settings > DMR & digital RAN, not 0.
   Set TX RAN to 0 by hand and key: expect 0.
4. With the channel's NAC at F7E (Any) and TX NAC at Same: expect the Settings > DMR & digital NAC, not F7E.
   Set TX NAC to F7E by hand and key: expect F7E.

Pass: the channel's own field goes out as set, the limits hold, a wildcard receive value never goes
out by accident, and nothing transmits without a hand on the PTT.

## galena-n6-street-map: the loaded street map

Unverified on hardware. Receive only: nothing here keys a transmitter. The map comes from a host tool
and lives at `0x748000`; another firmware may overwrite that area, and Galena then shows no map while
everything else keeps working.

1. With no map loaded, open the APRS map: no street lines from a map file appear (the static highway
   layer is unchanged) and every other app works.
2. Load a made-up `.n2map` through the offline web page or the Companion. The first
   time, save the old contents of `0x748000..0x7F7FFF`, compare the saved copy when you put it back, and
   say yes to the plain-language prompt before the radio writes anything.
3. Open the APRS map at 1 km and 5 km: the street runs are drawn; turn the range and they follow.
4. Start a second load and unplug the cable partway through: no map is shown afterwards and the radio
   still works. Read the area back over the cable: there is no `N2MP` header unless the write finished.
5. Put the saved old contents back with the web page: the bytes read back the same.
6. In the Companion, start another load and pull the cable half way through: the APRS map shows no
   street lines, every other app still works, and loading again works.

Pass: the loaded map draws without transmitting, an interrupted load leaves no half map, the old area
is saved and restorable, and losing the map breaks nothing else.

## galena-chats-0101: DMR chats

Unverified on hardware. The DMR texts kept (received and sent) as conversations, one per person
(private) or talk group, newest first, the unread ones bright. A chat shows its bubbles, yours on the
right with Sending, Sent or Not sent, and the text being typed at the bottom. OK sends it on the DMR
channel in use, its frequency, colour code and slot. One press of Send is one transmission: no resend
on a timeout, a missing ack, a reboot or a screen change, and a failed send stays in the chat as Not
sent.

1. On a DMR channel open MESSAGES > Chats. Expect the chats you have texts with, newest first, the
   unread count on each and on the MESSAGES tile.
2. Open a chat, type a text and press OK into a dummy load at the lowest power on an allowed frequency
   while a second receiver listens: expect the text on its call display, to the person or talk group the
   chat is with.
3. Send with no DMR channel (an FM channel or the VFO in FM): expect a refusal and the text left typed.
4. Have a transmission fail (a repeater that does not answer): expect Not sent in the chat, and no
   second attempt after leaving and coming back.
5. Type a text and leave with Back without OK: expect nothing sent.

Pass: a chat sends once on the channel in use, a failed send stays Not sent and is never repeated, and
nothing transmits without OK in the chat.

## galena-n6-street-map-backup: the saved area in a backup

Unverified on hardware. Receive only. The Companion reads the whole street-map area and saves the exact
bytes as its own file, which the offline web page takes for its put-back action; its backup bundle also
carries the area as a third part. No app but the web page sends a map write.

1. Open an older backup with no street-map part: the screen says it holds none, and no saved area file
   is written. It never reads as an empty map.
2. On a radio holding a map, tap **Read and save the street-map area**: the screen names the map (name,
   size, CRC) and writes `galena-street-area.bin`. Take that file to the offline web page's **Put the
   saved area back** and confirm it accepts the same bytes.
3. Back up the radio again: the bundle carries the `0x748000` part (mark sector included) and its bytes
   read back the same as the saved file.
4. Load a map through the web page and unplug the cable partway: no map is shown afterwards, and the
   next complete load or put-back works.

Pass: a bundle without a map still opens and says so, the saved file and the backup part hold the exact
area bytes, and a cut transfer leaves no half map marked good.

## galena-wavex-17-rest-0101: DMR+ reflectors and Quick settings

Unverified on hardware. Two WaveX 1.7 features. Quick settings (remko janse, PR #153) is a short
Settings page opened by SK2 held (the default on a new radio): the channel's own talk group, timeslot
and colour code (P25 / NXDN / dPMR talk group, an FM split's repeater) and a More settings page. A
change counts for that channel until another is picked, and # puts back what the channel says. DMR+
(EA7JRS, PR #105) adds DMR+ reflectors to DIGITAL > Reflectors: a short private call to 4001-4999 links
 that reflector, 5000 asks the link, 4000 unlinks, and a Gateway prefix row steers those calls through
DMRGateway to the DMR+ network.

1. Hold SK2 on a DMR channel: expect Quick settings with Talk group, Timeslot, Color code and More
   settings. OK on Timeslot changes it on this channel and Home shows the new slot; # puts back the
   channel's own. Pick another channel and back: the channel's own again.
2. Hold SK2 on a P25 channel: expect Talk group (Group) and More settings. Type a talk group and OK:
   Home shows it and it stays until another channel is picked. Hold SK2 on an FM channel with a split:
   expect Repeater and More settings; OK toggles reverse and Home hears the input frequency.
3. On a DMR channel or VFO open DIGITAL > Reflectors, OK on DMR+ reflector, type 4370 and OK into a dummy
   load at the lowest power on an allowed frequency while a second receiver listens: expect the private
   call to 4370 (or the prefixed number with a Gateway prefix set) and the reflector row showing 4370.
4. OK on Unlink (4000) and Link status (5000): expect the private call with the prefix, and the row
   clearing on unlink. Step Gateway prefix: expect None, 1, 2 ... 9, None, and the M17 Talk to row
   keeping its own bit.

Pass: Quick settings changes the channel in use and # restores it, and a DMR+ link sends the short
private call with the prefix, with nothing keyed on air by the agent.

## galena-wavex-17-clock-0101: the radio's clock and 6.25 kHz digits

Unverified on hardware. The radio's battery-backed clock (RTC) keeps the local time while the radio
is off, so the clock is right at power-on before the GPS has one; the GPS takes over when it has the
time. The clock app's Up key compares the radio's clock with the GPS time and OK writes the GPS time
to it. On Home a 6.25 kHz channel shows its 10 Hz digits (446.10625) small after the fourth decimal.

1. With no battery clock (a radio whose RTC has never been set), power on and open Clock: expect the
   time from the GPS when it has one, and no time before. The power-on seed refuses a missing,
   stopped or invalid clock.
2. Set the time by hand with its date (Clock, Down, ten digits), power the radio off and on: expect the
   typed time kept from the radio's own clock; a hand-set time with no date still goes back to the GPS.
3. Open Clock and press Up: expect the GPS time and the radio's clock compared. Press OK while the
   GPS has the time: expect "Radio's clock set". Power the radio off and on: expect the clock at the
   GPS time.
4. Tune to 446.10625 MHz and look at Home: expect 446.10625, not 446.1062. Tune to 446.103125:
   expect 446.103125.

Pass: the RTC seeds the clock at power-on, the GPS takes over, OK writes the GPS time to the RTC, a
6.25 kHz frequency shows its 10 Hz digits, and nothing transmits.

## galena-wavex-18-fixes: apps key only FM

Unverified on hardware. The APRS emergency signal, the Morse app's send, the CW beacon, the fox and ARTS
used to key whatever channel they sat on; on a digital channel each beep or poll went out on the talk group.
They now work on FM only. Nothing here keys a radio unless a step says so.

### G30. The unattended transmitters work on FM only

1. On an FM channel, turn on the APRS emergency signal (APRS > Setup > Emergency: beeps, Morse, or the open
   microphone), the Morse app's send (#), the CW beacon (Morse, Down) and ARTS: each keys into the dummy
   load and stops. The APRS position still goes out.
2. On a DMR channel, turn the same four on: each is refused with the reason on screen and no carrier goes
   out. The APRS position still goes out over DMR, once a minute.
3. Repeat on a P25, a YSF, an M17 and a D-STAR channel: each is refused, and the screen says why.

Pass: no digital talk group is keyed by any of the four, the refusal says why, the position over DMR still
goes out, and FM still keys.

## galena-wavex-18-fixes: the newer RF section's FM transmit audio

Unverified on hardware. The newer RF section (chip id 0x4829, set-up B) writes the audio register 0x7D =
0xE92C and clears 0x24 in FM transmit, so its transmit audio is no longer muffled; the classic section A is
unchanged.

### G31. The newer RF section's FM transmit audio

1. Read the RF section: Tools > Radio check, or the Radio check's chip id. 0x4829 is the newer section B,
   0x4819 the classic section A.
2. On the newer radio (B), key FM into a dummy load and listen on a second receiver: the audio is clear,
   not muffled. Key a wide and a narrow channel.
3. On the classic radio (A), do the same: the audio is as it was before.

Pass: FM transmit audio is clear on the newer RF section, with no muffled audio, and the classic section is
unchanged.

## galena-n2ugs-tetra: fixed-channel reception

Use a wired test source and a shielded receiver. Note the current channel and mode. Open Tools > TETRA receive. Feed a generated trunked signal, then press OK and feed a direct call. Check both RF sections at 25 kHz IF, the measured rate near 32 kHz, the change in mean at +1 kHz (about 1,200 counts), polarity with # and response through 9 kHz. Check the network and call IDs against the source. Watch Lost during redraws and after a gap. Check the stack low mark. Press Back and verify the original channel, mode and normal 8 kHz reception.

Pass when both modes decode the test IDs without audio or transmission. Lost stays at zero during normal redraws. After a gap the receiver resynchronizes. The stack retains headroom and the old receiver works on exit.
## galena-wavex-18-dstar-audio-0101: M17 and D-STAR audio, text and deviation

Unverified on hardware. WaveX 1.8 (queztor, #175, #248, #251, #252, #254). The M17 and D-STAR
speaker now shuts 200 ms after the last voice frame, so an open speaker is not left on when a call
ends. D-STAR receive keeps the text blocks only in order within one transmission and shows the caller
as CALL/SUFX ("N0CALL/D75"), and the transmit deviation is stepped in Tools > Radio check, key 8
(1000, 1100, 1200, 1300, 1400 Hz), for tests against a hotspot's BER.

### G32. M17 and D-STAR audio, text and deviation

1. Receive an M17 call and let it end: expect the speaker to go quiet within a fraction of a second,
   and the next call to play from its first frame. Do the same on D-STAR: the speaker stops at the
   end pattern and a signal that just disappears is muted.
2. Receive a D-STAR call that sends a text message: expect the whole text in the inbox under the
   caller shown as CALL/SUFX. Catch a text started mid-transmission: expect the blocks that arrive
   out of order dropped and the message taken only when block 0 starts it again.
3. Open Tools > Radio check and press 8: expect the D-STAR TX deviation to step 1000, 1100, 1200,
   1300, 1400 Hz and the screen to show the trimmed value. Key a D-STAR call into a dummy load at
   the lowest power on an allowed frequency while a hotspot shows the BER: expect the cleanest link
   at 1000 Hz.

Pass: the speaker shuts when an M17 or D-STAR call ends, the D-STAR text and CALL/SUFX are whole,
and the deviation steps and is kept, with nothing keyed on air by the agent.


## galena-wavex-18-port: WIRES-X rooms and PTT side B

Unverified on hardware. WaveX 1.8 (#204, #207, #243): the node's room list (all, FCS, or a search by
name) browsed 20 at a time, a room connected by its exact ID, and PTT B on a held SK1 or SK2.

### G39. WIRES-X rooms, search and PTT side B

1. On a YSF channel open DIGITAL > WIRES-X: press P1 for all the node's rooms, or P2 for the FCS ones.
   Expect up to 20 rows, each with its name and its 5-character ID; P2 in the list asks the next page.
2. Press Up, type a room name, OK: expect the node's rooms whose name holds it, and OK connects to the
   selected one, echoing its ID; * disconnects.
3. Give the radio a side B (* once), then hold SK1 or SK2 with Settings > SK1 hold / SK2 hold set to
   PTT side B: expect the radio to key side B for as long as it is held, and on release to go back to
   side A only if side A was in use, else stay on the side it was on. Release ends the transmission at
   once; the main PTT pressed and released while side B is on ends it too.

Pass: the room list, search and connect work through the node, and a held SK1 or SK2 talks on side B
without leaving side A, with nothing keyed on air by the agent.

## galena-n2ugs-scan-tones-0101: faster scan and the CTCSS tail

Unverified on hardware. The scan leaves a quiet channel after about 20 ms (the receiver is read once its
synthesizer locks; a signal, or a reading before the lock, holds the stop). Home names the channel the scan
is on, and stopping a scan that is still searching goes back to the channel it started on; a scan stopped
on a signal stays there. The CTCSS tail is a per-channel FM setting (channel editor, CTCSS tail: Off, 180,
120, 55 Hz; Off is what a channel had before). The only step that keys a transmitter is step 4, into a
dummy load on an amateur band while a second receiver listens.

1. Start a scan on a quiet zone (# on Home, or the SCAN app). Listen: the scan steps from channel to
   channel about 50 times a second. Home shows the channel it is on as it goes.
2. Stop it with Back while it is searching: expect the radio back on the channel the scan started on.
   Start it again, let it stop on a signal, then Back: expect it to stay on that signal's channel.
3. On an FM channel open the Channels app, # to edit it, step to CTCSS tail and set 180 (then 120, then
   55 Hz, then Off): expect the row to show each. Back saves. A channel from before this change reads Off.
4. With a CTCSS tail set, key the channel into a dummy load on an amateur band while a second receiver
   listens: expect the other radio's squelch to close on the tail (a reverse burst for 180 or 120, a
   55 Hz tone for 55 Hz), not on the carrier dropping. Set Off and key again: expect no tail, as before.
5. Receive a strong station whose CTCSS tone stops while its carrier stays (a repeater's reverse burst or a
   station that drops its tone): expect this radio's speaker to shut as soon as the tone goes, with no
   burst of noise. A weak station keeps the speaker open about 300 ms, so a fluttering tone does not
   chop it. A strong carrier that goes away still shuts at once (the 1.7 no-squelch-tail rule).

Pass: the scan is about 20 ms a channel and names the channel on Home, stopping a searching scan returns
to its start, the CTCSS tail is heard by a second receiver and Off is unchanged, and a strong
station's tone going shuts the speaker at once.

## galena-p25-names-0101: P25 caller names and patches

Unverified on hardware. Receive only unless a step says it keys the transmitter, and then only into a dummy load
at the lowest power on an amateur band. No agent keys the radio.

1. Receive only. On a local amateur P25 Phase 1 conventional channel, listen to a call from a station whose radio
   sends its name in the low speed data (a Motorola or Harris portable; most radios send nothing). Expect the
   name in place of the numeric caller ID on Home and in the P25 app, filling in as the message repeats (about
   every 1.1 s). A call with no name shows the ID as before.
2. A call that starts while you are already listening (a late entry), and a call heard through a repeater whose
   output starts after the header: expect the name all the same.
3. A call from a radio with no name set (its message is eight spaces): expect the ID, not a blank name.
4. Trunking, receive only. On a P25 Phase 1 control channel whose system announces a patch (a supergroup) that
   includes the channel's talk group, with the P25 app's Trunking on and that talk group set: expect a call on
   the supergroup to be followed and shown as the member talk group. A patch that does not hold the channel's
   talk group is not followed. A grant to the member itself ends the patch.
5. Into a dummy load at the lowest power on an amateur band, on a stored P25 channel whose editor row
   **Send name** is On (off by default), key by hand and receive the call on a second radio of that make: expect
   the name sent in the low speed data to show in place of the ID. On a channel with the row Off, expect no name.
   Nothing here keys a transmitter by itself.

Pass: a received caller's name replaces the ID, a patch holding the channel's talk group is followed, and the
channel's **Send name** row sends our name into the load.

## galena-wavex-18-first-0101: WaveX 1.8 first pieces

Unverified on hardware. The first batch of WaveX 1.8 fixes in Galena: the decoded-channel cache keeps
the channel in use (least recently used goes); dual watch holds while a call rings or is up; side B
keeps its own default squelch; timed APRS positions over DMR are at least a minute apart and Share GPS
follows your own voice only; the speaker switches are written only on a real change; an encrypted P25
trunked call stays silent until its link control speaks (three frames if nothing is said); a hand-set
time with a date reaches the RTC; and the received texts come back after power-off.

1. On a channel with a talk group, watch Home through a scan and a dual-watch look at side B: expect
   the same channel's talk group, never another channel's.
2. Start a call in the Call app and let side B hear something: expect the receiver to stay on the
   call, not hop to B; end the call and expect dual watch back.
3. With a second receiver on side B's channel, set side B's squelch and expect B to open on its own
   setting, not side A's live one.
4. The unattended senders' FM-only refusals are G30 here.
5. Set a timed APRS beacon on a DMR channel: expect positions at least a minute apart, the emergency
   position every minute, and Share GPS only after your own voice.
6. Scan or run dual watch with the speaker on: expect no clicks from the speaker when nothing changes.
7. Receive a trunked P25 call whose link control has not yet said whether it is encrypted: expect
   silence for three frames, then voice if nothing is said.
8. Clock, Down, type a time and date, OK, power off and on: expect the typed time back from the
   radio's clock.
9. After a PC read session, let the screen go dark and press a key: expect the picture and backlight
   back, not a black panel.
10. Receive a text, power off and on: expect MESSAGES to hold it, the pager pages to come back, and a
    text going out at power-off to read Not sent.

Pass: the channel in use keeps its talk group, a call holds dual watch, side B keeps its own squelch,
DMR positions are a minute apart, no speaker clicks, an encrypted trunked call stays silent until its
link control speaks, a hand-set time survives power-off, a dark screen wakes, and the received texts
come back.

## galena-n2ugs-tetra-voice-0101: optional side-loaded voice tables

Unverified on hardware. Galena ships no voice tables and says nothing about where to get them; this step only
tests the loader with a made-up container built for it.

1. Connect in update mode and pick a made-up 8,976-byte container: expect the page or app to accept it
   and read the three reserved sectors into the first backup.
2. Write it: expect a read-back compare, then Settings > DMR & digital > Voice codec to show **Voice tables** present.
3. Pick a short, all-erased, wrong-version or bad-CRC file: expect refusal with nothing written.
4. Remove: with a container already installed, expect the three reserved sectors erased and the screen
   back to none; with a non-container backup, expect that backup written back.
5. Through write and remove, read the 21 codec sectors: expect every byte unchanged.
6. Listening, with your own legally obtained voice tables loaded: open Tools > TETRA receive on a clear
   (unencrypted) call and expect speech; with no tables loaded, or on an encrypted call, expect silence;
   Remove mid-call silences from the next frame.

Pass: a made-up container installs, backs up, is read back and compared, shows present then, on Remove,
erases the sectors and returns to none, a bad container is refused, and the codec sectors are unchanged.
With your own tables a clear call plays; with none or on an encrypted call the radio stays silent;
Remove mid-call stops the audio at once.

## galena-wavex-18-mic-0101: the digital microphone level

Unverified on hardware. WaveX 1.8 lowers the digital voice microphone gain by 6 dB: DMR, YSF and NXDN
feed the encoder at +6 dB (`DIG_MIC_GAIN_Q8` 511 in `src/dmr.c`, `src/ysftx.c` and `src/nxdntx.c`),
where 1.7 had +12 dB (1019), which many microphones found too hot and distorted on a shout. P25 keeps
+12 dB (`MIC_GAIN_Q8` in `src/p25tx.c`), as WaveX 1.8 does.

1. On a DMR channel into a dummy load at the lowest power on an allowed frequency, key by hand and
   speak a steady tone at a normal level: read the deviation on an outside meter. Expect about 6 dB
   below the 1.7 level, and a loud shout clean, not harsh.
2. Repeat on a YSF channel and on an NXDN channel: expect the same 6 dB drop.
3. On a P25 channel: expect the deviation unchanged from 1.7 (+12 dB).

Pass: DMR, YSF and NXDN voice sits 6 dB below 1.7 and stays clean on a shout, P25 is unchanged, and
nothing here keys the transmitter by itself.

## galena-wavex-18-tone-finder: the tone finder

Unverified on hardware. Receive only: nothing here keys a transmitter except the PTT check, which is
into a dummy load. From WaveX 1.8 (#220, #241).

1. Open Tools > Tone scan on a quiet channel and have someone transmit a CTCSS tone: expect the found
   tone to keep its name when they talk over it, and not to be taken from a voice that slides over
   the bins. The small line shows what the chip and the audio each hear.
2. On a channel with a DCS code, check the code's name on both RF sections (0x4819 classic and
   0x4829 newer): it must read the same either way. Press # and the toast says the other way up;
   press again to go back.
3. With the Tone app open on a memory channel, leave it by OK, Back, PTT (into a dummy load), screen
   dark and a cable write, one at a time: each time the radio goes back to the channel and squelch it
   had, and the next Tone visit starts clean.

Pass: a sliding voice is not named as a tone, the DCS name is right on both RF sections and after the
user's turn switch, and every way out restores the channel and squelch.
## galena-wavex-18-p9: APRS decode, station card and 27 MHz FM

Unverified on hardware. With dual watch or the battery saver on, APRS packets were dropped before they were
decoded; now they are heard while the radio sits on the APRS frequency. A weather station's card keeps its
gust and rain, and key 9 drops a station from the heard list (Setup still opens with 9 from the list). An FM
channel on 27 MHz keeps FM; RDS shows an accented EBU letter as the same letter without its accent. Nothing
here keys a radio unless a step says so.

### G45. APRS with dual watch or the saver, the station card, 27 MHz FM and RDS accents

1. On the APRS frequency with the battery saver on, have a station send a position: expect it in the heard
   list. Do not press anything for ten seconds: expect the saver not to nap while APRS is listened for.
2. Turn dual watch on with side A busy: expect the same packets decoded while the radio stays on the APRS
   frequency.
3. Open a weather station's card: expect Gust and Rain lines. Press 9: expect only that station gone from
   the heard list, and 9 from the list still opening Setup.
4. Select a channel programmed FM on 27 MHz: expect FM on Home and no AM icon. Tune the VFO there with the
   CB AM band setting: expect AM.
5. On an FM broadcast with an accented RDS name, expect the letter shown plain.

Pass: APRS decodes with dual watch or the saver, gust and rain show, key 9 drops only that station, an FM
channel on 27 MHz stays FM, and accented RDS letters show plain.
## galena-capplus: Capacity Plus receive (listen only)

Unverified on hardware. Receive only: nothing here keys a transmitter. The layouts are the facts in
`src/capplus.h` (Capacity Plus from N2UGS `78ec13f5e`, MIT RadioFoundry Authors via W2WFP radioworks).
Repeater `n = (LSN + 1) / 2`. The repeater table comes from the current zone's channels in place
(place n = repeater n), each with its own colour code; the PC page's DMR plan (base, first LPCN,
spacing, RX offset) is the fallback for a repeater the zone does not hold. The status line names
the source in use. A site has no control channel; idle radios wait on a rest channel, a call starts
there, and the rest moves.

1. Tune to a Capacity Plus rest channel (a system you own or are licensed to receive) and set
   Trunking to "CP listen". Read the status line: it shows "CP seen, not decoded". Read the bench
   capture over the cable (command `w`): the magic is `GTC2`, with the messages seen, the calls, the
   unmapped count and the last 16 raw CSBK payloads.
2. Set Trunking to "CP follow" (the status line names the repeater source, `zone` or `plan`). Listen
   through a call: the receiver follows the rest channel, follows a listed call whose talkgroup
   passes the filter, and returns to the rest channel after the call. Read the capture: the rest LSN,
   the call LSN, the slot and the talkgroup.
3. Set the talkgroup filter (My group) and repeat with a call on another talkgroup: expect it not to
   be followed. A private call to our own DMR ID is followed.

Pass: listen mode counts without retuning, follow mode follows the rest and the wanted calls and
comes back, and nothing transmits.

## galena-xpt: Hytera XPT receive (listen only)

Unverified on hardware. Receive only: nothing here keys a transmitter. The layouts are the facts in
`src/capplus.h` (XPT from N2UGS `9240b786c`, Jeremy Medinac N2UGS, GPL-3.0-or-later). The free
repeater is the rest channel; every repeater's site status lists the whole site's calls. The repeater
table and its colour codes come from the current zone's channels in place, the PC plan as the
fallback; the status line names the source.

1. Tune to an XPT repeater (a system you own or are licensed to receive) and set Trunking to
   "XPT listen". Read the status line and the capture (`GTC2`): the messages seen, the free repeater
   taken as the rest, and the last raw payloads.
2. Set Trunking to "XPT follow" (the status line names the repeater source). Expect the receiver to
   wait on the free repeater, follow a listed group call whose talkgroup passes the filter, and
   return to the free repeater after the call.
3. Set the talkgroup filter and repeat with a call on another talkgroup: expect it not followed.

Pass: listen mode counts without retuning, follow mode follows the free repeater and the wanted
calls and comes back, and nothing transmits.
## galena-wavex-18-join-0101: queued knob clicks and the dPMR hunt gate

Unverified on hardware. WaveX 1.8 performance fixes (Alex Harvey and contributors; #213 #237 queztor,
#214 PR #245 wvunderground): on a dPMR channel the sync hunt runs only while a carrier is there, so an
empty channel no longer slows keys and menus while a call still opens; the channel knob's quadrature
decoder queues clicks through long draws and a flash sector erase, and several clicks on the VFO make
one retune.

### G42. The knob during a slow draw, and dPMR hunt on an empty channel

1. On an FM channel, turn the channel knob quickly while a busy page is drawing (for example a full
   zone or contacts) or while a settings save writes flash: expect every click to be counted, with no
   lost step.
2. On the VFO, turn the knob several clicks at once: expect every click applied, with one retune after
   the first step.
3. On an empty dPMR channel, press keys and turn the knob: expect them quick, as on FM. On a dPMR
   call, expect the call to open and decode.

Pass: knob clicks are not lost during slow draws or flash writes, several VFO clicks make one retune,
and an empty dPMR channel stays quick while a dPMR call still opens.

## galena-wavex-18-join-0101: zone name, S-meter peak and Hunt

Unverified on hardware. WaveX 1.8 (#212 PR #246 wvunderground, #218 #242 hb9gfg, #201): the Home card
can show the zone name over a channel name (Settings > Display & sound > Zone name, Off by default,
channels only); the S-meter holds its peak for 2 s and reads the digital-call level ten times a second;
Hunt uses 50 kHz coarse steps on round frequencies, then a settled 10 kHz pass and a last settled
2500 Hz pass, so it lands within 1250 Hz.

### G43. Zone name, the S-meter peak and Hunt

1. Open Settings > Display & sound > Zone name and turn it On. On a channel, expect the zone name
   above the channel name on Home; on the VFO, while typing a frequency and on FM radio, expect no
   zone line. Turn it Off: expect the old layout.
2. On an FM signal, watch the S-meter: the peak segment stays for 2 s after the signal drops, then
   lets go. In a digital call (DMR, P25, NXDN, YSF, M17 or D-STAR), expect the level to follow the
   signal about ten times a second instead of standing at S9.
3. Open Hunt with a nearby transmitter on 446.00625 MHz: expect the coarse sweep in 50 kHz windows on
   round frequencies, then the fine passes, and the result within 1250 Hz of the transmitter. Repeat
   on a transmitter at 145.500 MHz: expect it found exactly there.
4. On Home, check the frequency and clock: the digits line up in columns, and no text is cut at a card
   edge (the WaveX 1.8 font).
5. With a dummy load on, open Tools > Key test and press every key, PTT included: expect each tile to
   turn blue and no carrier into the load.

Pass: the zone name shows only on a channel when the row is on, the peak holds 2 s and the digital call
level moves, the digits line up and no text is cut, every key on the key test lights its tile and no
carrier goes out, and Hunt finds a transmitter within 1250 Hz.

## galena-wavex-18-join-0101: beacon times, quick texts and MY POSITION

Unverified on hardware. WaveX 1.8 (#233 #189 #220): APRS beacon times run from 2 to 60 min; Setup and
My beacon's # walk one order list that skips EMERGENCY, 7, 8 and 9 all show 2 min (120 s), and an
unknown stored index counts as Off. The Text app's quick texts add the ham Q codes and MY POSITION
(grid and position from the GPS), and a station card's type gets the full card width. Steps 2 and 4
key into a dummy load on an amateur band at the lowest power.

### G44. Beacon times, quick texts and MY POSITION

1. Open APRS > Setup > Beacon and step with P1 and P2, then My beacon with #: expect the same order
   both ways, never EMERGENCY, and no time below 2 min (7 and 8 show 2 min). With an old saved index
   the radio does not know, expect Off.
2. Set a beacon time, then key the APRS beacon into a dummy load: expect the position at the chosen
   interval (2, 3, 5, 10, 15, 20, 30 or 60 min).
3. Open the Text app and cycle P2 through the quick texts: expect the Q codes (QRZ?, QRL?, QSY, QRX,
   QRT, QRV, THANKS, URGENT) and MY POSITION, which shows the grid locator and position from the GPS,
   or says a fix is needed. Send MY POSITION to a DMR talk group in a dummy load: expect the whole text.
4. On a station card, expect the station type across the full width, not cut beside the symbol.

Pass: the beacon list skips EMERGENCY and nothing under 2 min, known times send at their interval, the
quick texts and MY POSITION compose and send whole, and the station type uses the full card width.

## galena-trunk-listen-tx-0101: trunking listen-only refusals

Unverified on hardware. Receive only unless the last step says it keys into a dummy load. Trunking (Tier III,
Connect Plus, Capacity Plus and Hytera XPT) is listen only: every road to the transmitter refuses while a mode
is on, not just PTT.

1. On a DMR channel start Tier III (Trunking), then Con+, CP follow or XPT follow. One at a time press PTT, send
   a DMR text, a call alert, Share GPS, a gateway command, an APRS beacon and an emergency beacon: expect each
   refused with "Trunking: listen only" on screen and no key-up (the radio stays a receiver).
2. Turn Trunking Off. Key PTT into a dummy load at the lowest power on an amateur band: expect it to transmit
   again, and ask for the beacon: expect it to go out.

Pass: while trunking every transmit road says "Trunking: listen only" and nothing keys, and with trunking off
the transmitter works again.
## galena-ships-ais-0101: Ships AIS

Unverified on hardware. Receive only. Tools > Ships AIS listens on 161.975 and 162.025 MHz for the AIS
transmissions of ships, base stations and aids to navigation (ITU-R M.1371-5), decodes their 9600 bit/s
GMSK and shows the ships by MMSI and name. The 9600 bit/s GMSK needs the discriminator from near 0 Hz to
about 5 kHz, so the app runs on the radio's wide tap (32 kHz) and the 8 kHz voice tap cannot feed it.
Nothing here keys a transmitter.

1. Open Tools > Ships AIS with the antenna on: expect the app to open on the AIS channel it keeps (161.975
   or 162.025 MHz) and the screen to name the channel and the rate. P1 / P2 step channel A, B and both in
   turn; at Both the app retunes itself when the dwell ends. OK on a row opens the ship's detail and the page
   keeps that ship when the list re-sorts and through a redraw (a toast coming or going); P1 / P2 steps the
   channel without losing the ships, and a scan that was running starts again on leaving. Back closes it and
   Back again returns the receiver to what it was.
2. Listen where ships transmit (a harbour, a river, a coast): expect the ships' MMSIs to appear, their
   names when they send a type 5 or 24, and the list in the order last heard.
3. Open a ship with a position: expect its latitude, longitude, speed and course, and with your own GPS
   fix the distance and direction. A ship heard with no position shows its MMSI only.
4. Leave the app on noise alone: expect no ship and no crash.
5. Try the app on a radio whose wide tap will not open (a receiver refused at the RF chip, or a voice
   build with the wide tap out): expect the screen to say so and nothing else to change.
6. Key PTT while the app is open, with the wide tap working or refused: expect a refusal and no
   transmission. A send from another app (a text, a position share, an APRS frame) is refused too.

Pass: the ships heard appear with their names and positions, the two channels work, a position shows the
distance and direction, nothing transmits, and the app closes cleanly back to the receiver it found.

## galena-app-leave-0102: apps put the receiver back

Unverified on hardware. Every app that takes the receiver (SSTV, Pager, APRS, VOR, Freq counter,
SSDV, Reflectors with Parrot) must give it back on every way out: Back, another app from a key
action, Quick settings, SK2 = Scan, the FM button when FM is already on, and an incoming DMR
private call. Receive only; nothing here keys the transmitter.

1. Note the channel, mode and Call target (Contacts > My ID) before opening the SSTV app: expect
   145.800 MHz, the FM audio path and the SSTV decoder. Hold SK2 for Quick settings, then Back:
   expect the same SSTV screen with 145.800 MHz and its decoder again. Set SK2 key = Scan, press
   it: expect Home on the channel and mode you started with, no SSTV decoder and no forced FM.
2. Repeat with the PAGER app, APRS, VOR (OK a station first), Freq counter and SSDV: after each
   exit by Quick settings, SK2 = Scan, and the FM button with FM already on, expect the channel,
   mode and decoder mask you started with.
3. On DIGITAL > Reflectors, turn Parrot on (PTT would talk to 9990), then leave by SK2 = Scan and by
   the FM button: expect PTT to talk to your own talk group again, not 9990.
4. With one of these apps open, have a DMR private call come in: expect the Call screen, and once
   the call ends the receiver back on the channel and mode you started with, the app's decoder
   off, and no parrot target left.
5. While the PIN is being typed, or while transmitting, have a private call come in: expect no call
   screen over either.

Pass: every exit leaves the channel, mode, decoder mask and call target as they were, Quick
settings returns into the app with its state open, and an incoming call never tears down the PIN
or a transmission.

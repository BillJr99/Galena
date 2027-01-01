package com.billmongan.galena.companion.bench

/** What the operator recorded for one bench check. */
enum class BenchMark(val word: String) {
    UNRUN("UNRUN"),
    PASS("PASS"),
    FAIL("FAIL"),
    SKIP("SKIP"),
}

/**
 * One bench check. [section] is the exact `##` heading of docs/BENCH-TESTS.md the check comes from, or
 * null for the three backup checks that come first. [needsTx] marks a check that keys the transmitter:
 * it is done by hand into a dummy load on an amateur band, and the app never keys the radio for it.
 */
data class BenchCheck(
    val id: String,
    val title: String,
    val needsTx: Boolean,
    val steps: String,
    val pass: String,
    val section: String? = null,
)

/**
 * The three checks that come first. Every other check stays marked Unrun with a note until these three
 * are Pass: a bench session on a radio with no verified backup is not worth running.
 */
val backupChecks: List<BenchCheck> = listOf(
    BenchCheck(
        "BK01",
        "Full backup from this radio",
        false,
        "Connect the radio over USB and tap Back up DM-32 flash; wait for Backup saved.",
        "A backup record exists with its SHA-256 and byte count.",
    ),
    BenchCheck(
        "BK02",
        "Backup verified",
        false,
        "Open the saved backup and confirm its SHA-256 and size match the record.",
        "The saved backup rereads clean and matches its record.",
    ),
    BenchCheck(
        "BK03",
        "Restore steps read",
        false,
        "Read the restore steps in the flasher docs and name the backup to restore.",
        "The restore steps are read and the backup to restore is named.",
    ),
)

/**
 * One check per `##` section of docs/BENCH-TESTS.md, in the file's order. The test fails when a section
 * has no check, so a new section in the file cannot ship without a card here. [section] holds the exact
 * heading so the test can compare the two lists.
 */
val benchChecks: List<BenchCheck> = listOf(
    BenchCheck(
        "G00",
        "CHIRP driver reads and writes the channel area over the cable",
        false,
        "Save an image first (tools/dm32-backup.html or the flasher's backup) and read it with CHIRP; change one channel, write it back and read it again; write the same image twice; unplug the cable partway through a write; try a radio that is not a DM-32.",
        "The names, frequencies, zones and digital mode match the radio's menu (CHIRP carries no color code, time slot or talk group); only the changed page is written; the second write writes nothing; an unplugged cable stops with errors.RadioError naming the page and the radio's display is unchanged; another model is refused after PSEARCH with nothing written; nothing here keys a transmitter.",
        "galena-chirp-cable: CHIRP driver reads and writes the channel area over the cable",
    ),
    BenchCheck(
        "G01",
        "Louder digital voice transmit",
        true,
        "Run make test (tests/dig_miclimit_test.c). On a radio, into a dummy load at the lowest power on an allowed frequency, key by hand and read the deviation on an outside meter; the radio reports none.",
        "The limiter's ceiling holds the deviation at the expected limit (src/mbe/miclimit.h, about -1.4 dBFS); nothing here keys the transmitter by itself.",
        "galena-louder-voice: louder digital voice transmit",
    ),
    BenchCheck(
        "G02",
        "DMR talker alias and GPS Info on receive",
        false,
        "Receive only. On a local amateur DMR repeater, listen to a call with a talker alias; try 7-bit, ISO 8-bit, UTF-8 and UTF-16 senders; listen to a call with GPS Info with your own fix on; then a call with neither.",
        "The alias replaces a bare ID when the database has no name, one ? per non-ASCII character, the sender's distance and direction appear, and a call with neither is unchanged.",
        "galena-dmr-data-1217: DMR talker alias and GPS Info on receive",
    ),
    BenchCheck(
        "G03",
        "AFC off in FM receive",
        false,
        "Tune a steady FM carrier with a 100 Hz tone at 600 Hz deviation and listen 30 s on section A and B; move the carrier 1.5 kHz then 3 kHz off; lower it to a just-open squelch; switch to AM and back, then DMR and back. On a section B radio (ID 0x4829) repeat and compare against a pre-change build.",
        "Clean audio with no buzz after about 2 s, no loss of the carrier, no more weak-signal drops, AM and DMR unchanged, and section B no worse than before.",
        "galena-rf-fixes-1217: AFC off in FM receive (RadioFoundry #1958)",
    ),
    BenchCheck(
        "G04",
        "FM receive continuity",
        false,
        "Receive the same weak FM station for a minute with dual watch off and on, and count dropouts; check the tail when the other station unkeys; check false opens on an empty channel at squelch 1; key a second radio on side A just as a look at side B is due.",
        "No noise-spike dropouts, the audio closes within about a quarter of a second with no long noise burst, no more false opens, and the call plays without a gap.",
        "galena-nxdn-p25-rx-1217: FM receive continuity",
    ),
    BenchCheck(
        "G05",
        "Stock DM-32UV codeplug import",
        false,
        "Read a codeplug from a real DM-32UV with the stock CPS, save it as a .data file, run make cps-show FILE=<file>.data, and compare the printed names, frequencies, mode, color code, time slot and zones against the CPS. Check a channel past 84, one past 169 and a zone past 28. Try a wrong-size file and another model's file.",
        "Everything matches; a wrong-size or wrong-model file is refused on stderr with a non-zero exit and no crash.",
        "galena-wafflecps-import-1217: stock DM-32UV codeplug import",
    ),
    BenchCheck(
        "G06",
        "P25 control-channel monitor",
        false,
        "Receive only, PTT alone. Stop scanning and call following, tune the test channel, open DIGITAL > P25 trunking and press 6 for Monitor only. Supply system and site information and a voice grant; remove the signal for six seconds with a second system listed; restore it; press 6 to exit then 0 to follow calls.",
        "Identifiers and counts are right, the receiver stays on the original frequency, loss is reported and the counters advance again, and it waits for a new grant.",
        "P25 control-channel monitor (galena-p25-monitor-1219)",
    ),
    BenchCheck(
        "G07",
        "WaveX 1.7 receive (M17, NXDN, D-STAR)",
        false,
        "Receive only. Receive one real call per mode on each RF section (M17, NXDN 4800, NXDN 9600, D-STAR); an M17 call that starts while listening; a weak NXDN 9600 call; a D-STAR call that starts while listening; noise alone on each mode.",
        "Callsigns and voice start from the first frame, NXDN 9600 decodes more with no new noise, D-STAR gives the header at once, and noise alone gives nothing.",
        "galena-digital-rx-17: WaveX 1.7 receive (M17, NXDN, D-STAR)",
    ),
    BenchCheck(
        "G08",
        "APRS highway map",
        false,
        "Receive only, beacons off. Compare builds with and without the highway layer: record the untouched stack bytes, set a fix at 39.955 N 75.165 W, open the APRS list and press 0, check automatic range then 1 km, repeat at 39.955 N 75.150 W recording 30 changes between 1 and 2 km, repeat with a full station list for five minutes, and check Group radar, a missing fix, a distant fix and the coverage edges.",
        "Roads stay inside the circle, symbols and calls stay readable, the frame rate and worst delay are no worse, the stack low and warnings are recorded, and the views that should show no roads show none.",
        "APRS highway map",
    ),
    BenchCheck(
        "G09",
        "FM squelch tail and a digital channel's look",
        false,
        "Receive only, PTT alone. On a strong FM channel unkey and let the signal stop; on a weak station at the same squelch unkey; scan over a DMR channel and listen when it stops; dual-watch a digital channel on side B and enter B.",
        "The strong station's audio shuts at once, the weak one holds briefly then stops, the digital scan stop is silent, and entering B plays its audio.",
        "FM squelch tail and a digital channel's look (galena-rx-fixes-17)",
    ),
    BenchCheck(
        "G10",
        "A transmission that is refused",
        true,
        "By hand on a legal frequency into a dummy load at the lowest power. With VOX on, transmit and release five times and speak after each; if Radio check counts a synthesizer miss, listen on the same channel right after; try a text burst where sending is not allowed, then PTT on a disallowed digital voice channel.",
        "VOX still keys after each release, the audio is unchanged after a synthesizer miss, and the radio refuses both disallowed transmissions.",
        "A transmission that is refused",
    ),
    BenchCheck(
        "G11",
        "Beacon retry on a busy channel",
        true,
        "Key the radio on the APRS frequency into a dummy load at the lowest power on an amateur band, so another station holds the channel; send a ?APRS? query from another radio; watch the answer retry about every 5 s; key off and time the answer; hold the channel busy for more than 60 s.",
        "The answer retries while busy, goes out within about 5 s of the channel clearing, and stops after 60 s.",
        "Beacon retry on a busy channel (galena-sweep-fixes-1222)",
    ),
    BenchCheck(
        "G12",
        "The last MDC-1200 unit ID on Home",
        false,
        "Receive only. Turn on Settings > DMR & digital > Decoders. Feed a known MDC-1200 PTT ID burst into the radio on the bench (from a second receiver's speaker or injected on the receive path). For an unlisted unit, Home shows MDC and the four hex digits; for a listed unit, its name with the hex ID as a fallback, and Signals shows the same ID. Press * in Signals and return to Home: the old ID disappears. Feed a single burst with a different ID and check Home shows the new ID on its next refresh.",
        "The ID matches the burst sent, nothing transmits, and the DMR ID database is not consulted for the name.",
        "galena-mdc-home: the last MDC-1200 unit ID on Home",
    ),
    BenchCheck(
        "G13",
        "FM RDS extras: program type, traffic, the clock time and alternative frequencies",
        false,
        "Tune to a station with RDS and check the FM app's program type, TP/TA, the RDS line and the RT+ artist/title; a traffic announcement turns the line orange once. Compare the program type with what the station is (region names differ). With no GPS fix, wait for an RDS clock time and open CLOCK: it reports From FM radio (RDS) and the right time. For an alternative frequency, let the signal fade for about four seconds and watch the AF hunt: a toast, a two-second hold, and a return if the PI is another station; a manual tune cancels it for twenty seconds.",
        "Every field matches what the station broadcasts, the radio never transmits, and no step keys a transmitter.",
        "FM RDS extras: programme type, traffic, the clock time and alternative frequencies",
    ),
    BenchCheck(
        "G14",
        "M17 LSF META text and GNSS position",
        false,
        "Receive only. Receive an M17 call whose LSF carries a GNSS position (subtype 1), then a second position later in the call. Receive a call whose LSF carries a text message (subtype 0), whole or in blocks in any order. Receive a call whose TYPE marks the payload encrypted. Receive a call from a new source callsign. End a call mid-text (EOT or the stream timeout).",
        "The position and text match what the call sent, an encrypted call reads neither, a new source drops the old text and position, a half-received text is dropped, and nothing transmits.",
        "M17 LSF META text and GNSS position",
    ),
    BenchCheck(
        "G15",
        "The band plan note on the screen",
        true,
        "Settings > Region: set Region 2. Tune the VFO to 144.100 MHz FM and look at Home: the note CW / SSB / weak signal segment / Not for FM voice in Region 2 appears once; tune to 146.520 MHz FM and it does not. The PTT step keys the radio: key on 144.100 MHz into a dummy load at the lowest power on an allowed frequency and the same two lines appear while it still transmits. Set a digital mode on 144.390 MHz: the note names the data segment and Not for digital voice.",
        "The note matches the frequency and mode, appears once, and the radio transmits as before.",
        "galena-bandplan-1231: the band plan note on the screen",
    ),
    BenchCheck(
        "G16",
        "Per-mode channel editor rows",
        true,
        "Open one of your own channels (# in Channels) and step Mode with P2 around the whole ring. On a YSF channel check Voice, DG-ID TX, DG-ID RX and Room; on M17 check CAN, Hear, Talk to and Reflector; on D-STAR check Route, To (UR) and Reflector. Type a value on a stepping row (P25's NAC, in hex) with OK and press Back to save. On a YSF channel set Voice to VW and press PTT into a dummy load at the lowest power: expect 'YSF VW transmit is not supported'.",
        "The rows match the mode on a radio, a typed value reads back after saving, and the YSF VW transmit is refused; `sh tests/editor_rows_test.sh` reports 0 failed.",
        "galena-wavex-17-editor: per-mode channel editor rows",
    ),
    BenchCheck(
        "G17",
        "Per-mode transmit fields",
        true,
        "On a P25 channel step TX NAC once from Same to a value of its own, Back, reopen: TX NAC reads the new value and NAC keeps its own. On an NXDN channel step TX RAN once from Same, Back, reopen: TX RAN reads the new value and RAN keeps its own. On a YSF channel set DG-ID TX, DG-ID RX and Room, Back, reopen: all three read back and Voice reads Default (the radio's YSF default, DN unless changed). Key into a dummy load at the lowest power while a second receiver listens: expect the P25 NAC or NXDN RAN you set on its call display. On a YSF channel key into the same load with a second receiver listening: expect the DG-ID you set. Set Voice to VW and press PTT: expect 'YSF VW transmit is not supported'.",
        "Every field reads back after a save, the P25 NAC, NXDN RAN and YSF DG-ID go out as set, VW is refused with its reason, and no transmission happens without a hand on the PTT.",
        "galena-chmode-tx-1231: per-mode transmit fields",
    ),
    BenchCheck(
        "G18",
        "The companion repeater list, nearest first",
        false,
        "Open the Companion's repeater list and import a RepeaterBook CSV: expect US 2 m and 70 cm rows nearest first and a skipped count naming the first out-of-band row. Import a CHIRP CSV and compare (one without Latitude and Longitude leaves its rows unpositioned, in name order). Import a file with no usable row: expect a refusal and the saved list unchanged. Type a position out of range: expect a refusal; a row with bad coordinates stays in the list and follows the positioned rows. Read the radio's own position over the cable and check the order again.",
        "The nearest-first order is right (a CHIRP file without positions orders by name), out-of-band rows are counted and not shown, a bad file leaves the saved list alone, and nothing reaches the radio.",
        "galena-repeater-list-1231: the companion repeater list, nearest first",
    ),
    BenchCheck(
        "G19",
        "Bench telemetry read and clear",
        false,
        "Connect the cable and open the Companion Bench screen. Tap Read before then Read after on any card: both records show and the diff names only the fields that changed. Power off and on, then Read after again: resets up by one and cause 1. Send v c from a serial console, then Read after: resets 0. Clear and read twice more: resets stays 0 and uptime keeps counting. Compare the stack low water between the first and last read: no higher than the first.",
        "Every field reads back, a power cycle raises the reset count, the clear zeroes it, and nothing keys a transmitter.",
        "galena-bench-telemetry-1231: bench telemetry read and clear",
    ),
    BenchCheck(
        "G20",
        "A user-loaded voice codec module",
        true,
        "With the slot empty, power on and open Settings > DMR & digital > Voice codec: the name is none and the status is none; key a digital voice mode and PTT refuses. Load a module with the flasher or the offline web page (it keeps the slot's one backup first), power on and check the codec page shows the module's name and status loaded; power on with SK2 held and the status is skipped. With the module loaded, key a digital voice mode into a dummy load on an allowed frequency and confirm the call goes out. Choose Turn off until restart and key again: the refusal returns until the next restart.",
        "The module is used only when it is loaded and passes its self test, nothing transmits without one, and the transmit limits are unchanged.",
        "galena-codec-sideload-1231: a user-loaded voice codec module",
    ),
    BenchCheck(
        "G21",
        "Contacts pages and your own DMR contacts",
        false,
        "Open Contacts on a DMR channel: the built-in talk groups and your contacts appear in name order; OK on one uses it on the channel. # on a contact, change its name and ID, Back to save. * twice deletes, * once does not. P1 / P2 to the P25 page, # on a talk group, name it, Back. P1 / P2 to the RX lists page, OK on a list, # to add a talk group, 0 to name it, Back. Add 255 contacts: the 256th is refused and a duplicate ID is refused.",
        "The pages match the mode on a radio, and `sh tests/contacts_test.sh` and `./build/contacts_host` report 0 failed.",
        "galena-wavex-17-contacts: Contacts pages and your own DMR contacts",
    ),
    BenchCheck(
        "G22",
        "Connect Plus receive (experimental)",
        false,
        "Tune to a Connect Plus control channel and set Trunking to Con+ listen: the status line reads 'Con+ seen, not decoded'. Read the bench capture (cable command w) and note messages seen, per-opcode counts, and the CRC good/bad split. Fill the LCN plan from a real capture, set Con+ follow, and read the capture after a grant: the last grant's LCN, timeslot, source and group, and the follow switch.",
        "Listen mode camps and counts without following, the CRC good/bad split is recorded, and a mapped grant is followed only with the follow switch on; nothing transmits.",
        "galena-n2ugs-takes: Connect Plus receive (experimental)",
    ),
    BenchCheck(
        "G23",
        "The channel TX NAC and RAN on the air",
        true,
        "On a P25 channel set TX NAC to 0 and key into a dummy load at the lowest power while a second receiver listens: expect NAC 0; set FFF and expect FFF. On an NXDN and an NXDN96 channel set TX RAN to 0 then 63 and key: expect RAN 0 and 63 on the second receiver's call display. With the channel's RAN at 0 (Any) and TX RAN at Same: expect the Settings > Digital RAN, not 0; set TX RAN to 0 by hand and key: expect 0. With the channel's NAC at F7E (Any) and TX NAC at Same: expect the setting, not F7E; set TX NAC to F7E by hand and key: expect F7E.",
        "The channel's own field goes out as set, the limits hold, a wildcard receive value never goes out by accident, and nothing transmits without a hand on the PTT.",
        "galena-chtx-1231: the channel TX NAC and RAN on the air",
    ),
    BenchCheck(
        "G24",
        "The loaded street map",
        false,
        "Load a made-up .n2map through the offline web page, answering the area check and the save prompt. Open the APRS map: streets appear at 1 km and 5 km. Unplug the cable partway through a second load: no map is shown and every other app still works. Check the read-back area over the cable and compare it with the file.",
        "The loaded map draws without transmitting, an interrupted load leaves no half map, and another firmware overwriting the area only removes the map.",
        "galena-n6-street-map: the loaded street map",
    ),
    BenchCheck(
        "G25",
        "DMR chats",
        true,
        "On a DMR channel open MESSAGES > Chats, open a chat, type a text and press OK into a dummy load at the lowest power on an allowed frequency while a second receiver listens: expect the text on its call display, to the person or talk group the chat is with. Send with no DMR channel: expect a refusal and the text left typed. Have a transmission fail: expect Not sent, and no second attempt after leaving and coming back. Type a text and leave with Back without OK: expect nothing sent.",
        "A chat sends once on the channel in use, a failed send stays Not sent and is never repeated, and nothing transmits without OK in the chat.",
        "galena-chats-0101: DMR chats",
    ),
    BenchCheck(
        "G26",
        "The saved street-map area in a backup",
        false,
        "Open an older backup with no street-map part: it says so and no saved area file appears. On a radio holding a map, tap Read and save the street-map area: the screen names the map and writes galena-street-area.bin, which the offline web page accepts for put-back with the same bytes. Back up again: the bundle carries the 0x748000 part and reads back the same. Unplug during a load and start another: no half map is shown.",
        "A bundle without a map still opens and says so, the saved file and the backup part hold the exact area bytes, and a cut transfer leaves no half map marked good.",
        "galena-n6-street-map-backup: the saved area in a backup",
    ),
    BenchCheck(
        "G27",
        "DMR+ reflectors and Quick settings",
        true,
        "Hold SK2 on a DMR channel: expect Quick settings with Talk group, Timeslot, Color code and More settings. OK on Timeslot changes it on this channel and Home shows the new slot; # puts back the channel's own. Pick another channel and back: the channel's own again. On a P25 channel type a talk group and OK: Home shows it until another channel is picked. On an FM channel with a split OK on Repeater toggles reverse. Then open Tools > Reflectors on a DMR channel or VFO, OK on DMR+ reflector, type 4370 and OK into a dummy load at the lowest power while a second receiver listens: expect the private call to 4370 (or the prefixed number) and the reflector row showing 4370. OK on Unlink (4000) and Link status (5000). Step Gateway prefix: None, 1, 2 ... 9, None, and the M17 Talk to row keeps its own bit.",
        "Quick settings changes the channel in use and # restores it, and a DMR+ link sends the short private call with the prefix, with nothing keyed on air by the agent.",
        "galena-wavex-17-rest-0101: DMR+ reflectors and Quick settings",
    ),
    BenchCheck(
        "G28",
        "The radio's clock and 6.25 kHz digits",
        false,
        "With no battery clock, power on and open Clock: expect the GPS time when it has one and none before; the seed refuses a missing, stopped or invalid clock. Set the time by hand with its date (Clock, Down, ten digits), power off and on: expect the typed time kept from the radio's own clock; a hand-set time with no date still goes back to the GPS. Open Clock and press Up: expect the GPS time and the radio's clock compared; OK while the GPS has the time reports Radio's clock set, and a power cycle keeps it. Tune to 446.10625 MHz: expect 446.10625, not 446.1062; tune to 446.103125: expect 446.103125.",
        "The RTC seeds the clock at power-on, the GPS takes over, OK writes the GPS time to the RTC, a 6.25 kHz frequency shows its 10 Hz digits, and nothing transmits.",
        "galena-wavex-17-clock-0101: the radio's clock and 6.25 kHz digits",
    ),
    BenchCheck(
        "G30",
        "Unattended transmitters work on FM only",
        true,
        "On a DMR, P25, YSF, M17 and D-STAR channel, turn on each unattended sender: the APRS emergency signal (Setup, Emerg. signal: beeps, Morse or open microphone), the Morse app's send (#), the CW beacon (Morse app, Down), the fox and ARTS. Expect each to be refused with the reason on screen and no carrier into the dummy load; the APRS position still goes out over DMR once a minute. On an FM channel the same four still key.",
        "No digital talk group is keyed by any of the four, the screen says why, the position over DMR still goes out, and FM still keys.",
        "galena-wavex-18-fixes: apps key only FM",
    ),
    BenchCheck(
        "G31",
        "Newer RF section FM transmit audio",
        true,
        "Read the RF section (Tools > Diagnostics or the Radio check's chip id): 0x4829 is the newer section B. On that radio, key FM into a dummy load and listen on a second receiver: the audio is clear, not muffled. On the classic section A (0x4819) the behaviour is unchanged.",
        "FM transmit audio is clear on the newer RF section, with no muffled audio, and the classic section is unchanged.",
        "galena-wavex-18-fixes: the newer RF section's FM transmit audio",
    ),
    BenchCheck(
        "G38",
        "TETRA reception on one channel",
        false,
        "Use a wired test source and a shielded receiver. Note the current channel and mode. Open Tools > TETRA receive. Feed a generated trunked signal, then press OK and feed a direct call. Check both RF sections at 25 kHz IF, the measured rate near 32 kHz, the change in mean at +1 kHz (about 1,200 counts), polarity with # and response through 9 kHz. Check the network and call IDs against the source. Watch Lost during redraws and after a gap. Check the stack low mark. Press Back and verify the original channel, mode and normal 8 kHz reception.",
        "Both modes decode the test IDs without audio or transmission. Lost stays at zero during normal redraws. After a gap the receiver resynchronizes. The stack retains headroom and the old receiver works on exit.",
        "galena-n2ugs-tetra: fixed-channel reception",
    ),
    BenchCheck(
        "G32",
        "M17 and D-STAR audio, text and deviation",
        true,
        "Receive an M17 call and let it end, then a D-STAR call: expect the speaker to go quiet within a fraction of a second at the end, and the next call to play from its first frame. Receive a D-STAR call that sends a text message: expect the whole text in the inbox under the caller shown as CALL/SUFX; a text started mid-call has its out-of-order blocks dropped. Open Tools > Radio check and press 8: expect the D-STAR TX deviation to step 1000, 1100, 1200, 1300, 1400 Hz and the screen to show the trimmed value. Key a D-STAR call into a dummy load at the lowest power on an allowed frequency while a hotspot shows the BER: expect the cleanest link at 1000 Hz.",
        "The speaker shuts when an M17 or D-STAR call ends, the D-STAR text and CALL/SUFX are whole, and the deviation steps and is kept, with nothing keyed on air by the agent.",
        "galena-wavex-18-dstar-audio-0101: M17 and D-STAR audio, text and deviation",
    ),
    BenchCheck(
        "G34",
        "Faster scan and the CTCSS tail",
        true,
        "Start a scan on a quiet zone: expect about 20 ms a channel and Home naming the channel as it goes. Back while searching: expect the channel the scan started on; start again, stop on a signal, Back: expect it to stay. On an FM channel open Channels, # to edit, step CTCSS tail through 180, 120, 55 Hz and Off, Back to save. With a tail set, key the channel into a dummy load on an amateur band while a second receiver listens: expect its squelch to close on the tail (a reverse burst for 180 or 120, a 55 Hz tone for 55 Hz). Set Off and key again: expect no tail. Receive a strong station whose CTCSS tone stops while its carrier stays: expect this radio's speaker to shut as soon as the tone goes.",
        "The scan is about 20 ms a channel and Home names it, stopping a searching scan returns to its start, a second receiver hears the CTCSS tail and Off is unchanged, and a received tone going shuts the speaker at once.",
        "galena-n2ugs-scan-tones-0101: faster scan and the CTCSS tail",
    ),
    BenchCheck(
        "G35",
        "P25 caller names and patches",
        true,
        "Receive only unless a step says it keys. On a local P25 Phase 1 channel listen to a call whose radio sends its name in the low speed data: expect the name in place of the caller ID on Home and in the P25 app, from a late entry or a repeater too, and the ID when no name or eight spaces is sent. On a P25 Phase 1 control channel whose patch (supergroup) holds the channel's talk group, expect the supergroup's call to be followed as the member; a patch that does not hold it is not followed, and a grant to the member ends the patch. Into a dummy load at the lowest power on an amateur band, on a stored P25 channel whose editor row Send name is On (off by default), key by hand while a second radio listens: expect our name in place of the ID, and no name with the row Off.",
        "A received caller's name replaces the ID, a patch holding the channel's talk group is followed, and the channel's Send name row sends our name into the load.",
        "galena-p25-names-0101: P25 caller names and patches",
    ),
    BenchCheck(
        "G40",
        "WaveX 1.8 first pieces",
        false,
        "On a channel with a talk group, watch Home through a scan and a dual-watch look at side B: expect the same channel's talk group. Start a call and let side B hear something: expect the receiver to stay on the call; end it and expect dual watch back. With a second receiver on side B's channel, expect B to open on its own squelch, not side A's. The unattended senders' FM-only refusals are G30. A timed APRS beacon on DMR: expect positions a minute apart, the emergency every minute, and Share GPS only after your own voice. Scan or run dual watch: expect no speaker clicks. A trunked P25 call before its link control: expect silence for three frames, then voice if nothing is said. Clock, Down, ten digits, OK, power off and on: expect the typed time kept. After a PC read, let the screen darken and press a key: expect the picture back. Receive a text, power off and on: expect it in MESSAGES, the pages back, and a text going out to read Not sent.",
        "The channel in use keeps its talk group, a call holds dual watch, side B keeps its own squelch, DMR positions are a minute apart, no speaker clicks, an encrypted trunked call stays silent until its link control speaks, a hand-set time survives power-off, a dark screen wakes, and the received texts come back.",
        "galena-wavex-18-first-0101: WaveX 1.8 first pieces",
    ),
    BenchCheck(
        "G33",
        "The digital microphone level",
        true,
        "On a DMR channel into a dummy load at the lowest power on an allowed frequency, key by hand and speak a steady tone at a normal level: read the deviation on an outside meter, about 6 dB below the 1.7 level, and a loud shout clean, not harsh. Repeat on YSF and NXDN: the same 6 dB drop. On a P25 channel: expect the deviation unchanged from 1.7 (+12 dB).",
        "DMR, YSF and NXDN voice sits 6 dB below 1.7 and stays clean on a shout, P25 is unchanged, and nothing here keys the transmitter by itself.",
        "galena-wavex-18-mic-0101: the digital microphone level",
    ),
)

/** Every card on the bench, the three backup checks first. */
val allChecks: List<BenchCheck> = backupChecks + benchChecks

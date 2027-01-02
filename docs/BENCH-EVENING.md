# One evening on the bench

An ordered walk through [BENCH-TESTS.md](BENCH-TESTS.md) for one radio in one sitting. Each phase
below keeps whatever is attached to the radio, so a thing is connected once and not twice: nothing,
then the USB cable, then the dummy load (the cable stays on), then a second radio, then the antenna
for receive only. Every id here is a card on the Companion's Bench screen (`Bench tests`), with its
own steps, pass line, mark buttons, note field and, once the three backup checks are Pass, a
telemetry before/after pair.

Tap **Read before** at the start of a phase and **Read after** at the end of it. The screen writes
the difference in plain words and keeps it in `galena-bench.json`, so you need not copy numbers down.
Each step names the field that proves it by itself. If the screen says "This firmware has no bench
record", the firmware predates `v` (docs/BENCH-TELEMETRY.md).

Do the three backup checks first. A bench session on a radio with no verified backup is not worth
running, and every other card stays disabled until they are Pass.

## Nothing attached

The radio is powered on the bench with no antenna, no cable and nothing else.

- **G16** Open one of your own channels (`#` in Channels) and step Mode with P2 around the whole
  ring. Expect the rows to change with the mode and the field in use to stay on Mode where it can.
  Telemetry: none, nothing is attached.
- **G16** On a YSF channel check Voice, DG-ID TX, DG-ID RX and Room; on M17 check CAN, Hear, Talk to
  and Reflector; on D-STAR check Route, To (UR) and Reflector. Expect each mode's own rows.
  Telemetry: none.
- **G16** Type a value on a stepping row (P25's NAC, in hex) with OK, press Back to save, reopen.
  Expect the saved value on the next visit. Telemetry: none.
- **G17** On a P25 channel step TX NAC once from `Same` to a value of its own, Back, reopen. Expect
  TX NAC to read the new value and NAC to keep its own. Telemetry: none.
- **G17** On an NXDN channel step TX RAN once from `Same`, Back, reopen. Expect TX RAN to read the
  new value and RAN to keep its own. Telemetry: none.
- **G17** On a YSF channel set DG-ID TX, DG-ID RX and Room, Back, reopen. Expect all three to read
  back and Voice to read Default (the radio's YSF default, DN unless changed). Telemetry: none.
- **G21** Open Contacts on a DMR channel. Expect the built-in talk groups and your contacts in name
  order. OK on one: the channel's talk group changes and Home shows it. Telemetry: none.
- **G21** `#` on a contact, change its name and ID, Back to save. Expect it in its new sorted place.
  `*` twice deletes it, `*` once does not. Telemetry: none.
- **G21** P1 / P2 to the P25 page, `#` on a talk group, name it, Back. Expect the name in Contacts
  and on the P25 channel's talk group row. Telemetry: none.
- **G21** P1 / P2 to the RX lists page, OK on a list, `#` to add a talk group, 0 to name the list,
  Back. Expect the list's groups and name. Telemetry: none.
- **G21** Add 255 contacts. Expect the 256th refused with a clear message and a duplicate ID refused.
  Telemetry: none.
- **G15** Settings > Zones & region > Region: set Region 2. Tune the VFO to 144.100 MHz FM and look at Home: expect
  the note `CW / SSB / weak signal segment` / `Not for FM voice in Region 2` once. Telemetry: none.
- **G15** Tune to 146.520 MHz FM: expect no note. Set a digital mode on 144.390 MHz: expect the data
  segment and `Not for digital voice`. Telemetry: none.
- **G05** On the PC, read a codeplug from a real DM-32UV with the stock CPS, save it as a `.data`
  file and run `make cps-show FILE=<file>.data`. Expect the printed names, frequencies, mode, color
  code, time slot and zones to match the CPS. Telemetry: none, the radio under test is not attached.
- **G05** Try a file of the wrong size and a file saved for another model. Expect a refusal and a
  non-zero exit, no crash. Telemetry: none.
- **G27** Hold SK2 on a DMR channel (the default on a new radio; Settings > Keys > SK2 hold). Expect
  Quick settings: Talk group, Timeslot, Color code, More settings. OK on Timeslot changes it on this
  channel and Home shows the new slot. # puts back the channel's own. Pick another channel and back:
  the channel's own again. Telemetry: none.
- **G27** Hold SK2 on a P25 channel: expect Talk group (Group) and More settings. Type a talk group and
  OK: Home shows it and it stays until another channel is picked. Hold SK2 on an FM channel with a
  split: expect Repeater and More settings; OK toggles reverse and Home hears the input frequency.
  Telemetry: none.

## Cable attached

Plug in the USB programming cable. Leave it plugged in for the next phase too.

- **BK01** Tap Back up DM-32 flash and wait for Backup saved. Expect a backup record with its
  SHA-256 and byte count. Telemetry: `uptime` proves the session, `batt` the supply.
- **BK02** Open the saved backup and confirm its SHA-256 and size match the record. Expect the
  backup to reread clean. Telemetry: `uptime` advances.
- **BK03** Read the restore steps in the flasher docs and name the backup to restore. Expect the
  steps read and the backup named. Telemetry: none.
- **G19** Tap Read before, then Read after, on any card. Expect both records and a diff naming only
  the fields that changed. Telemetry: this is the baseline read.
- **G19** Power the radio off and on, then Read after again. Expect `resets` +1 and `cause` 1
  (power-on). Telemetry: `resets` and `cause` prove the power cycle.
- **G19** Send `v c` from a serial console, then Read after. Expect `resets` 0. Telemetry: `resets`
  proves the clear.
- **G19** Clear and read twice more. Expect `resets` to stay 0 and `uptime` to keep counting.
  Telemetry: `resets` stays 0, `uptime` advances.
- **G00** Save an image with tools/dm32-backup.html or the flasher's backup, then read it with CHIRP.
  Expect the same channel names, frequencies, zones and digital mode (FM, DMR, NXDN, P25 or DV) the
  radio's menu shows; CHIRP carries no color code, time slot or talk group.
  Telemetry: none, the cable carries the read.
- **G00** Change one channel in CHIRP, write it back and read it again. Expect only that page to be
  written and the change to read back the same. Telemetry: none.
- **G00** Write the same image twice. Expect the second run to write nothing. Telemetry: none.
- **G00** Unplug the cable partway through a write. Expect `errors.RadioError` naming the page, not
  an `OSError`, and the radio's display unchanged. Telemetry: `resets` does not move; the radio did
  not restart.
- **G00** Try a radio that is not a DM-32. Expect a refusal after `PSEARCH` with nothing written.
  Telemetry: none.
- **G18** Open the Companion's repeater list and import a RepeaterBook CSV. Expect US 2 m and 70 cm
  rows nearest first and a skipped count naming the first out-of-band row. Telemetry: none, the
  list lives on the phone.
- **G18** Import a CHIRP CSV and compare, then read the radio's own position over the cable and check
  the order again. Expect the same rows in the same order; a CHIRP file without Latitude and Longitude
  leaves its rows unpositioned, in name order. Telemetry: none.
- **G18** Import a file with no usable row, and type a position out of range. Expect a refusal that
  leaves the saved list unchanged. Telemetry: none.

## Dummy load attached

Put the antenna port on a dummy load at the lowest power on an amateur band. The cable stays attached,
so the telemetry before/after pair still works for every card in this phase.

- **G01** Key by hand into the load and read the deviation on an outside meter; the radio reports none.
  Expect the limiter's ceiling (`src/mbe/miclimit.h`, about -1.4 dBFS) to hold the mic peaks and so the
  deviation. Telemetry: `batt` falls slightly and `uptime` advances; `resets` and `crashes` stay put.
- **G10** With hands-free (VOX) on, transmit and release five times and speak after each. Expect
  hands-free to key the radio every time. Telemetry: `resets` stays put.
- **G10** If Radio check counts a synthesizer miss, listen on the same channel right after it.
  Expect the audio as before the miss. Telemetry: none beyond the counters you already read.
- **G10** Try a text burst where sending is not allowed, then PTT on a disallowed digital voice
  channel. Expect the radio to refuse both. Telemetry: none.
- **G11** Key the radio on the APRS frequency into the load so another station holds the channel,
  then send a `?APRS?` query from another radio. Expect the answer to retry about every 5 s while
  busy. Telemetry: `uptime` advances; `crc_bad` may rise if a frame arrives bad.
- **G11** Key off and hold the channel busy for more than 60 s. Expect the answer within about 5 s
  of the clear, then no retry after 60 s. Telemetry: `uptime` advances.
- **G15** Key the PTT on 144.100 MHz into the load. Expect the same two band plan lines while the
  radio still transmits. Telemetry: `batt` falls, `resets` stays put.
- **G16** On a YSF channel set Voice to VW and press PTT. Expect `YSF VW transmit is not supported`.
  Set it back to DN and PTT behaves as it did. Telemetry: `resets` and `crashes` stay put.
- **G20** Load a module with the flasher or the offline web page (it keeps the slot's one backup
  first), power on and check the codec page shows the module's name and status loaded. Key a digital
  voice mode into the load on an allowed frequency: the call goes out. Choose Turn off until restart
  and key again: the refusal returns until the next restart. Telemetry: `batt` falls, `resets` and
  `crashes` stay put.
- **G27** On a DMR channel or VFO open DIGITAL > Reflectors, OK on DMR+ reflector, type 4370 and OK into
  the load at the lowest power while a second receiver listens. Expect the private call to 4370 (or the
  prefixed number with a Gateway prefix set) and the reflector row showing 4370. Telemetry: `crc_bad`
  rises with the digital frames.
- **G27** OK on Unlink (4000) and Link status (5000): expect the private call with the prefix, and the
  row clearing on unlink. Step Gateway prefix: expect None, 1, 2 ... 9, None, and the M17 Talk to row
  keeping its own bit. Telemetry: `crc_bad` may rise.
- **G32** On a D-STAR channel open Tools > Radio check and press 8: the D-STAR TX deviation steps
  1000, 1100, 1200, 1300, 1400 Hz and the screen shows the trimmed value. Key a D-STAR call into the
  load at the lowest power on an allowed frequency while a hotspot shows the BER: expect the cleanest
  link at 1000 Hz. Telemetry: `crc_bad` proves the digital frames.

## Second radio

The dummy load stays on for the G17 transmit checks, so a second handheld can listen to what goes
out; take it off for the receive checks below, where the second handheld is the signal source. Keep
it close by or through an attenuator. Never radiate on a band neither radio is licensed for.

- **G17** With the dummy load still on, key the subject's P25 channel at the lowest power while the
  second receiver listens. Expect the TX NAC you set on its call display. Telemetry: `batt` falls,
  `uptime` advances.
- **G17** Do the same on an NXDN and an NXDN96 channel. Expect the TX RAN you set on the second
  receiver's call display. Telemetry: `crc_bad` rises with the digital frames.
- **G23** P25 limits: set TX NAC to 0, key into the load, and expect NAC 0 on the second receiver;
  set FFF and expect FFF. Telemetry: `batt` falls, `uptime` advances.
- **G23** NXDN limits: set TX RAN to 0 then 63 on an NXDN and an NXDN96 channel, keying into the load:
  expect 0 and 63. Telemetry: `crc_bad` rises.
- **G23** With the channel's RAN at Any (0) and TX RAN at Same, key: expect the Settings > DMR & digital
  RAN, not 0. Set TX RAN to 0 by hand and key: expect 0. Telemetry: none.
- **G23** With the channel's NAC at F7E (Any) and TX NAC at Same, key: expect the Settings > DMR & digital
  NAC, not F7E. Set TX NAC to F7E by hand and key: expect F7E. Telemetry: none.

- **G03** Tune a steady FM carrier with a CTCSS tone from the second radio and listen 30 s on
  section A and B. Expect clean audio with no buzz building after about 2 s. Telemetry: none.
- **G03** Move the carrier 1.5 kHz and then 3 kHz off frequency, then lower it to a just-open
  squelch. Expect the audio as clean as on frequency and no more weak-signal drops. Telemetry: none.
- **G03** Switch to AM and back to FM, then to DMR and back. Expect AM and DMR unchanged and FM clean
  again. Telemetry: `crc_bad` may rise in DMR.
- **G04** Receive the same weak FM station for a minute with dual watch off and on. Expect no
  dropouts that a noise spike would cause. Telemetry: none.
- **G04** When the other station unkeys, expect the audio to close within about a quarter of a second
  with no long noise burst. Telemetry: none.
- **G04** On an empty channel at squelch 1, expect no more false opens than before. Telemetry: none.
- **G04** Key the second radio on side A's frequency just as a look at side B is due. Expect the call
  to play without a gap and side B not to be visited during it. Telemetry: none.
- **G09** On a strong FM channel unkey and let the signal stop. Expect the audio to shut at once.
  Telemetry: none.
- **G09** On a weak station at the same squelch, unkey: expect the audio to hold briefly and then
  stop, as before. Telemetry: none.
- **G09** Scan over a DMR channel. Expect the squelch to open with no 4FSK pop or buzz. Telemetry:
  `crc_bad` proves frames were heard.
- **G09** Dual-watch a digital channel on side B and enter B. Expect the look at B to be silent and
  entering B to play its audio. Telemetry: `crc_bad` may rise.
- **G12** Turn on Settings > DMR & digital > Decoders and feed a known MDC-1200 PTT ID burst from
  the second radio's speaker beside the radio. Expect Home to show `MDC` and the four hex digits.
  Telemetry: none.
- **G12** Press `*` in Signals and return to Home. Expect the old ID to disappear. Feed a single
  burst with a different ID and check Home shows the new ID on its next refresh. Telemetry: none.
- **G06** Stop scanning and turn off call following, tune the test channel, open DIGITAL > P25
  trunking and press 6 for Monitor only. Supply system and site information and a voice grant from
  the second radio. Expect the identifiers and counts to be right and the receiver to stay on the
  original frequency. Telemetry: `crc_bad` may rise.
- **G06** Remove the signal for six seconds with a second system in the list, then restore it.
  Expect loss to be reported, the receiver to stay put and the counters to advance again. Telemetry:
  none.
- **G06** Press 6 to exit, then 0 to follow calls. Expect the receiver to wait for a new grant.
  Telemetry: none.
- **G17** With the dummy load still on, key the subject's YSF channel at the lowest power while the
  second receiver listens. Expect the DG-ID you set on its YSF call display. Telemetry: `crc_bad`
  rises with the digital frames.
- **G35** With the dummy load on, set a stored P25 channel's **Send name** row to On, key at the
  lowest power and listen on the second radio: expect our name in place of the ID, and no name with
  the row Off. Take the load off and receive a P25 Phase 1 call whose radio sends its name in the
  low speed data: expect the name in place of the ID on Home and in the P25 app, and the ID as
  before when no name or eight spaces is sent. On a trunked P25 Phase 1 control channel whose patch
  holds the channel's talk group, expect the supergroup's call to be followed as the member.
  Telemetry: `crc_bad` proves frames arrived.

## Antenna, receive only

Take the second radio away and put the antenna on. Nothing in this phase keys the transmitter.

- **G02** On a local amateur DMR repeater, listen to a call from a station that sends a talker
  alias. Expect the alias on Home in place of a bare ID when the database has no name for it.
  Telemetry: `crc_bad` proves digital frames arrived.
- **G02** Try senders with different alias formats (7-bit, ISO 8859, UTF-8, UTF-16). Expect plain
  text and one `?` for each character outside ASCII. Telemetry: `crc_bad` may rise.
- **G02** Listen to a call that sends GPS Info with your own fix on. Expect the sender's distance
  and direction after the name. Telemetry: `satfix` proves your own GPS fix.
- **G02** Listen to a call with no alias and no GPS Info. Expect the screen as before. Telemetry:
  none.
- **G07** Receive one real call per mode on each RF section (M17, NXDN 4800, NXDN 9600, D-STAR).
  Expect the callsigns and the voice from the first voice frame, and intelligibility no worse than
  the previous image at the same signal level. Telemetry: `crc_bad` proves frames were decoded.
- **G07** For M17, catch a call that starts while you are listening. Expect the source and
  destination callsigns as soon as the LSF frame arrives. Telemetry: `crc_bad` may rise.
- **G07** For NXDN 9600, listen to a weak call at the edge of intelligibility. Expect more of the
  call to decode than before and no new noise or buzz. Telemetry: `crc_bad` counts the bad ones.
- **G07** For D-STAR, catch a call that starts while you are listening. Expect the header at once
  and the first voice frame to play. Telemetry: `crc_bad` may rise.
- **G07** Leave each mode on noise alone. Expect no callsign, no voice and no call started.
  Telemetry: `crc_bad` stays put.
- **G08** Compare builds with and without the highway layer. Record the untouched stack bytes, set
  a fix at 39.955 N 75.165 W, open the APRS list and press 0. Expect roads inside the circle and
  readable symbols and calls. Telemetry: `stack` low water proves the render path ran; `satfix`
  proves the fix.
- **G08** Repeat at 39.955 N 75.150 W and record video of 30 changes between 1 km and 2 km. Expect
  the frame rate and worst delay to be no worse. Telemetry: `stack` low water.
- **G08** Repeat with a full station list for five minutes. Expect the lowest untouched stack and
  any warning recorded, and no restart. Telemetry: `resets` stays put, `stack` low water is the
  number to compare.
- **G08** Check Group radar, a missing fix, a distant fix and the coverage edges. Expect no roads or
  credit where there should be none. Telemetry: none.
- **G13** Tune a station with RDS. Expect the programme type, TP or TA and the RT+ artist and title
  to match what the station broadcasts. Telemetry: none.
- **G13** With no GPS fix, wait for an RDS clock time and open CLOCK. Expect "From FM radio (RDS)"
  as the source and the right time. Telemetry: `satfix` proves you had no GPS fix.
- **G13** Let an alternative frequency station fade for about four seconds. Expect the AF toast, a
  two-second hold and a return if the PI is another station. Telemetry: none.
- **G14** Receive an M17 call whose LSF carries a GNSS position. Expect the decoder to take it from
  the first LSF and a later position to replace it. Telemetry: `crc_bad` proves frames were read.
- **G14** Receive a call whose LSF carries a text message, whole or in blocks in any order.
  Expect the text assembled block by block and read whole only when the last block arrives.
  Telemetry: `crc_bad` may rise.
- **G14** Receive a call whose TYPE marks the payload encrypted. Expect no text and no position.
  Telemetry: none.
- **G14** End a call mid-text. Expect the half-received text to be dropped while a finished text
  and position stay. Telemetry: none.
- **G22** Tune to a Connect Plus control channel and set Trunking to Con+ listen. Expect the status
  line "Con+ seen, not decoded" and the capture (cable command `w`) counting messages by opcode with
  the CRC good/bad split. Telemetry: `crc_bad` may rise; the split answers whether the FID 0x06 mask
  is the ETSI `0xA5A5`.
- **G22** Fill the LCN plan from a real capture, set Con+ follow, and read the capture after a grant.
  Expect the last grant's LCN, timeslot, source and group, and the follow switch; the unmapped LCN
  shows when the LCN is not in the table. Telemetry: none.
- **G36** Tune to a Capacity Plus rest channel and set Trunking to CP listen. Expect the status line
  "CP seen, not decoded" and the capture (cable command `w`, magic `GTC2`) counting messages, calls
  and unmapped repeaters. Set CP follow and listen through a call: expect the receiver to follow the
  rest channel, follow a listed call whose talkgroup passes the filter, and come back to the rest.
  Read the capture's rest LSN, call LSN, slot and talkgroup. Telemetry: `crc_bad` proves frames were
  heard; nothing transmits.
- **G37** Tune to an XPT repeater and set Trunking to XPT listen. Expect the status line
  "XPT seen, not decoded" and the capture (`GTC2`) counting messages and the free repeater taken as
  the rest. Set XPT follow: expect the receiver to wait on the free repeater, follow a listed group
  call whose talkgroup passes the filter, and come back to the free repeater. Telemetry: `crc_bad`
  proves frames were heard; nothing transmits.


- **G24** With the cable on, load a made-up street map through the offline web page (answer the area
  check and the save prompt). Open the APRS map at 1 km and 5 km: expect streets. Unplug partway
  through a second load: expect no map and every other app working. Then start a Companion load
  and unplug half way: expect no map, every other app working and a second load working. Telemetry: none.
- **G25** On a DMR channel open MESSAGES > Chats, open a chat, type a text and press OK into the load
  at the lowest power on an allowed frequency while a second receiver listens. Expect the text on its
  call display, to the person or talk group the chat is with. Telemetry: `crc_bad` rises with the
  digital frames; nothing transmits without OK in the chat.
- **G26** Open an older backup with no map part: expect it to say so and no saved area file. On a radio
  holding a map, tap Read and save the street-map area: expect the name, size and CRC, and a file the
  web page's put-back accepts byte for byte. Back up again: expect the 0x748000 part in the bundle.
  Telemetry: none.
- **G28** With no battery clock, power on and open Clock: expect the GPS time when it has one and none
  before. Set the time by hand with its date (Clock, Down, ten digits), power off and on: expect the
  typed time kept from the radio's own clock; a hand-set time with no date still goes back to the
  GPS. Open Clock, Up, OK while the GPS has the time: expect Radio's clock set, and a power cycle
  keeps it. Tune to 446.10625 MHz: expect 446.10625, not 446.1062.
  Telemetry: none.
- **G40** WaveX 1.8 first pieces, all receive-only. Watch Home through a scan and a dual-watch look:
  expect the same channel's talk group. Start a call: expect dual watch to stay on it. Side B opens on
  its own squelch. On a DMR channel the Morse CW beacon, fox, ARTS and APRS emergency say Needs an FM
  channel and key nothing. A timed beacon on DMR: positions a minute apart, the emergency every
  minute, Share GPS only after your own voice. No speaker clicks in scan or dual watch. An encrypted
  trunked P25 call is silent until its link control says. A hand-set time with a date survives
  power-off. After a PC read a dark screen wakes on a key. Received texts and pages come back after
  power-off; a text going out reads Not sent.
  Telemetry: none.
- **G41** With a made-up 8,976-byte voice container, back up and write it from the web page or the
  app: expect a read-back compare, Settings > DMR & digital > Voice codec to show Voice tables present; on Remove
  expect the three sectors erased (the page says which of erase or restore happened) and none; a short,
  erased, wrong-version or bad-CRC file is refused with nothing written, and the 21 codec sectors keep
  every byte. With the user's own legally obtained voice tables loaded, open Tools > TETRA receive
  on a clear (unencrypted) call: expect speech (if it is garbled, the bit order is wrong). With no
  tables loaded, or on an encrypted call, expect silence. Telemetry: none.
- **G30** On an FM channel, turn on the APRS emergency signal (beeps, Morse, open microphone), the Morse
  app's send, the CW beacon and ARTS: expect each to key into the dummy load and stop. On a DMR, P25, YSF,
  M17 and D-STAR channel, turn the same four on: expect each refused with the reason on screen and no
  carrier, while the APRS position still goes out over DMR once a minute. Telemetry: none.
- **G31** Read the RF section (0x4829 is the newer section B, 0x4819 the classic A). On the newer radio,
  key FM into a dummy load and listen on a second receiver: expect clear audio, not muffled, on a wide and
  a narrow channel. On the classic radio expect the audio as before. Telemetry: none.
- **G32** Receive an M17 call and let it end, then a D-STAR call: expect the speaker to go quiet within
  a fraction of a second at the end, and the next call to play from its first frame. Telemetry: `crc_bad`
  proves the frames were read.
- **G32** Receive a D-STAR call that sends a text message: expect the whole text in the inbox under the
  caller shown as CALL/SUFX. A text started mid-call: the blocks out of order are dropped and the
  message is taken only when block 0 starts it again. Telemetry: none.
- **G39** On a YSF channel open DIGITAL > WIRES-X: P1 lists the node's rooms, P2 the FCS ones, Up types a
  name to search, OK connects, * disconnects; the room's ID is echoed and the status goes to Linked.
  Then hold SK1 or SK2 (Settings > Keys > SK1 hold or SK2 hold = PTT side B): expect side B keyed while held and side
  A back on release. Telemetry: none.
- **G34** Start a scan on a quiet zone: expect about 20 ms a channel and Home naming the channel
  as it goes. Back while searching: expect the channel the scan started on; start again, stop on a
  signal, Back: expect it to stay. On an FM channel open Channels, # to edit, step CTCSS tail through
  180, 120, 55 Hz and Off, Back to save. With a tail set, key the channel into a dummy load on an amateur
  band while a second receiver listens: expect its squelch to close on the tail. Set Off and key again:
  expect no tail. Receive a strong station whose CTCSS tone stops while its carrier stays: expect the speaker
  to shut as soon as the tone goes. Telemetry: none.
- **G33** On a DMR channel into a dummy load, key by hand and speak a steady tone: expect the deviation
  about 6 dB below the 1.7 level and a loud shout clean. Repeat on YSF and NXDN. On P25: expect it
  unchanged. Telemetry: none.

When every phase is done, tap **Save results** to write `galena-bench-YYYYMMDD-HHMM.json` through
the file picker, or **Share** to send that same file through the Android share sheet. The same two
actions are on the **Report** screen as **Save text** and **Save JSON**. The JSON carries `format`
`galena-bench`, `version` 1, the app version and the time, the firmware version, and every mark, note
and telemetry before/after pair; a value that is not known is written `unknown`, never 0. The file
holds no radio serial, no contacts and no channel names, and nothing is sent by itself.

Keep the file, or send it to whoever works on the firmware.

- **G29** Open Tools > Ships AIS with the antenna on: expect the app to open on the AIS channel it keeps
  with its rate, P1 / P2 to step A, B and both in turn (Both retunes itself at the dwell), and OK to open a
  ship's detail, which keeps the ship when the list re-sorts and through a redraw (a toast coming or going);
  P1 / P2 changes channel without losing the ships, and a scan that was running starts again on leaving.
  Listen where ships transmit: expect their MMSIs and names, a position with its distance and direction, and
  the list in the order last heard. Leave with Back: expect the receiver as it was. Key PTT while it is open:
  expect a refusal and no transmission.
  Telemetry: none, nothing here transmits.
- **G38** On the wired bench, follow the fixed-channel TETRA check in BENCH-TESTS.md. Compare both modes with the generated signals, check the rate, drops and stack, then restore the previous receiver.
- **G46** Open Tools > Tone scan: a CTCSS tone stays named while someone talks over it, a DCS code reads the same on both RF sections and # turns it. Leave by OK, Back, PTT into a load, screen dark and a cable write, checking the channel and squelch each time.
- **G45** Follow the WaveX 1.8 receive and APRS check in BENCH-TESTS.md: APRS with dual watch or the saver,
  the weather card's gust and rain, key 9 dropping one station, an FM channel on 27 MHz, and the accented
  RDS letters. Telemetry: none.
- **G42** On an FM channel, turn the channel knob quickly while a busy page draws or settings save to
  flash: expect every click counted, no lost step. On the VFO several clicks make one retune after the
  first step. On an empty dPMR channel keys and the knob stay quick; on a dPMR call the call opens.
  Telemetry: none.
- **G43** Turn on Settings > Display & sound > Zone name: expect the zone above a channel name on
  Home, not on the VFO, while typing or on FM radio. On an FM signal the S-meter peak holds 2 s; in a
  digital call the level moves ten times a second. Hunt a 446.00625 MHz transmitter: expect the coarse
  50 kHz sweep and the fine passes, landing within 1250 Hz; 145.500 MHz lands exactly. On Home the
  frequency and clock digits line up in columns and no text is cut at a card edge. With a dummy load
  on, open Tools > Key test and press every key: each tile turns blue and no carrier goes out.
  Telemetry: none.
- **G44** Step APRS > Setup > Beacon and # in My beacon: one order both ways, never EMERGENCY, 7 and
  8 show 2 min, an unknown saved index is Off. Key a beacon time into a dummy load: expect the
  interval. Cycle Text quick texts: expect the Q codes and MY POSITION (grid and GPS position). Send
  MY POSITION to a DMR talk group in the load: expect it whole. A station card's type uses the full
  width. Telemetry: none.

- **G47** On a DMR channel start Tier III, Con+, CP follow or XPT follow: press PTT, send a text, a call
  alert, Share GPS, a gateway command, an APRS beacon and an emergency beacon: every road should say
  "Trunking: listen only" and nothing keys. Trunking off: PTT works again.

- **G48** Open SSTV, Pager, APRS, VOR, Freq counter, SSDV or Reflectors (Parrot on): note the
  channel and mode, leave by Quick settings (back returns to the app with its state open), SK2 =
  Scan, the FM button with FM on, and an incoming private call: expect the receiver as it was each
  time, and no parrot target left. Telemetry: none.

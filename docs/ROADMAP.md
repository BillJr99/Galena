# Galena Roadmap Status (2026-12-29)

One row per plan slice. `done` names the commit or file that proves it;
`open` means not started or incomplete; `deferred` means waiting for the
condition named in the row; `excluded` means deliberately not a
lane. `file:` paths exist in this tree.

The tables track 25 plan items and five ideas. Check the cited paths from the repository root.

| Slice | Status | Evidence and note |
| --- | --- | --- |
| G1-1 | open | upstream surveyed; no wavex-base tag in `git tag`, neutral identity and mirror still undecided |
| G1-2 | open | file:README.md file:NOTICE rebrand, caution banner and notice present; CREDITS.md, CONTRIBUTING.md and CHANGES-GALENA.md absent |
| G2-1 | open | file:tools/ci/gate.sh file:tools/ci/check_licenses.py file:.github/workflows/galena-ci.yml scripts and dispatch-only workflow present; ci.yml and galena-release.yml still carry push triggers |
| G2-2 | done | file:tests/tx_policy_test.c drives the real tx_policy_ok() and rf_tx_why() from src/rf.c: every band edge (144/148, 420/450, 136/174, 400/470), the 406.0-406.1 MHz distress band, the PRS pairs, the AIS channels, a marine channel, the listen-only and full-range installs, the TETRA and AIS owners, the PC-write flag, and a 500 Hz sweep for verdict/words agreement; the expected values come from the source comments and the law they cite |
| G2-3 | open | no backup or deploy scripts yet (tools/galena-backup.py absent) |
| G3-1 | done | file:tools/channels.html offline channel page with file:tools/galena/channels.mjs and file:shared/channels/channels.mjs (FORMAT.md, CHIRP import/export, pre-write backup, undo of reorder); companion editor under companion/app/src/main/java/com/billmongan/galena/companion/channels/; bulk delete with undo and DMR ID checks remain open (see I-2) |
| G3-2 | in progress | file:shared/backup/manifest.mjs manifest written by tools/dm32-backup.html and checked by the installer before its first write; a missing one warns and asks once more |
| G3-3 | in progress | file:tools/galena/offline-build.sh and file:tools/ci/check_offline_pages.py package dist/galena-<version>/web/ with a start page and SHA256SUMS; the APRS/POCSAG/SSTV view over the USB cable is still open |
| G4-1 | open | file:src/cal.c baseline only; no startup self-calibration |
| G4-2 | open | file:src/analog.c baseline only; no SSB receive expansion |
| G4-3 | open | related NXDN/P25 and DMR receive landings; audit, ports and loopback suite still open |
| G5-1 | deferred | AMBE voice: left out of this repository until the US patent on it ends, listed as May 2028; file:src/digivoice.h is where a codec would connect |
| G5-2 | deferred | Compatible open codec: deferred until the patent date in G5-1. In a host comparison on 2026-12-31 with four openly licensed speech samples, the IMBE core in file:src/mbe/ had a mean log-spectral distance of 8.25 dB and Codec 2 in file:src/c2/ had 9.78 dB (lower is closer to the original). An estimate puts a 49-bit front end for the IMBE core at 10 to 15 KB of flash. Reopen when the patent has ended and independent 49-bit test frames with matching audio are available; time it on the radio's processor before use |
| G6-1 | done | companion/ tree present: channel, backup, contact/log, net, message and update screens with tests (file:companion/app/src/main/java/com/billmongan/galena/companion/channels/ChannelEditorScreen.kt file:companion/app/src/main/java/com/billmongan/galena/companion/net/NetScreen.kt) |
| G6-2 | done | companion backup, channel (codeplug) and messaging screens present with tests; auto-update stays open (see G6-3) |
| G6-3 | open | no companion auto-update yet |
| G7-1 | open | file:src/chans.c has no AUTO detect mode |
| G7-2 | open | no P25 simulcast test yet |
| G7-3 | open | file:docs/BENCH-TESTS.md continuity tests and bench note landed; file:src/rf.c holds the squelch open for 12 polls (sq_over); no dual-watch check in analog.c, that check is in tests/dual_test.sh |
| G7-4 | excluded | folds into G4-1, not a separate lane |
| G7-5 | open | no receive-failure capture tool yet |
| G7-6 | open | file:src/extras.inc on-radio clone present; host settings profile and second settings sector absent |
| G7-7 | in progress | CHIRP driver `tools/chirp/galena_dm32.py` with tests and README: image files and the programming cable (fake link only) |
| G7-8 | open | no Morse decode or RSSI graph tests yet |
| G7-9 | open | no manual grant-channel entry yet |
| G7-10 | in progress | WaveX 1.7 (EA7JRS) FM RDS extras: PTY, TP / TA, RT+ artist and title, the clock time as a time source, EON traffic, and alternative frequencies tried when the signal is weak. file:src/rds.c file:src/ui.c file:tests/rds_test.c; bench steps file:docs/BENCH-TESTS.md; no radio check yet |
| G7-11 | in progress | WaveX 1.7 (EA7JRS) per-channel transmit settings in file:src/chmode.c: a P25 TX NAC, an NXDN TX RAN, a YSF TX DG-ID, WIRES-X room and DN / VW choice. On a channel the transmitter sends the channel's own field, else its receive value, except a receive Any (NAC F7E / RAN 0) which falls back to Settings > Digital so the wildcard is never sent by accident; an explicit field of that value does go out. On the VFO it sends Settings > Digital. chm_nac_send / chm_ran_send pick it, radio.c feeds p25tx and nxdntx, and file:tests/chtx_test.c decodes a whole transmission through src/p25.c and src/nxdn.c, last frame included, with NAC 0 / FFF and RAN 0 / 63. Bench steps G17 and G23 file:docs/BENCH-TESTS.md; no radio check yet |
| G7-12 | in progress | WaveX 1.7 (EA7JRS) M17 LSF META and GNSS read: the callsigns, CAN, the META text message and the GNSS position subtype of the LSF, in file:src/m17.c file:src/m17.h file:src/m17meta.c; host test file:tests/m17_meta_test.c; bench steps file:docs/BENCH-TESTS.md; no radio check yet |
| G7-13 | in progress | WaveX 1.7 (e57b8ac) DMR chats: the texts kept (file:src/dmr.c) as conversations, one per person (private) or talk group, newest first, the unread ones bright, in file:src/chats.inc. OK sends on the DMR channel in use (file:src/radio.c radio_text_send_to, the existing transmit path); one press is one transmission, no resend, and a failed send stays Not sent. Contacts' 0 and the Inbox's # open a chat. Host test file:tests/chats_test.sh; bench steps G24 file:docs/BENCH-TESTS.md; no radio check yet |
| G7-14 | in progress | WaveX 1.7 (remko janse, PR #153) Quick settings: SK2 held (the default on a new radio) opens a short Settings page with the channel's own talk group, timeslot and colour code (P25 / NXDN / dPMR talk group, an FM split's repeater) and a More settings page. A change counts for that channel until another is picked; # puts back what the channel says. file:src/ui.c file:src/radio.c file:src/radio.h file:src/wx11.inc; host test file:tests/quick_test.sh; bench steps G27 file:docs/BENCH-TESTS.md; no radio check yet |
| G7-15 | in progress | WaveX 1.7 (EA7JRS, PR #105) DMR+ reflectors in Tools > Reflectors (file:src/gw.inc): a short private call to 4001-4999 links that reflector, 5000 asks the link, 4000 unlinks, and a Gateway prefix row (None, 1-9) steers those calls through DMRGateway to the DMR+ network; the prefix shares the M17 settings byte's bits 4-7. Host test file:tests/dmrplus_test.sh; bench steps G27 file:docs/BENCH-TESTS.md; no radio check yet |

## TA8BMO ideas

The survey compares five ideas from [OpenGD77-TA8BMO](https://github.com/TA8BMO/OpenGD77-TA8BMO) with Galena at `32c44a3`. It covers behavior only.

| Idea | Status | Evidence and note |
| --- | --- | --- |
| I-1 | open | HUNT and dual watch cover individual modes. Persistent all-mode reception remains open under G7-1. See file:src/chans.h file:src/ui.c file:docs/GUIDE.md |
| I-2 | in progress | G3-1 covers editing, CHIRP import and export, and backups before writes. Add bulk deletion with undo and validate band limits, DMR IDs, color codes and slots. See file:tools/channels.html file:shared/channels/FORMAT.md |
| I-3 | open | The radio provides KISS output and the installer can forward packets to APRS-IS. The companion still needs a receive-only gateway and passcode validation. See file:src/port.c file:tools/flasher-template.html |
| I-4 | done | The priority channel gets a check every two seconds, even outside a scan. Use key 7 or Scan settings. See file:src/radio.c file:src/ui.c file:docs/FEATURES.md |
| I-5 | open | Battery status shows millivolts and percent. Add a runtime estimate, a net reminder and a first-start introduction. See file:src/board.c file:src/ui.c |

## Receive gate gaps (WaveX 1.7 parity)

The 1.7 per-channel receive gate (`src/radio.c` `dv_gate_look`, installed by `tune()`) covers
P25, NXDN, dPMR, YSF and M17. DMR (digital 1) and D-STAR (8) have no per-channel gate, matching
WaveX 1.7: DMR keeps its own receive-list drop (`src/dmr.c`) and D-STAR has no per-channel filter.
The gate's receive list is reloaded when the channel changes without `tune()` (scan, priority look,
weather look, dual-watch B). Two WaveX 1.7 edges are kept for parity and recorded here:

- A selective dPMR channel plays a peer-to-peer call until the called ID's second header half
  arrives (`!dpmr.to`); the next frame corrects it.
- A muted YSF call drains the two voice queues one slot per poll, so they empty unevenly.

The muted home-card line ("MUTED ...") has no behavioural test yet: `home_side_b` draws
into the framebuffer, so a test needs a small accessor for the rendered line.

Review lows (one line each):

- The VFO and a transmitting radio short-circuit the gate (`if (!c || txing) return 1`), and the `gate:` sim command cannot select VFO, so that branch has no pin.
- The six `gate_drop` harness builds use `-w`, not the repository's `-Wall -Wextra`.
- The home-card redraw hashes fold `radio_gate_why() << 29` into bits the signal fields already use, so a signal change and a mute change in the same tick can cancel and skip one redraw.

Deliberately out of scope (not slices): encrypted transmit, EU-only
dPMR446 entries, shipping or using the factory AMBE codec, AMBE voice code of any kind before the patent ends, and optional
access PINs.

## Band plan note (WaveX 1.7 parity)

`src/bandplan.[ch]` (WaveX 1.7 `e57b8ac`, Copyright (C) 2026 Manuel - EA7JRS) is wired into the home
screen and a key-up: a transmit frequency and mode that do not fit the region's IARU segment show two
advisory lines, and the APRS frequency picker shows the same for a data frequency. Nothing is stopped
and no transmit path or record layout changes. Region 2 is the default. Tests: `tests/bandplan_test.c`
for the table and `tests/bandplan_ui_test.sh` for the note on the home screen.

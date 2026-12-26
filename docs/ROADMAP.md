# Galena Roadmap Status (2026-12-21)

One row per plan slice. `done` names the commit or file that proves it;
`open` means not started or incomplete; `excluded` means deliberately not a
lane. `file:` paths exist in this tree.

Recheck (from the repo root): every slice row present, 25 status rows,
all cited file evidence resolves.

| Slice | Status | Evidence and note |
| G1-1 | open | upstream surveyed; no wavex-base tag in `git tag`, neutral identity and mirror still undecided |
| G1-2 | open | file:README.md file:NOTICE rebrand, caution banner and notice present; CREDITS.md, CONTRIBUTING.md and CHANGES-GALENA.md absent |
| G2-1 | open | file:tools/ci/gate.sh file:tools/ci/check_licenses.py file:.github/workflows/galena-ci.yml scripts and dispatch-only workflow present; ci.yml and galena-release.yml still carry push triggers |
| G2-2 | open | no TX-policy host test yet (tests/tx_policy_test.c absent) |
| G2-3 | open | no backup or deploy scripts yet (tools/galena-backup.py absent) |
| G3-1 | open | wasm/build.sh, tools/wavex_page.html and tools/dm32-backup.html exist; no CHIRP import or channel editor in an offline app yet |
| G3-2 | in progress | file:shared/backup/manifest.mjs manifest written by tools/dm32-backup.html and checked by the installer before its first write; a missing one warns and asks once more |
| G3-3 | in progress | file:tools/galena/offline-build.sh and file:tools/ci/check_offline_pages.py package dist/galena-<version>/web/ with a start page and SHA256SUMS; the APRS/POCSAG/SSTV view over the USB cable is still open |
| G4-1 | open | file:src/cal.c baseline only; no startup self-calibration |
| G4-2 | open | file:src/analog.c baseline only; no SSB receive expansion |
| G4-3 | open | related NXDN/P25 and DMR receive landings; audit, ports and loopback suite still open |
| G5-1 | open | AMBE voice: left out of this repository until the US patent on it ends, listed as May 2028; file:src/digivoice.h is where a codec would connect |
| G5-2 | open | AMBE voice: as G5-1 |
| G6-1 | open | no companion/ tree yet |
| G6-2 | open | no companion backup, codeplug or messaging screens yet |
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

Deliberately out of scope (not slices): encrypted transmit, EU-only
dPMR446 entries, shipping or using the factory AMBE codec, AMBE voice code of any kind before the patent ends, and optional
access PINs.

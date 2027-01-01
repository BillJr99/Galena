# APRS street map on the radio (N6)

Status: host reader/renderer and C decoder done. The flash area is **not chosen**: the first candidate
(0x748000) is inside a stock region that may be overwritten, so the view integration and write path are
waiting on a decision. Receive only; nothing here keys a transmitter.

## What exists

- `tools/galena/aprs-map.mjs`: an independent reader and PPM renderer for the published `N2MP`
  version 1 vector-map facts (a 256-byte header, per-level cell indexes, per-cell line runs with
  8-bit deltas and `0x80` long deltas). It imports no other project's code.
- `tools/galena/aprs-map.test.mjs`: builds a made-up town from those facts, reads it back, draws it,
  and rejects a changed byte or a bad magic. The same reader also parses the public N2UGS
  `aprsmap_town.n2map` fixture (3 levels, 847 lines, 12 km square) when that file is present on the
  bench; the fixture is not committed here.
- `src/aprs_map.c` / `src/aprs_map.h`: the same walk in C, with a segment callback so the caller can
  draw each segment as it is decoded. Every index and count from the file is checked against the
  image length before it is used, grid dimensions use 64-bit math and are capped, a shift above 15
  is refused, and coordinates outside the map's width and height are dropped. `aprs_map_walk()`
  returns 0 when a cell is malformed; `aprs_map_walk_view()` walks only the cells overlapping a
  metre rectangle and resumes at an exact byte offset after a per-call segment budget, so a radio
  main loop never spends an unbounded time on the map. The image is read through a byte-source
  callback (`aprs_map_get_fn`): the host test copies from memory, the data-flash provider reads
  straight with `flash_read`. `aprs_map_open_flash()` takes the length and a checked flag and does not
  recompute the CRC; `aprs_map_check()` streams the CRC once after a write.
- `tests/aprs_map_test.c` and `tools/galena/aprs-map.test.mjs` share the committed image
  `tests/data/n2mp_town.n2map`. Both build a made-up town, walk both levels, refuse damaged and
  short images, and run a fixed-seed fuzz loop (4,000 mutations; half get a corrected CRC32 so the
  checksum cannot hide a fault). The CI job also compiles and runs the C test under ASan and UBSan.

The older static layer (`src/aprs_highways.inc`, `src/aprs_roads.inc`) stays as it is. This work adds a
map loaded from data flash, not a replacement for the compiled extract.

## Where the map would live: the candidate is not safe

First candidate: `0x748000..0x7FFFFF`, the gap after the 40-sector boot picture (`0x720000..0x747FFF`,
`src/port.h:26`, `src/flash.c:92`) and before the ID database (`0x800000`, `src/flash.h:9`). That gap
is free in **our** layout, but not in the stock firmware's:

- RadioFoundry, `docs/spec/hardware-dm32.md` section 10.1 ("Data flash map"):
  - `0x6DC000 – 0xFFFFFF`: "the radio's own, purpose undocumented: most likely voice recordings and an
    extended contact database (unverified)"; rule: "the original firmware may overwrite anything here".
  - `0x700000 – 0xFFFFFF`: "RadioFoundry's data"; the same section's caveat says the open-firmware
    region ends at `0xF00000`. So `0x748000` is inside a range another firmware owns or may use.
- Our own write guard already treats that gap as foreign: `src/flash.c:89-93` allows
  `0x720000..0x747FFF` and `>= 0x800000`, but deliberately not `0x748000..0x7FFFFF`.
- The PC backup and restore does not cover it either: `src/pcread.c:13-18` lists only the start-up
  picture, DMR IDs, repeaters and satellites as read-back areas; `Dm32Session.kt:25` has sectors only
  for those four; `BackupController.kt:35` reads `0..0x13FFFF` plus the channel area
  (`BackupStorage.kt:101`). A map at `0x748000` would be outside every backup.

So the gap cannot be used without risking the stock firmware or losing the map on a stock flash.
Known-safe small spare space is only the settings gap at `0x71E000..0x71FFFF` (`src/flash.h:6-7`), which
is already used by our settings. The other ranges below `0x6DC000` are all marked "never write" by the
stock layout. The N2UGS range `0xD00000..0xEFFFFF` overlaps Galena's ID database (`0x800000..0xF78000`)
and is excluded. Decision needed: pick another place (for example a capped map in a known spare gap),
or accept a documented stock-overwrite risk.

## Source and licence of the format

The `N2MP` v1 field set is published by the N2UGS CPS converter, `einsteine77/n2ugs-cps`,
`static/js/codeplug/aprsmap.js` (SPDX MIT, "Copyright (c) 2026 N2UGS"), and described in that
repository's firmware specification `docs/spec/aprs-map.md` on branch `firmware-source`. The facts
used here are the header fields, level grids and delta encoding, recorded above and in the source
comments. Galena's readers and any future generator are written from those facts: no lines are copied,
so no N2UGS code or licence text enters this repository. Should that change, the MIT notice and a
`THIRD-PARTY-LICENSES.md` entry would be required.

## Who makes the .n2map file

The radio only reads the file. A host tool (the Companion or the offline web page) builds it from
OpenStreetMap data with an Overpass query, simplifies and quantises the roads to the three levels, and
writes the `N2MP` image; the user picks the centre and radius and sends it over the cable. If the
streets come from OpenStreetMap, the generator's page and About text carry the credit
"© OpenStreetMap contributors, available under the Open Database Licence (ODbL)", and the map image
itself is the derived data. No map data ships in the repository.

## Damage and cost rules

A map with a bad magic, version, length, shift, grid size, coordinate bound or CRC is refused. A cell
whose bytes run out mid-line stops the walk instead of reading past the cell or the image; both
readers agree on that (the C walk returns 0, the JavaScript reader throws). The committed fuzz loops
cover mutated headers, indexes and payloads with and without a corrected CRC.

The header CRC32 over 720,896 bytes takes about 6.9 ms in the host C reader (measured on the bench,
not the radio). The write path will check it once after a whole-file write and keep the result next
to the map header; boot and open will trust that flag rather than recompute the whole image.

## Next steps

1. Decide and document the flash area (above), including whether it joins the backup.
2. A flash-backed reader (sector reads through `flash_read`, no image copy), then draw it in the APRS
   map view using the level whose cell size fits the current radius.
3. A cable/Companion write path that checks `N2MP`, version, size and CRC and writes whole sectors.
4. Bench steps in `docs/BENCH-TESTS.md`; card `galena-n2ugs-takes`.

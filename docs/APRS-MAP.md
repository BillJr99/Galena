# APRS street map on the radio (N6)

Status: the host reader/renderer, the C decoder, the flash-area guard, the offline web card and the
Companion screen are done; the area is approved at `0x748000..0x7F7FFF` with the conditions below.
Receive only; nothing here keys a transmitter. Only the bench row and a real radio remain.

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
  main loop never spends an unbounded time on the map. A pass stopped mid-line re-enters that line
  and skips the segments already drawn, so joining passes with budgets 1..N gives exactly one full
  walk; `tests/aprs_map_test.c` checks every budget on the fixture and on 200 random valid maps. The image is read through a byte-source
  callback (`aprs_map_get_fn`): the host test copies from memory, the data-flash provider reads
  straight with `flash_read`. `aprs_map_open_flash()` takes the length and a checked flag and does not
  recompute the CRC; `aprs_map_check()` streams the CRC once after a write.
- `tests/aprs_map_test.c` and `tools/galena/aprs-map.test.mjs` share the committed image
  `tests/data/n2mp_town.n2map`. Both build a made-up town, walk both levels, refuse damaged and
  short images, and run a fixed-seed fuzz loop (4,000 mutations; half get a corrected CRC32 so the
  checksum cannot hide a fault). The CI job also compiles and runs the C test under ASan and UBSan.

The older static layer (`src/aprs_highways.inc`, `src/aprs_roads.inc`) stays as it is. This work adds a
map loaded from data flash, not a replacement for the compiled extract.

## Where the map lives

Approved by the coordinator: `FLASH_MAP 0x748000`, `FLASH_MAP_END 0x7F8000`. The image cap is
`FLASH_MAP_MAX 0xAF000` (sectors 0..174); sector 175 at `0x7F7000` holds the mark and is never part
of the image. The whole area `0xB0000` (mark sector included) is what the host saves and puts back.

The risk is the same kind Galena already takes: its boot picture (`0x720000..0x747FFF`) and ID
database (`>= 0x800000`) also live in the stock "purpose undocumented" area. RadioFoundry,
`docs/spec/hardware-dm32.md` section 10.1, marks `0x6DC000..0xFFFFFF` as the radio's own, possibly
voice recordings and an extended contacts area (unverified), and says the original firmware may
overwrite anything there; `0x700000..` is RadioFoundry's data. So this is not a stock-free area, and
the conditions below are mandatory.

1. Nothing writes the area by itself. Only a user-loaded map is written there.
2. Before the first write the web page reads the whole area (mark sector included). It saves it to a
   file, reads it back and compares, tells the user in plain words, and continues only after a yes. "Put back" writes those exact bytes, so a saved map becomes visible again and blank
   stock bytes stay blank.
   Parts must keep arriving within 10 s of the last one; the same millisecond constant, tick rate and
   unsigned clock arithmetic live in `src/aprs_map.h` and `tools/galena/aprs-map-host.mjs`, and both
   tests drive a 9 s pass and an 11 s abort.
3. The radio requires a host that says the area was checked (the checked byte) and an `n` start before
   any sector goes; it cannot know that a person said yes. The web card is where that confirmation lives.
   `flash_area.h` grows by exactly `0x748000..0x7F7FFF`; `tests/flash_area_test.c` checks both edges
   (0x747FFF, 0x748000, 0x7F7FFF, 0x7F8000) and nothing reaches 0x800000.
4. The header sector is written last, so a broken transfer is not a map; the mark is written after the
   CRC passes. The CRC is everything after the 256-byte header (the index, data and width fields are
   checked separately by the open bounds).
5. Read-back area 4 exposes the whole area. The Companion reads the area and saves the exact bytes as
   its own file, which the web page takes for put-back; its backup bundle also carries the area as a
   third part. An older bundle without that part still opens and says so. A full-chip web backup already
   contains the bytes because it reads the whole chip.
6. Another firmware may overwrite the map. Galena then shows no map, and nothing else breaks.

`aprs_map_check()` streams the CRC of everything after the header once after a whole-file write; the
write path keeps that result and `aprs_map_open_flash()` trusts it instead of recomputing the image at
boot.
The format stores a line that crosses a cell boundary as separate clipped runs in every cell it
crosses (that is how the published converter writes it). A viewport therefore sees the part of a
road that lies inside it without depending on the neighbour cell; the test builds two adjacent runs
of one road and reads the right one alone.

The fixed-seed fuzz loops report how many images pass `open()` (C 2771, JavaScript 3648 of 4000)
and fail below 500. Every full-length mutation gets a corrected CRC, so only the bounds checks can
refuse it.

The CRC over the full 0xB0000 area took about 6.9 ms in the host C reader. The on-radio time is not
measured; the write path feeds the watchdog on every flash read, so the one pass does not hold the
main loop without a feed. Code size is covered by the CI firmware build (which still fits the flash
ceiling), not measured here.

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

## Next steps

1. Done: the area decision, `flash_area.h` and its edge test, the byte-source reader with the
   write-path checked flag, and `aprs_map_check()` for the one-shot CRC.
2. Done: the APRS view draws the loaded map with a projection helper and a bounded pass budget.
3. Done: the host pre-read/save/compare/confirm and the cable `n`/`m`/`p` write path in the offline web
   card (`tools/channels.html`), header sector last; the Companion reads the same area and saves the
   exact bytes as a file the web page takes back.
4. Done: bench rows G24 (`galena-n6-street-map`) and G25 (`galena-n6-street-map-backup`) in
   `docs/BENCH-TESTS.md`; card `galena-n2ugs-takes`.
5. Left: a run on real hardware, which no simulation here can stand in for.

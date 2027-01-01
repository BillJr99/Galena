# APRS street map on the radio (N6)

Status: host spike done, firmware renderer not started. Receive only; nothing here keys a transmitter.

## What exists

- `tools/galena/aprs-map.mjs`: an independent reader and PPM renderer for the published `N2MP`
  version 1 vector-map facts (256-byte header, per-level cell indexes, per-cell line runs with 8-bit
  deltas and `0x80` long deltas). It imports no other project's code.
- `tools/galena/aprs-map.test.mjs`: builds a made-up town from those facts, reads it back, draws it,
  and rejects a changed byte or a bad magic. The same reader also parses the public N2UGS
  `aprsmap_town.n2map` fixture (3 levels, 847 lines, 12 km square) when that file is present on the
  bench; the fixture is not committed here.
- `src/aprs_map.c` / `src/aprs_map.h`: the same walk in C, with a segment callback so the caller can
  draw each segment as it is decoded. `tests/aprs_map_test.c` builds a made-up town in memory, walks
  it through both levels, and checks the damaged-image and short-image refusals. This decoder keeps
  the whole image in RAM only because the host test supplies it; the flash-backed reader is the next
  step.

The older static layer (`src/aprs_highways.inc`, `src/aprs_roads.inc`) stays as it is. This work adds a
map loaded from data flash, not a replacement for the compiled extract.

## Where the map lives

Data flash, not the firmware image:

- Boot picture: `0x720000..0x747FFF` (40 sectors, `src/port.h`).
- Free gap before the ID database: `0x748000..0x7FFFFF`, 0xB8000 bytes (753,664).
- Chosen area: `FLASH_MAP 0x748000`, cap `MAP_MAX_BYTES 0xB0000` (720,896), leaving 0x8000 of margin
  before `FLASH_IDDB` at `0x800000`.
- The N2UGS range `0xD00000..0xEFFFFF` is **not** used: it lies inside Galena's ID database
  (`0x800000..0xF78000`) and would destroy it.

A map file starts with `N2MP`, version 1, a 256-byte header and a CRC32 over the bytes after it. A
short or damaged file is refused; no partial map is drawn.

## Memory budget

The firmware renderer streams: read one cell's index word (4 bytes) from data flash, walk that cell's
line bytes once, and draw each segment as it is decoded. Only the previous point is kept, so the
runtime cost is a few dozen bytes plus the existing APRS screen buffers; there is no copy of the map
and no new large static array. Firmware code growth belongs to the 901,120-byte ceiling, which had
74,868 bytes free after PR 74.

## Next steps

1. Done: `src/aprs_map.c` / `.h` and `tests/aprs_map_test.c`.
2. A flash-backed reader (sector reads through `flash_read`, no image copy), then draw it in the APRS
   map view using the level whose cell size fits the current radius.
3. A cable/Companion write path that checks `N2MP`, version, size and CRC and writes whole sectors.
4. Bench steps in `docs/BENCH-TESTS.md`; card `galena-n2ugs-takes`.

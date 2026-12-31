# Galena DM-32 image driver

`galena_dm32.py` is a CHIRP driver for a Galena DM-32 channel-area image. It opens and
saves the 196,608-byte area from `0xF80000` to `0xFB0000`, the DM-32 channel area, and can
also read and write that area over the programming cable (`sync_in` and `sync_out`).

## Loading it in CHIRP

CHIRP loads drivers from its `drivers` package, so for a checkout use the `chirpc` tool with
the local tree, or copy the module into a CHIRP development install:

```
$ python -m chirp.chirpc --help          # command line interface
```

The tested way to run it against a pinned CHIRP checkout is inside a container (see
`tests/test_galena_dm32.py`), which installs CHIRP at commit
`d8e3d7d6e83b22c2d65c4712ac49f4bc0b1ad094` and runs the suite:

```
docker run --rm -v "$PWD":/w:ro -w /w python:3.12 bash -c \
  'pip install -q git+https://github.com/kk7ds/chirp@d8e3d7d6e83b22c2d65c4712ac49f4bc0b1ad094 && \
   python -m unittest discover -s tools/chirp/tests'
```

## What it does

- Memories are the 4,000 channel records (numbered 0 to 3999). A free record, whose receive
  frequency reads `FF FF FF FF`, shows as an empty slot.
- Zones are CHIRP banks, one per stored zone. Adding or removing a memory from a bank edits
  that zone's member list; a record may belong to more than one zone.
- Mode: `FM` (wide), `NFM`, `AM`, and `DMR` when the record's digital mode is 1.
- Duplex: `off` when the transmit frequency is 0 (receive only); otherwise `""`, `+` or `-`
  with the offset from receive. `split` writes an absolute transmit frequency.
- Tones: CTCSS in tenths of a hertz (for example 88.5 becomes 885) and DCS as
  `0x8000 | octal code`, with `0x4000` added when inverted. Tone modes map to `Tone`,
  `TSQL`, `DTCS` and `Cross`.
- Power: the record's flag bits 4-5, `Low`, `Mid` or `High`; 0 means the radio's own setting.
- Scan skip: flag bit 6 maps to CHIRP skip `S`.

## The cable

Pass a serial object to the driver and it reads and writes the channel area over the
programming link, in the backup form's sequence and block sizes (see
`tests/test_galena_cable.py`). It has been checked against a fake link only: it has not
been tried on a real radio, so the first real run is at your own risk.

Back the radio up first: open `tools/dm32-backup.html` in a browser and save the image, or
use the flasher's backup. A save writes to the radio, and a write that loses the cable
stops with `errors.RadioError` naming the page.

## What it cannot do

- Records in another digital mode, or with bit 7 of byte 28 set (WaveX 1.7 settings, not the
  erased 0xFF), are shown but read-only; their bytes are copied through unchanged. SSB records
  have the same treatment because this driver maps only FM, NFM, AM and DMR.
- Squelch, talk group numbers and receive talk-group lists are preserved byte for byte but
  are not editable here.
- A transmit frequency outside 144 to 148 MHz or 420 to 450 MHz is refused unless duplex is
  off (US only).

## Tests

`tests/make_area.c` builds a fixture with the radio's own `src/chans.c`; `tests/dump_area.c`
decodes an image with the same code. `tests/test_galena_dm32.py` checks opening, round-trip
bytes, every editable field, the band rule at one hertz outside each edge, preservation of
spares and receive lists, and the zone membership operations.

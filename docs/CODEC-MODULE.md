# Codec module format

The published firmware can use a voice codec module the user already has, loaded into
the radio by the user. Galena never contains, builds, hosts, links to or names a source
for one. This page is the interface the module, the loader and the start-up check share.
The functions are the ones `src/digivoice.h` already declares; the module is the only
thing that provides them at run time.

## Where it lives

| Area | Address | Size | Notes |
|---|---|---|---|
| Codec slot | `0x030E8000` .. `0x03100000` | 96 KB (24 sectors of 4 KB); codec data is held to the first 21 sectors (`0x030E8000` .. `0x030FD000`, 86,016 bytes). The last three sectors hold the optional voice container and must keep every byte. | Program flash, executed in place. The firmware ends at `0x030E8000` (`src/link.ld`: origin `0x0300C000` + `0xDC000` = 901,120 bytes), so there is no gap between the firmware and the slot. The Galena flasher blanks the whole application area (`0x0300C000` .. `0x03100000`) before it writes, so a Galena install leaves the slot `FF`. |
| Codec RAM window | `0x00043A00` .. `0x00058000` | 83,456 bytes | Already reserved by `src/link.ld` (`__codec_window`, `__stack_top`). The module is copied here and runs here. |

The module is linked for `load_addr` (`0x00043A00`); absolute addresses inside the
window are allowed. It must not reference the slot address or any absolute flash address
outside the window.

## File layout

A module is a flat byte string, little endian, whole 4 KB sectors in the slot.

### Header (96 bytes)

| Offset | Size | Field | Meaning |
|---|---|---|---|
| 0 | 4 | `magic` | `"GVDM"` (`47 56 44 4D`). |
| 4 | 2 | `version` | Module interface version, currently 1. |
| 6 | 2 | `flags` | Bit 0: runs from the RAM window (always 1). |
| 8 | 4 | `target` | `"DM32"` (`44 4D 33 32`). |
| 12 | 4 | `load_addr` | `0x00043A00`, the RAM window base. |
| 16 | 4 | `slot_addr` | `0x030E8000`, where the loader writes it. |
| 20 | 4 | `length` | Header + code + entry table, the stored bytes. |
| 24 | 4 | `entry_table` | Byte offset from `load_addr` to the entry table. |
| 28 | 2 | `entry_count` | 10. |
| 30 | 2 | `reserved` | 0. |
| 32 | 4 | `crc32` | IEEE CRC-32 (poly `0xEDB88320`, as the flasher uses) over bytes `0 .. length-1`, this field and `sha256` read as zero. |
| 36 | 4 | `mem_size` | Total RAM footprint in the window, including zeroed data. `length <= mem_size <= 83,456`. The loader copies `length` bytes and zeroes up to `mem_size`. |
| 40 | 32 | `sha256` | SHA-256 over bytes `0 .. length-1`, this field read as zero. For the loader's verification and the screen; the firmware checks the CRC. |
| 72 | 24 | `name` | Free text, NUL terminated, zero padded. Shown in Settings. |
| 96 | … | code, data, entry table | |

### Entry table

`entry_count` u32 offsets from `load_addr`, in this order. Each offset names a function inside the module:
`off >= 96`, `off < length`, and bit 0 set (Thumb: a call to an even address faults, so the stored
offset is `off | 1`). The entry table itself is 4-byte aligned.

| # | Function | Signature |
|---|---|---|
| 1 | `codec_start` | `int (void)` |
| 2 | `codec_ready` | `int (void)` |
| 3 | `codec_selftest` | `int (void)` |
| 4 | `codec_status` | `const char *(void)` |
| 5 | `codec_decode` | `void (const uint8_t bits[49], int16_t pcm[160])` |
| 6 | `codec_encode` | `void (const int16_t pcm[160], uint8_t bits[49])` |
| 7 | `ambe_decode` | `int (const uint8_t frame[9], uint8_t bits[49])` |
| 8 | `ambe_decode_e0` | `int (const uint8_t frame[9], uint8_t bits[49], int *e0)` |
| 9 | `ambe_encode` | `void (const uint8_t bits[49], uint8_t frame[9])` |
| 10 | `conceal_ambe` | `int (conceal_t *c, uint8_t bits[49], int r, int e0)` |

`CODEC_FRAME` is 160 samples of 8 kHz (20 ms). `conceal_t` and `CONCEAL_MUTE` are
`src/conceal.h`. The module includes its own copy of any helper it needs; it does not
call the firmware's `conceal_*` or `mini_*`.

## Start-up check

At start-up the firmware reads the slot and, in order: the magic, the version, the
target, `load_addr`, `slot_addr`, `length` (within the slot and the window), `mem_size`
(within the window), the entry table bounds and count, then the CRC. It copies `length`
bytes to the window, zeroes up to `mem_size`, checks every entry offset, then calls the
module's `codec_start()` and `codec_selftest()`. Any failure leaves no codec: the
firmware's run-time flag `voice_ready` is 0, `radio_ptt` refuses digital voice with
`NO_VOICE`, and the idle screens keep the `(silent)` mark, exactly as today. The
module's own `codec_ready()` is the entry the firmware calls at run time; `voice_ready`
is the firmware's flag, set only when the module loaded and passed. `codec_start()` and
`codec_selftest()` return 0 when they pass; anything else is a failure.

A module that hangs or crashes in `codec_start()` or `codec_selftest()` must not stop
the radio from starting. The firmware arms the watchdog around the two calls (it is off at
that point) and puts it back after, so a module that loops restarts the radio instead of
freezing it. A mark in `.noinit` is set before the calls and cleared after; it holds the
module's CRC-32, so only that same module is skipped and a fixed one with a different CRC-32
is tried. If the mark is found at the next start, the module is skipped and the status shows
`codec did not start`. Holding SK2 at power on skips the module. An erased slot (first word
`FF FF FF FF`) shows `none`.

## Loading, backup and remove

The loader (Companion and the offline web page) writes only the codec area,
`0x030E8000` .. `0x030FD000` (the first 21 sectors, 86,016 bytes). The last three sectors
`0x030FD000` .. `0x03100000` hold the optional voice container and are never read or written by
the codec loader. The first time the slot is read, those 21 sectors are kept as the slot's one
backup: the web page offers it as a download (`codec-slot-backup.bin`), and
the Companion app holds it in memory for the session. That backup is the original slot
content and is never replaced: a later write or **Remove** keeps it, a failed write keeps
it, and it is bound to the radio it came from by that radio's calibration ID (the number
the firmware shows in Settings > About, `src/cal.c`). A write or **Remove** on a different
radio, or one whose calibration ID cannot be read, is refused. The loader then erases and
writes the slot's sectors, reads each back and compares, and shows the module's name, size
and SHA-256. **Remove** restores the slot from that one backup, after asking; with no
backup it does nothing. A second **Remove** writes the same original bytes again, so it is
harmless. A Galena install blanks the slot, so a codec must be loaded again after one.

The old slot content lives only in that one in-memory backup (the web page's download is
a copy of it). The loader never writes outside the slot, and the firmware never writes the
slot at all. The radio's Settings row shows the name and status and offers Turn off until
restart, which drops the module for this session; real removal (restoring the slot) stays
in the loader.

The radio page and the loader show this sentence, word for word: "Use this to side load a
legally obtained or licensed codec." Nothing else about where to get one.

## Cost with the slot empty

No extra flash and no extra RAM. The slot and the window are already reserved by the
linker script and the firmware ceiling, and the window sits above the stack top. A
loaded module uses `length` bytes of the slot and `mem_size` bytes of the window. The
backup file lives on the phone or PC. The firmware's own flash and RAM are unchanged.

## Safety

Transmit rules are unchanged. A codec never bypasses band, power, timeout or encryption
limits; it only supplies the voice coder. Bench steps go in `docs/BENCH-TESTS.md`, into a
dummy load. No real AMBE codec, source or binary is used, read or tested; the tests use a
made-up module that puts out a tone and fixed bits.

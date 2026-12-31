# Codec module format

The published firmware can use a voice codec module the user already has, loaded into
the radio by the user. Galena never contains, builds, hosts, links to or names a source
for one. This page is the interface the module, the loader and the start-up check share.
The functions are the ones `src/digivoice.h` already declares; the module is the only
thing that provides them at run time.

## Where it lives

| Area | Address | Size | Notes |
|---|---|---|---|
| Codec slot | `0x030E8000` .. `0x03100000` | 96 KB (24 sectors of 4 KB) | Program flash, executed in place. The Galena flasher blanks the whole application area after the firmware, so a Galena install leaves the slot `FF`. |
| Codec RAM window | `0x00043A00` .. `0x00058000` | 83,456 bytes | Already reserved by `src/link.ld` (`__codec_window`, `__stack_top`). The module is copied here and runs here. |
| Backup gap | `0x030DC000` .. `0x030E8000` | 114,688 bytes (28 sectors) | The space between the firmware ceiling (`tools/ci/limits.toml`, 901,120 bytes) and the slot. The firmware never links into it and the flasher blanks it. |

The module's `length` must fit the RAM window (83,456 bytes) and the slot (96 KB); the
window is the tighter limit. A module is position independent: its code and data are at
offsets from `load_addr`, and the entry table holds those offsets. It must not reference
the slot address or any absolute flash address.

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
| 20 | 4 | `length` | Header + code + entry table, in bytes. |
| 24 | 4 | `entry_table` | Byte offset from `load_addr` to the entry table. |
| 28 | 2 | `entry_count` | 10. |
| 30 | 2 | `reserved` | 0. |
| 32 | 4 | `crc32` | IEEE CRC-32 (poly `0xEDB88320`, as the flasher uses) over bytes `4 .. length-1`, this field read as zero. |
| 36 | 4 | `reserved` | 0. |
| 40 | 32 | `sha256` | SHA-256 over bytes `0 .. length-1`. For the loader's verification and the screen; the firmware checks the CRC. |
| 72 | 24 | `name` | Free text, NUL terminated, zero padded. Shown in Settings. |
| 96 | … | code, data, entry table | |

### Entry table

`entry_count` u32 offsets from `load_addr`, in this order. Each offset must name a
function inside the module (`0 < off < length`).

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
target, `load_addr`, `slot_addr`, `length` (within the window and the slot), the entry
table bounds and count, then the CRC. It copies `length` bytes to the window, checks
every entry offset, calls `codec_start()` and then `codec_selftest()`. Any failure leaves
no codec: `codec_ready()` returns 0, `radio_ptt` refuses digital voice with `NO_VOICE`,
and the idle screens keep the `(silent)` mark, exactly as today. `codec_ready()` then
decides at run time in place of `VOICE_BUILT`.

## Loading, backup and remove

The loader (Companion and the offline web page) writes only the codec area. It reads the
slot's 96 KB first and writes those bytes to the backup gap, once, before the first slot
write. It then erases and writes the slot's sectors, reads each back and compares, and
shows the module's name, size and SHA-256. **Remove** copies the backup gap back to the
slot and verifies it, which restores the slot to what it held before the first load
(blank after a Galena install, or the stock codec if the radio was re-flashed with it).

The stock codec already in the slot is overwritten by the flasher's blanking and by the
loader's write. The backup gap is what keeps it: the loader never erases the gap, so the
pre-load slot content survives every later load and Remove.

## Cost with the slot empty

No extra flash and no extra RAM. The slot and the backup gap are already reserved by the
linker script and the firmware ceiling, and the RAM window sits above the stack top. A
loaded module uses `length` bytes of the slot and the same `length` bytes of the window;
the backup gap holds 96 KB. The firmware's own flash and RAM are unchanged.

## Safety

Transmit rules are unchanged. A codec never bypasses band, power, timeout or encryption
limits; it only supplies the voice coder. Bench steps go in `docs/BENCH-TESTS.md`, into a
dummy load. No real AMBE codec, source or binary is used, read or tested; the tests use a
made-up module that puts out a tone and fixed bits.

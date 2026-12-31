# Bench telemetry: one record, fixed layout

The bench writes one 16-byte record per session and serves it over the cable command `v` (an empty
payload returns the 16-byte record; `c` clears the reset count and returns the cleared record; any
other payload is refused). Command `H` stays "your channels", unchanged. The Android app and the web
flasher page read the same 16-byte layout so the `galena-bench-*` steps can be checked on a workbench
without a serial console.

Record layout, little-endian, no padding:

| off | size | field | meaning |
|---|---|---|---|
| 0 | 4 | `magic` | `0x47425431` ("GBT1") |
| 4 | 2 | `uptime_s` | seconds since power-on (wraps at 65535) |
| 6 | 2 | `stack_free` | bytes of stack the program never reached (`board_stack_free()`; 0 = not known) |
| 8 | 1 | `resets` | warm restarts since the record was cleared (0 after a clear); the counter is in `.noinit`, so a cold power-off clears it |
| 9 | 1 | `cause` | last start cause: 0 unknown, 1 power-on, 2 watchdog, 3 crash |
| 10 | 1 | `vec` | last crash vector (`crash_log.vec`; 0 none) |
| 11 | 1 | `crashes` | crash entries kept since power-on (`crash_log.count`, low byte) |
| 12 | 2 | `batt_mv` | supply millivolts (`rv.battery_mv`, set from `battery_mv()`; 0xFFFF not yet read) |
| 14 | 1 | `satfix` | bit 0 GPS fix now, bit 1 had a fix, bits 2-3 quality (`gps.quality`) |
| 15 | 1 | `crc_bad` | low byte of digital frames with a bad CRC since power-on |

Text form for the simulator sample: one line per record,

```
magic=47425431 uptime=3721 stack=1480 resets=2 cause=1 vec=0 crashes=0 batt=4180 satfix=0x01 crc_bad=0
```

Field sizes were chosen to fit in a 1024-byte sector page along with the other bench notes, and to need
no float and no `printf` on the target: `ui_pc_note` already carries strings, so the record is written
as bytes and the app formats it. Nothing here changes what the radio transmits.

Inputs come only from values the firmware already holds: `board_stack_free()`, `crash_log`,
`battery_mv()`, `gps` and the DMR frame counter. A field with no value yet writes its "not known"
code rather than zero, so a missing reading is distinguishable from a real zero.

## Where it lands

`src/bench.c` collects and clears the record, `src/port.c` writes it out on cable command `v`
(alongside `pcread.h`'s reads), and `docs/BENCH-TELEMETRY.md` is this document. The Android app and
the web flasher page render the same fields.

## Size

CI run `53051735957` on `351246d`: `flash_bytes=808520 limit=901120 headroom=92600`.
`csky-elf-size build/wavex-dm32.elf` reports `data 2888 + bss 204684 = 207572` of the 211456-byte RAM
region (`src/link.ld`), leaving 3884 bytes for the stack's spare. The record itself is 16 bytes and
the gather code is small; the `v` case adds no table or buffer of its own.

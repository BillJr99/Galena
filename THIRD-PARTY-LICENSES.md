# Third-party licences

Galena's own code is GPL-3.0 (see LICENSE). The pieces below keep the
licences their authors chose. The stock or generated copies in the build
tree (`build/`, `ports/`, `cps/`, fonts, CMSIS/DSP) carry their own
upstream notices.

| Part | Licence | Licence text |
|---|---|---|
| N2UGS receiver, `src/tetra/tetra_fm.c` and `tetra_fm.h`, The RadioFoundry Authors | MIT | [N2UGS licence](LICENSES/N2UGS-MIT.txt) |
| Remaining N2UGS files in `src/tetra/` and `tests/tetra/`, including the EA1NK decoder and test | GPL-3.0-or-later, with the tetra-kit portion under GPL-3.0 only | [GPLv3](LICENSE) |
| TETRA speech decoder in `src/tetra/speech/`, adapted from mbelib-neo by arancormonk (2026), commit `aa96792c64e348802b9d10c7cae080c85033a5c2`. Galena uses scalar code from `tetra_acelp_decoder.c`, `tetra_acelp_dsp.c`, `tetra_acelp.h`, `tetra_acelp_constants.h` and `mbe_fixed_point.h`. | GPL-2.0-or-later | Source headers and [GPLv3](LICENSE) |
| TETRA traffic-slot channel decoder (`src/tetra/speech/tetra_air.c`), adapted from arancormonk dsd-neo `src/protocol/tetra/tetra_fec.c` commit `bb75dedb0e95ce278b06d67c029476b20216ee9a` and `src/protocol/tetra/tetra_voice.c` commit `cd217bd7ba6a2ac0b59004364f808de2be160057` (class bit order); no ETSI source or arrays.tab used | GPL-3.0 | [GPLv3](LICENSE) |
| [Capsule+ Flasher](docs/capsule-plus-flasher.md), The RadioFoundry Authors, via W5ADH. Galena uses parts of the YAML reader, frequency conversion and protected range check. | MIT | [Capsule+ licence](LICENSES/Capsule-Plus-MIT.txt) |
| WaveX (`uv32-wavex/wavex-dm32`), the upstream firmware this fork builds on; its AMBE voice source is left out (see NOTICE) | GPL-3.0-or-later | LICENSE |
| OP25 Phase 2 framing code and ISCH table (`tests/op25/p25p2_framer.*`, `tests/op25/p25p2_isch.*`, `check_frame_sync.h`, `frame_sync_magics.h`; also the ISCH codeword table in `tests/p25p2_isch_table.inc`) | GPL-3.0-or-later | the OP25 files (see NOTICE) |
| WaveX 1.7 receive work (soft-decision Viterbi for NXDN and M17, the NXDN 9600 RRC filter, the D-STAR and M17 start-of-call reads; `src/nxdnfec.c`, `src/nxdn.c`, `src/m17.c`, `src/dstar.c`, `src/fsk4.c`, `tests/dig_air_test.c`, `local-voice/dstar_air_test.c`, `tests/m17_loop.c`; from WaveX `e57b8ac9239e10d9f5f6cba9d8aaf2173eaf379c` and `7ce3c726a298468fb05dc46bdc5aaa4939e07a28`, tag v1.7; and the P25/AX.25/IL2P/RF receive fixes in `src/p25.c`, `src/ax25.c`, `src/il2p.c`, `src/rf.c`, `src/radio.c` with their tests; WaveX #94 #113 #117 #118; Manuel - EA7JRS, Alex Harvey and contributors) | GPL-3.0-or-later | LICENSE |
| HR_C7000 receive settings in `src/widetap.c`, The RadioFoundry Authors and lyra XE1POC | MIT | [MIT licence](LICENSES/MIT.txt) |
| AIS messages, HDLC framing and the 9600 bit/s GMSK receiver (`src/ais.c`, `src/hdlc.c`, `src/fsk9600.c`, `src/aisrx.c`, from M17Forge `core/ais`, `core/aprs/hdlc.c` and `core/data9600/fsk9600.c`, The RadioFoundry Authors) | MIT | header comments in each file |
| Codec 2 (`src/c2`) | LGPL-2.1 | `src/c2/COPYING` |
| MBE voice synthesis and IMBE for P25 (`src/mbe`, The RadioFoundry Authors) | MIT | header comments in `src/mbe/`; `src/mbe/THIRD_PARTY` |
| mbelib part inside `src/mbe` (mbelib Author, 2010) | ISC | `LICENSES/ISC.txt`; noted in `src/mbe/THIRD_PARTY` |
| Inter, the font the bitmaps in `src/fonts.h` are made from (The Inter Project Authors) | SIL OFL 1.1 | `LICENSES/OFL-Inter.txt` |
| P25 IMBE encoder/decoder (`src/imbe`, Pavel Yazev 2009, via OP25) | GPL-3.0 | `src/imbe/README.txt`, header comments |
| DMR link control: talker alias and GPS Info decoding (`src/rf/dmr_lc.c`, used by `src/dmr.c`, from RadioFoundry `core/dmr/call/dmr_lc.c`, The RadioFoundry Authors) | MIT | `LICENSES/MIT.txt`; header comment in `src/rf/dmr_lc.c` |
| P25 caller name in the low speed data (`src/p25fec.c`, `src/p25.c`, `src/p25tx.c`; the message and check octets from RadioFoundry `n2ugs-cps` `core/p25/p25_lsd.c` and `p25_lsd.h`, firmware-source commit 9240b786c, The RadioFoundry Authors and lyra XE1POC, after lyra XE1POC's firmware; ported to Galena's structure) | MIT | `LICENSES/N2UGS-MIT.txt`; header comment in `src/p25fec.c` |
| P25 patches (supergroups): message layouts after RadioFoundry and sm00Z's GPL-3.0-or-later version, via `n2ugs-cps` `core/p25/p25_follow.c` commit 00375ec35; the decode in `src/p25.c` written fresh | GPL-3.0-or-later | n2ugs-cps repo (not vendored here) |
| Capacity Plus layouts (`src/capplus.c`, `src/capplus.h`, facts only, from N2UGS `core/dmr/trunk/capplus.c` commit `78ec13f5e`, The RadioFoundry Authors, via W2WFP's radioworks) | MIT | `LICENSES/MIT.txt`; header comment in `src/capplus.h` |
| Hytera XPT layouts (`src/capplus.c`, `src/capplus.h`, facts only, from N2UGS `core/dmr/trunk/xpt.c` commit `9240b786c`, Jeremy Medinac N2UGS) | GPL-3.0-or-later | LICENSE |
| FD6818 AFC off in FM receive (`src/rf_afc.h`, `src/rf.c`; intent and the A-section words from RadioFoundry #1958, commit 7cdaf075cc, The RadioFoundry Authors) | MIT | `LICENSES/MIT.txt`; header comment in `src/rf_afc.h` |
| Stock DM-32UV codeplug layout (`cps/stock_import.c`, the offsets and record fields of `definitions/dm32uv.wcp` from WaffleCPS, commit 896348513, compuvin) | GPL-3.0 | WaffleCPS repo (not vendored here) |
| SSTV receive (`src/sstv.c`, a C port of PicoSSTV, Jonathan P Dawson 2025) | MIT | header comment in `src/sstv.c` |
| D-STAR/NXDN voice framing and the FM receive continuity design and tests (from DM32-nxdn-p25 `docs/fm-rx-continuity.md` and `integration/current/fm-rx-continuity.patch`, commit e4456f9b3e, Lyra XE1POC; only the test idea and design notes were used, no code copied and no firmware change, because Galena's squelch already holds a closing signal for about a quarter of a second) | GPL-3.0-or-later | DM32-nxdn-p25 repo (not vendored here) |
| usb-serial-for-android (USB serial setup sequences followed by the flasher; https://github.com/mik3y/usb-serial-for-android) | MIT | `LICENSES/usb-serial-for-android-MIT.txt` |
| dm32-web-cps-flasher | MIT | its own repo (not vendored here) |
| D-STAR reflector list (`src/dstar_refl.h`, from DStarGateway by G4KLX) | per upstream | generator noted in the header |
| M17 reflector list (`src/m17_refl.h`, from M17-Project hostfiles, DVRef data) | CC BY 4.0 | generator noted in the header |
| APRS device identifier names: the four new entries in `src/aprs_fmt.c` from aprsorg/aprs-deviceid `tocalls.yaml`, commit 57c2a0b385 (facts/data, no code; the rest of the table came in with the WaveX import, not from that file); names shortened by us | CC BY-SA 2.0 | [CC BY-SA 2.0](http://creativecommons.org/licenses/by-sa/2.0/) ; mention the source aprsorg/aprs-deviceid |
| `shared/` (the shared channel file and any other MIT formats: the reader, writer, tests and fixtures) | MIT | `shared/LICENSE` |
| WaveX 1.8 host fixes (the backup page's PSEARCH retry and FF FF no-password rule, the installer's hello retry, and the freestanding libc guards in `src/mini.c`; from WaveX `c245d15b9`, tag v1.8; vincentlarkin for the Fedora guards, wavex-uv32 #196, #185, #238) | GPL-3.0-or-later | LICENSE |

Full Galena sources, including the linked-in pieces above, ship with every
Galena release, as the GPL requires for the combined firmware.

## Philadelphia APRS highways

Road data © [OpenStreetMap contributors, ODbL 1.0](https://www.openstreetmap.org/copyright).
The [vector tables](src/aprs_roads.inc) are available under the
[Open Database License 1.0](https://opendatacommons.org/licenses/odbl/1-0/).
The tables contain clipped and simplified road geometry. The generator and
renderer are GPL-3.0-or-later. The map shows the credit below the controls.

### Manual refresh for each firmware release

Save the JSON response from [Overpass](https://overpass-api.de/api/interpreter)
as `highways.json` outside the checkout. Use this query for Philadelphia
and nearby counties.

```overpass
[out:json][timeout:180];
way["highway"~"^(motorway|trunk|motorway_link|trunk_link)$"](39.68,-75.52,40.23,-74.81);
out geom;
```

Run `python3 tools/gen_aprs_roads.py /path/to/highways.json` with Python 3.12
and Shapely 2.2.0. The script excludes areas, clips ways to the query box,
joins connected segments, simplifies them at 10 m and rounds to metres.
Each path stores the first vertex index and vertex count. Each vertex
stores signed east and north offsets from 39.955 N, 75.165 W.

Check the source timestamp and SHA-256 of the original JSON in the generated
header. Compare the hash with `sha256sum` on the saved file. Review the diff,
run `make test` and `make all`, and include the refreshed tables with the
release source. The firmware build uses the checked-in tables offline.
It compares the raw image with a build that omits the map and fails if
the increase exceeds 73,728 bytes. See the [bench checks](docs/BENCH-TESTS.md#aprs-highway-map).

| WaveX 1.8 tone-finder work (the settled CTCSS test, the chip tone scan, DCS turned the right way up, the channel restored on leaving Tone; `src/tonefind.c`, `src/tonefind.h`, `src/rf.c`, `src/rf.h`, `src/extras.inc`; from WaveX `c245d15b9ba107333ca1b347c849b0b95dd621d6`, tag v1.8; Alex Harvey and contributors) | GPL-3.0-or-later | LICENSE |
| WaveX 1.8 receive and APRS work (dual watch and battery saver decode APRS, key 9 drops a heard station, weather gust and rain on the station card, an FM channel on 27 MHz keeps FM, the EBU accented RDS letters; `src/radio.c`, `src/aprs.c`, `src/aprs.h`, `src/aprs_ui.inc`, `src/rf.c`, `src/rds.c`; from WaveX `c245d15b9ba107333ca1b347c849b0b95dd621d6`, tag v1.8; Alex Harvey and contributors, and Manuel - EA7JRS for the APRS and RDS parts) | GPL-3.0-or-later | LICENSE |
| WaveX 1.8 performance work (the dPMR hunt gated on a carrier, and the quadrature channel knob with its queued clicks; `src/fsk4.c`, `src/fsk4.h`, `src/radio.c`, `src/main.c`, `src/knob.h`, `src/lcd.c`, `src/flash.c`, `src/ui.c`; from WaveX `c245d15b9ba107333ca1b347c849b0b95dd621d6`, tag v1.8; Alex Harvey and contributors, #213 #237 queztor, #214 and PR #245 wvunderground) | GPL-3.0-or-later | LICENSE |
| WaveX 1.8 home-screen and hunt work (the zone name over the channel name, the S-meter peak hold and its digital-call level, the 50 kHz Hunt sweep with a settled 10 kHz fine pass; `src/ui.c`, `src/radio.c`, `src/scope.inc`; from WaveX `c245d15b9ba107333ca1b347c849b0b95dd621d6`, tag v1.8; Alex Harvey and contributors, PR #246 wvunderground, #242 hb9gfg) | GPL-3.0-or-later | LICENSE |
| WaveX 1.8 text and beacon work (ham Q-code quick texts and MY POSITION, the full-width station type on its card, beacon times from 2 to 60 min; `src/ui.c`, `src/aprs.c`, `src/aprs_ui.inc`; from WaveX `c245d15b9ba107333ca1b347c849b0b95dd621d6`, tag v1.8; Alex Harvey and contributors) | GPL-3.0-or-later | LICENSE |

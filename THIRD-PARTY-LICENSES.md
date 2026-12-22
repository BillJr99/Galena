# Third-party licences

Galena's own code is GPL-3.0 (see LICENSE). The pieces below keep the
licences their authors chose. The stock or generated copies in the build
tree (`build/`, `ports/`, `cps/`, fonts, CMSIS/DSP) carry their own
upstream notices.

| Part | Licence | Licence text |
|---|---|---|
| WaveX (`uv32-wavex/wavex-dm32`), the upstream firmware this fork builds on; its AMBE voice source is left out (see NOTICE) | GPL-3.0-or-later | LICENSE |
| OP25 Phase 2 framing code and ISCH table (`tests/op25/p25p2_framer.*`, `tests/op25/p25p2_isch.*`, `check_frame_sync.h`, `frame_sync_magics.h`; also the ISCH codeword table in `tests/p25p2_isch_table.inc`) | GPL-3.0-or-later | the OP25 files (see NOTICE) |
| Codec 2 (`src/c2`) | LGPL-2.1 | `src/c2/COPYING` |
| MBE voice synthesis and IMBE for P25 (`src/mbe`, The RadioFoundry Authors) | MIT | header comments in `src/mbe/`; `src/mbe/THIRD_PARTY` |
| mbelib part inside `src/mbe` (mbelib Author, 2010) | ISC | `LICENSES/ISC.txt`; noted in `src/mbe/THIRD_PARTY` |
| Inter, the font the bitmaps in `src/fonts.h` are made from (The Inter Project Authors) | SIL OFL 1.1 | `LICENSES/OFL-Inter.txt` |
| P25 IMBE encoder/decoder (`src/imbe`, Pavel Yazev 2009, via OP25) | GPL-3.0 | `src/imbe/README.txt`, header comments |
| DMR link control: talker alias and GPS Info decoding (`src/rf/dmr_lc.c`, used by `src/dmr.c`, from RadioFoundry `core/dmr/call/dmr_lc.c`, The RadioFoundry Authors) | MIT | `LICENSES/MIT.txt`; header comment in `src/rf/dmr_lc.c` |
| FD6818 AFC off in FM receive (`src/rf_afc.h`, `src/rf.c`; intent and the A-section words from RadioFoundry #1958, commit 7cdaf075cc, The RadioFoundry Authors) | MIT | `LICENSES/MIT.txt`; header comment in `src/rf_afc.h` |
| Stock DM-32UV codeplug layout (`cps/stock_import.c`, the offsets and record fields of `definitions/dm32uv.wcp` from WaffleCPS, commit 896348513, compuvin) | GPL-3.0 | WaffleCPS repo (not vendored here) |
| SSTV receive (`src/sstv.c`, a C port of PicoSSTV, Jonathan P Dawson 2025) | MIT | header comment in `src/sstv.c` |
| D-STAR/NXDN voice framing and the FM receive continuity design and tests (from DM32-nxdn-p25 `docs/fm-rx-continuity.md` and `integration/current/fm-rx-continuity.patch`, commit e4456f9b3e, Lyra XE1POC; only the test idea and design notes were used, no code copied and no firmware change, because Galena's squelch already holds a closing signal for about a quarter of a second) | GPL-3.0-or-later | DM32-nxdn-p25 repo (not vendored here) |
| dm32-web-cps-flasher | MIT | its own repo (not vendored here) |
| D-STAR reflector list (`src/dstar_refl.h`, from DStarGateway by G4KLX) | per upstream | generator noted in the header |
| M17 reflector list (`src/m17_refl.h`, from M17-Project hostfiles, DVRef data) | CC BY 4.0 | generator noted in the header |

Full Galena sources, including the linked-in pieces above, ship with every
Galena release, as the GPL requires for the combined firmware.

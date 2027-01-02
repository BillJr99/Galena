# Developing Galena

Galena is a GPL-3.0 firmware and companion project for the Baofeng DM-32. It targets amateur bands only, with no GMRS support, no voice encryption, and no AMBE voice code in the repository, as source or as a binary.

## Building and testing locally

Build the PC simulator and run the host test suite:

```sh
make sim
make test
```

Run the workflow and release-script checks:

```sh
python3 -I -m unittest discover -s tools/galena/tests -p 'test_*.py'
bash tools/galena/tests/test_release_unsigned_failclosed.sh
```

To build firmware images (`build/wavex-dm32.bin` and `build/wavex-dm32-baofeng.bin`), install the `csky-elf` cross-compiler once with `tools/build-csky-toolchain.sh`, then run:

```sh
make all
```

## AMBE voice

DMR, NXDN, YSF DN, dPMR and D-STAR voice needs AMBE code that this repository leaves out, because a US patent on it is listed as running until May 2028. `src/digivoice.h` is the only place where the rest of the firmware meets that code. In a normal build its functions do nothing: received voice is silent, and `radio_ptt` and `dmr_tx` refuse to transmit AMBE voice.

One build switch puts such code back if you have it and may use it:

```sh
make VOICE_DIR=path/to/folder all
make VOICE_DIR=path/to/folder sim test
```

One command builds the firmware and a standalone installer page for your own use
only (never a release):

```sh
make VOICE_DIR=path/to/folder local-voice-install
```

Pass a nonempty `VOICE_DIR` on the command line, even for `local-voice/`.
The folder must contain the voice sources and installer fragments. A missing
`ambe.c` stops the build. Open `local-install.html` from disk. Git ignores that
file. Keep it private.

- A folder `local-voice/` at the top of the tree is used without the switch. `make VOICE_DIR= all` ignores it.
- `VOICE_DIR` defines `VOICE_AMBE`, and `tools/make_flasher.py` takes the voice parts of the installer page from the same folder.
- Changing the switch recompiles everything, so no `make clean` is needed.
- The voice code is chosen when the firmware is built, not found on the radio at run time. It calls into the firmware and shares its memory, so loading it separately would need a fixed interface and a loader on the radio, with new ways to fail.
- Release builds always turn the switch off.

The tests run in both kinds of build. Checks that need the voice code say "not run" in a normal build; checks that voice is refused and silent run instead (`tests/novoice_test.sh`, `tests/dmr_host.c`, `tests/conceal_test.c` and the loopback tests).

Git ignores `local-signing/`, `local-voice/` and `local-install.*`. Keep signing keys, voice source and install scripts of your own there. The leak check fails if one of them is staged.

## Continuous integration

`.github/workflows/ci.yml` runs on branch pushes, pull requests, and manual dispatch. CI uses a single runner with caching, path filters, and `cancel-in-progress` concurrency instead of a build matrix. Each run checks:

1. Leak scan for private emails, private IP addresses, tokens, key files, AMBE voice source and AMBE binary blobs. It also fails if `local-signing/`, `local-voice/` or `local-install.*` is in the git index.
2. The untested warning is at the top of the README, in both flashers, in the flashing docs, on the PC pages and in the release notes (`tools/ci/check_warning.py`). Edits to `README.md` run CI for this reason.
3. Guard against GMRS or voice encryption references in `src/` and `sim/`.
4. Workflow and release-script tests (`tools/galena/tests/`).
5. `make sim`, `make test`, and `make all` using a cached `csky-elf` toolchain.

## Releases and APK signing

`.github/workflows/galena-release.yml` runs only on `v*` tags or manual `workflow_dispatch`. It runs `tools/galena/release-build.sh`, builds the versioned firmware images and `SHA256SUMS`, and attaches them to a draft GitHub release. See `release/README.md` for asset naming conventions.

The repository owner configures the Android flasher signing key once with `tools/galena/signing-setup.sh` and uploads `GALENA_KEYSTORE_B64` and `GALENA_SIGNING_PROPERTIES` as GitHub Actions secrets. During a release:

- If `flasher/` is absent, the APK step is skipped with a clear message and the firmware bundle still builds.
- If `flasher/` is present, signing fails closed: missing secrets stop the build instead of producing an unsigned APK.
- Secrets are never echoed and are written only under `$RUNNER_TEMP` with mode `700`/`600`, then removed in an `always()` cleanup step.

## The upstream UI split

WaveX 1.8 split `src/ui.c` and its `.inc` files into `src/ui/` (79 modules:
`ui/core.c`, `ui/home.c`, `ui/draw.c`, `ui/preferences.c` and so on). Galena keeps
the older layout: one `src/ui.c` (over 5,000 lines) plus `extras.inc`,
`contacts.inc`, `chats.inc`, `gw.inc`, `aprs_ui.inc` and the rest. The non-UI
files (`radio.c`, `dmr.c`, `aprs.c`, `rf.c` and the others) keep the same names,
so radio and protocol work ports directly.

Later UI pulls are harder here: a WaveX change lands in a small module (for
example `ui/home.c` for the home card, `ui/preferences.c` for a settings row),
while ours is one line inside the big `ui.c` or an `.inc`. Port the function by
hand, into the file the upstream module name points at (`ui/home.c` -> the home
drawing in `src/ui.c`, `ui/preferences.c` -> the settings rows there), and do not
port the split itself: it is a large mechanical change with no user-visible
gain and costs flash headroom. Revisit only if the UI pull rate becomes the
bottleneck.

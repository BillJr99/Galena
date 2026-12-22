# Galena Releases

> [!CAUTION]
> UNTESTED: Galena has never been tested on a real radio. Do not use it on a real radio. If you do, it is at your own risk: there is no warranty, and the author accepts no liability for damage, injury, license violations or legal trouble. Transmit only with a license for the band.

Galena publishes versioned release bundles as draft GitHub releases. Build outputs are never committed, and neither are the upstream WaveX binaries. Releases have no AMBE voice: `tools/galena/release-build.sh` always builds without it.

## Naming conventions

Each release bundle `dist/galena-<version>/` contains:

- `galena-<version>-dm32.bin`: raw DM-32 firmware image for `0x0300C000`.
- `galena-<version>-dm32-baofeng.bin`: Baofeng `BFUV32-V2` framed firmware image.
- `galena-<version>-installer.html`: standalone WebSerial flasher page when built by `tools/make_flasher.py`.
- `GalenaFlasher-<version>.apk`: signed Android flasher APK when `flasher/` is present in the tree. Release builds fail closed if signing secrets are missing.
- `BUILD-INFO.txt`: release version and source commit hash.
- `SHA256SUMS`: SHA-256 digests for every file in the bundle.

## Verifying a release

Download the release assets into one folder and check their digests before flashing:

```sh
sha256sum -c SHA256SUMS
```

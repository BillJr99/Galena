# shared

Formats and tools that both radios read, licensed MIT so a page, a script or another project can use them.

Each folder holds one written format: the format's document, its reader and writer, its tests, and invented fixtures.
Nothing here depends on a radio, a network or a package manager; the tests run under `node --test`.

| Folder | What it is |
|---|---|
| [channels/](channels/) | One channel file (`radio-channels`, version 1) with a checked reader and writer, CHIRP CSV in and out, and the transmit bands. See [channels/FORMAT.md](channels/FORMAT.md). |
| [backup/](backup/) | The backup manifest (`dm32-backup-manifest`, version 1): the `.sha256` written beside a backup by `tools/dm32-backup.html` and checked by the installer before its first write. |

The rest of this repository is GPL-3.0-or-later; this folder is MIT, so it can be copied on its own. See
[LICENSE](LICENSE) and the row in [THIRD-PARTY-LICENSES.md](../THIRD-PARTY-LICENSES.md).

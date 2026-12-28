# Capsule+ Flasher and Galena

Reviewed 28 December 2026 against Galena `d0adf9cca748` and [W5ADH’s Capsule+ Flasher](https://github.com/w5adh/capsule-plus-flasher/tree/89b1f9a4af5003686a8b9ed932f685cd69fcee45). This comparison covers source and synthetic data only. Galena remains untested on a physical radio.

## Browser tools

[DM-32 Backup](../tools/dm32-backup.html) checks both length bytes on each read. After an interruption it shows the failed offset and the end of the last reusable chunk. Pick the same size and reconnect the same radio. The page compares the saved calibration with the saved identity and the connected radio before it resumes.

Choose a backup to see the proposed restore ranges. The page checks the file size and calibration header. It does not verify a checksum. The preview changes when you include contacts or select factory calibration recovery. The radio check still runs when you connect. The browser may warn if you leave during a transfer. Never rely on this warning to finish a write. **Save log** exports only stages, outcomes and byte counts. The detailed log on the page can still contain identifying information.

[Channels](../tools/channels.html) keeps zone membership by channel ID when you move a row. **Undo last move** restores the order until you add or remove a channel or replace the list.

Choose **Preview qdmr YAML** to inspect a file up to 4 MiB. The preview lists fields the import leaves out. A missing zone member blocks replacement. **Replace channels and zones** imports receive-only FM and DMR entries with their names, IDs, receive frequencies and zone memberships. It separates A and B lists when both are present. It leaves out transmit frequencies, tones, contacts and digital calling settings. Save a copy of your existing file before replacing it.

## Original reproduction

The [upstream recovery tests][recovery] exercise corrupt replies and retry boundaries. A related case reproduced in Galena’s browser backup. In [readBlock](../tools/dm32-backup.html#L270), the browser checks the total frame size, opcode and address. It skips the two length bytes. [Android’s parser](../flasher/app/src/main/java/com/billmongan/galena/flasher/Dm32Protocol.kt#L101) checks all those fields.

With a simulated link, request four bytes at address 1 and return four payload bytes after a six-byte header. Both of these frames passed the browser check on the first read.

| Header in hex | Declared bytes | Expected outcome |
|---|---:|---|
| 57 01 00 00 04 00 | 4 | Accept the payload |
| 57 01 00 00 03 00 | 3 | Discard the reply and retry the same address |

In a separate simulation, comparing both length bytes kept the valid reply and rejected the inconsistent frame after three attempts. The regression tests cover a bad low byte, a bad high byte, a good second reply and three successive mismatches. After the last mismatch the browser should stop without marking that block complete. Keep the existing resume check against the radio’s calibration identity. This test shows inconsistent input was accepted. It does not establish that a physical radio sends it.

## Design references

1. **Restore preview.** The upstream [planner][plan] and [protected region checks][protect] separate planning from execution. Use Galena’s own memory map. Show the selected image, backup verification result, region names, protected or skipped ranges and any reason the operation is unavailable. Recompute when the file, radio or mode changes. Keep validation at the write boundary. Test exact boundaries and a one-byte overlap in the simulator.
2. **Explain interrupted backups.** Galena already retries reads and the browser can resume. Add the failed offset, last verified chunk and next safe action. Test interruption and reconnection to a different simulated radio. Never carry a partial backup across radios.
3. **Make the saved log useful without disclosing radio data.** Galena already has Save log. Adapt the [decision history][trail] idea to record stage, outcome, error category and sizes. Omit file names, paths, radio IDs, keys and raw reply bytes. Test the export with distinctive dummy values.
4. **Protect navigation during transfers.** [Browser history handling][history] is a useful model. Going back can revisit safe steps. Going forward cannot repeat a write. Simulate a busy transfer, Back, Forward and a changed file selection.
5. **Extend editor tests.** Galena already supports CHIRP. Use the [editor tests][editor] as examples for preserving channel references through move, undo and export. For the planned qdmr import, preview dropped fields and rejected references before applying any replacement. [The upstream mapper][qdmr] documents replacement semantics. A failed import should leave the open file untouched.

## Credit and reuse

Cite W5ADH’s Capsule+ Flasher for the DM-32UV example. Its [NOTICE][notice] traces the site through Capsule Flasher and the DM32 Web CPS project. The planner, region checks, browser navigation, diagnostic history and qdmr mapper credit The RadioFoundry Authors. Keep those credits distinct.

The [site license][license] is MIT. Retain the copyright and permission notices for any copied or adapted portions, preserve file headers and record the source revision. The firmware, emulator, fonts and bundled components have separate notices. Do not infer permission to redistribute them from the site license. Galena includes the parsing portion of [yaml.js][yaml] in [qdmr-yaml.mjs](../tools/galena/qdmr-yaml.mjs), with null-prototype maps and a duplicate-key check for flow maps. The frequency conversion in [qdmr.mjs](../tools/galena/qdmr.mjs) adapts [qdmr.js][qdmr]. The overlap check in DM-32 Backup adapts [protect.js][protect]. See the [retained MIT notice](../LICENSES/Capsule-Plus-MIT.txt). No upstream firmware, emulator, fonts or other assets are included.

[yaml]: https://github.com/w5adh/capsule-plus-flasher/blob/89b1f9a4af5003686a8b9ed932f685cd69fcee45/static/js/codeplug/yaml.js

[recovery]: https://github.com/w5adh/capsule-plus-flasher/blob/89b1f9a4af5003686a8b9ed932f685cd69fcee45/tests/backup-recovery.test.mjs
[plan]: https://github.com/w5adh/capsule-plus-flasher/blob/89b1f9a4af5003686a8b9ed932f685cd69fcee45/static/js/flasher/plan.js
[protect]: https://github.com/w5adh/capsule-plus-flasher/blob/89b1f9a4af5003686a8b9ed932f685cd69fcee45/static/js/flasher/protect.js
[trail]: https://github.com/w5adh/capsule-plus-flasher/blob/89b1f9a4af5003686a8b9ed932f685cd69fcee45/static/js/flasher/trail.js
[history]: https://github.com/w5adh/capsule-plus-flasher/blob/89b1f9a4af5003686a8b9ed932f685cd69fcee45/static/js/flasher/stephistory.js
[editor]: https://github.com/w5adh/capsule-plus-flasher/blob/89b1f9a4af5003686a8b9ed932f685cd69fcee45/tests/chirp-and-channel-clipboard.test.mjs
[qdmr]: https://github.com/w5adh/capsule-plus-flasher/blob/89b1f9a4af5003686a8b9ed932f685cd69fcee45/static/js/codeplug/qdmr.js
[notice]: https://github.com/w5adh/capsule-plus-flasher/blob/89b1f9a4af5003686a8b9ed932f685cd69fcee45/NOTICE
[license]: https://github.com/w5adh/capsule-plus-flasher/blob/89b1f9a4af5003686a8b9ed932f685cd69fcee45/LICENSE

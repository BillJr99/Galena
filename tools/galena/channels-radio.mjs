// SPDX-License-Identifier: GPL-3.0-or-later
// The radio side of the channel page, taken from the shared MIT module rather than copied: which sectors a file
// changes, and how to talk to the cable. One layout (src/chans.h) means a file written here is read by the radio,
// and a second hand-kept copy silently broke before.

import { SECTOR, buildArea } from "../../shared/radioarea/radioarea.mjs";

export { SECTOR };

/// Read one 4 KB sector back off the radio ('L': sector 2 bytes, part 0-3). `cmd` is the page's own PC-link call.
async function readSector(cmd, s) {
  const out = new Uint8Array(SECTOR);
  for (let part = 0; part < 4; part++) {
    const r = await cmd("L", [s & 255, s >> 8, part], 2500, 0, 1024);
    if (!r || r.length !== 1024) throw new Error(`the radio did not answer reading sector ${s} part ${part}`);
    out.set(r, 1024 * part);
  }
  return out;
}

/// What writing this file needs: the sectors that differ, and their bytes, each starting from what was read so an
/// untouched record, member entry or header byte is carried through rather than overwritten.
export async function planForRadio(file, cmd) {
  const area = buildArea(file, {});
  const sectors = {};
  for (const s of area.changed) sectors[s] = await readSector(cmd, s);
  const planned = buildArea(file, sectors);
  return {
    changed: planned.changed,
    sectors: planned.sectors,
    records: planned.records,
    members: planned.members,
    zone: planned.zone,
  };
}

/// Write only the sectors that differ, header last (the radio reloads its zone list when sector 0 lands).
export async function writeToRadio(plan, cmd) {
  const order = [...plan.changed].sort((a, b) => a - b);
  const headerAt = order.indexOf(0);
  if (headerAt >= 0) { order.splice(headerAt, 1); order.push(0); }
  let done = 0;
  for (const s of order) {
    const buf = plan.sectors[s];
    for (let part = 0; part < 4; part++) {
      const r = await cmd("H", [s & 255, s >> 8, part, ...buf.slice(1024 * part, 1024 * part + 1024)], 4000, 0, 1);
      if (!r || !r[0]) throw new Error(`the radio refused the write at sector ${s}`);
    }
    done++;
  }
  return done;
}

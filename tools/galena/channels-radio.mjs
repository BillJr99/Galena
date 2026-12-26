// SPDX-License-Identifier: GPL-3.0-or-later
// The radio side of the channel page, taken from the shared MIT module rather than copied: which sectors a file
// changes, how to read them all, how to write them back, and the backup taken before the first byte goes.
//
// One layout (src/chans.h) means a file written here is read by the radio, and a second hand-kept copy silently
// broke before. The order matters: records first, then the member list, then the header last, because the firmware
// reloads its zones when sector 0 lands (chans.c).

import { SECTOR, RECS, HDR, MEMB, LAST_RECORD_SECTOR, areaSectors, buildArea, sectorCrc } from "../../shared/radioarea/radioarea.mjs";

export { SECTOR };

/// How many sectors the channel area occupies, for the backup: the header, both member sectors and the records.
export const BACKUP_SECTORS = LAST_RECORD_SECTOR + 1;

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

/// The firmware's 'h' answer: area 0, then one CRC-32 per channel-area sector, the zip one (pcread.c).
async function readCrcs(cmd) {
  const r = await cmd("h", [0], 4000, 0, 2 + 4 * 48);
  if (!r || r.length < 2) throw new Error("the radio did not answer 'h' (its sector checksums)");
  const n = r[1];
  const out = [];
  for (let s = 0; s < n; s++) {
    const at = 2 + 4 * s;
    if (at + 4 > r.length) break;
    out.push((r[at] | r[at + 1] << 8 | r[at + 2] << 16 | r[at + 3] * 2 ** 24) >>> 0);
  }
  return out;
}

/// Read every sector a plan needs, with progress, so a long read can say where it is.
async function readArea(cmd, progress) {
  const list = areaSectors();
  const sectors = {};
  let done = 0;
  for (const s of list) {
    sectors[s] = await readSector(cmd, s);
    done++;
    if (progress) progress(done, list.length, `reading sector ${s}`);
  }
  return sectors;
}

/// What writing this file needs. Every sector is read first (there is no erased-sector guess), the backup holds
/// exactly those bytes, and `options.progress(done, total, label)` reports the read.
export async function planForRadio(file, cmd, options = {}) {
  const sectors = await readArea(cmd, options.progress);
  const area = buildArea(file, sectors, options);
  return {
    changed: area.changed,
    sectors: area.sectors,
    records: area.records,
    members: area.members,
    zone: area.zone,
    zones: area.zones,
    backup: packBackup(sectors),
    headerRead: Uint8Array.from(sectors[HDR]),
    crcs: areaSectors().map((s) => sectorCrc(sectors[s])),
  };
}

/// Whether the radio still holds exactly what the plan read, from one 'h' call: the firmware's own CRC for every
/// channel-area sector. A channel edited on the radio after the plan was taken shows up here, which reading only
/// the header cannot see (the header is unchanged while a record sector differs).
export async function planStillHolds(plan, cmd) {
  const list = areaSectors();
  const crc = await readCrcs(cmd);
  for (let i = 0; i < list.length; i++) {
    if (crc[list[i]] === undefined) throw new Error(`the radio did not report sector ${list[i]}'s checksum`);
    if (crc[list[i]] !== plan.crcs[i]) return false;
  }
  return true;
}

/// The header sector as it is now, so a writer can see whether the radio changed since the plan was taken.
export async function readHeader(cmd) {
  return readSector(cmd, HDR);
}

/// Two sector images, byte for byte.
export function sameSector(a, b) {
  if (!a || !b || a.length !== b.length) return false;
  for (let i = 0; i < a.length; i++) if (a[i] !== b[i]) return false;
  return true;
}

/// The sectors as one contiguous run of bytes, sector 0 first: a file the user can keep, and hand back to
/// [`restoreBackup`]. Only the channel area is in it, so a restore never touches anything else on the radio.
export function packBackup(sectors) {
  const out = new Uint8Array(BACKUP_SECTORS * SECTOR);
  for (let s = 0; s < BACKUP_SECTORS; s++) {
    const b = sectors ? sectors[s] : null;
    if (!b || b.length !== SECTOR) throw new Error(`sector ${s} was not read off the radio; no backup to save`);
    out.set(b, s * SECTOR);
  }
  return out;
}

/// The sectors a [`packBackup`] blob holds, or a thrown error when it is not one.
export function unpackBackup(bytes) {
  const b = bytes instanceof Uint8Array ? bytes : Uint8Array.from(bytes || []);
  if (b.length !== BACKUP_SECTORS * SECTOR) {
    throw new Error(`the backup is ${b.length} bytes; a channel backup is ${BACKUP_SECTORS * SECTOR}`);
  }
  const sectors = {};
  for (let s = 0; s < BACKUP_SECTORS; s++) sectors[s] = Uint8Array.from(b.slice(s * SECTOR, (s + 1) * SECTOR));
  return sectors;
}

/// Whether a blob is a channel backup this page may put back: the right length, and a header that says WXC1 or is
/// erased. The CRC is checked per sector as each one is written ([`writeSector`]).
export function checkBackup(bytes) {
  const b = bytes instanceof Uint8Array ? bytes : Uint8Array.from(bytes || []);
  if (b.length !== BACKUP_SECTORS * SECTOR) {
    throw new Error(`the backup is ${b.length} bytes; a channel backup is ${BACKUP_SECTORS * SECTOR}`);
  }
  const wx = b[0] === 0x57 && b[1] === 0x58 && b[2] === 0x43 && b[3] === 0x31;
  let erased = true;
  for (let i = 0; i < SECTOR; i++) if (b[i] !== 0xFF) { erased = false; break; }
  if (!wx && !erased) throw new Error("this is not a Galena channel backup: its header is neither WXC1 nor an erased sector");
  return true;
}

/// Put a backup back, sector by sector and in the same order a plan writes: the records, then the member list, then
/// the header last, so a firmware reloading its zones when sector 0 lands sees the members already there. Used when
/// a write stopped part way: the radio is returned to exactly what it held before, byte for byte.
export async function restoreBackup(backup, cmd) {
  const sectors = unpackBackup(backup);
  const order = [];
  for (let s = RECS; s <= LAST_RECORD_SECTOR; s++) order.push(s);
  for (let s = MEMB; s < RECS; s++) order.push(s);
  order.push(HDR);
  for (const s of order) await writeSector(cmd, sectors[s], s);
  return order.length;
}

/// Write one sector, four parts, then check the firmware's own CRC for it. A mismatch throws before the next
/// sector, so a radio that stored something else stops the run rather than compounding it.
async function writeSector(cmd, buf, s) {
  for (let part = 0; part < 4; part++) {
    const r = await cmd("H", [s & 255, s >> 8, part, ...buf.slice(1024 * part, 1024 * part + 1024)], 4000, 0, 1);
    if (!r || !r[0]) throw new Error(`the radio refused the write at sector ${s}`);
  }
  const crc = await readCrcs(cmd);
  if (crc[s] !== sectorCrc(buf)) {
    throw new Error(`the radio's sector ${s} does not match what was sent; nothing more was written. Restore the channel backup saved before this write.`);
  }
}

/// Write only the sectors that differ: records first, then the member list, then the header last (the radio reloads
/// its zone list when sector 0 lands). Each sector is checked against the firmware's CRC as it goes.
export async function writeToRadio(plan, cmd) {
  const order = [...plan.changed].sort((a, b) => a - b);
  const records = order.filter((s) => s >= RECS);
  const members = order.filter((s) => s >= MEMB && s < RECS);
  const header = order.includes(HDR) ? [HDR] : [];
  let done = 0;
  for (const s of [...records, ...members, ...header]) {
    await writeSector(cmd, plan.sectors[s], s);
    done++;
  }
  return done;
}

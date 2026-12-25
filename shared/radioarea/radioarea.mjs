// SPDX-License-Identifier: MIT
// The radio's channel area: one zone's worth of channels as the 40-byte records the radio keeps, and which 4 KB
// sectors have to be sent for them.
//
// A page does not need to read the whole area before writing. It reads each sector it intends to change ('L'), edits
// only what the file says, and writes back just the sectors whose bytes differ from what was there ('H'). That is the
// "diff-only" part: an untouched record, member entry or header byte is never re-sent.
//
// Record layout (src/chans.h, all little-endian):
//   0 name (14, zero padded)   14 rx Hz (u32)   18 tx Hz (u32, 0 = receive only)
//   22 rx tone (u16)   24 tx tone (u16)   (0 none; CTCSS 0.1 Hz; DCS 0x8000 | octal, 0x4000 inverted)
//   26 flags: bit 0 wide, bit 1 group call, bits 2-3 AM/SSB on FM, bits 4-5 power, bit 6 left out of scans
//   27 digital: 0 FM, 1 DMR, 2 NXDN, 3 P25, 4 NXDN 9600, 6 YSF, 7 M17, 8 D-STAR
//   28 DMR color code (low 4 bits), timeslot 2 (bit 4)   29 squelch   30 talk group or ID (u32)
//   34 receive talk group list
// A free record starts FF FF FF FF at its receive frequency.

import { crc32 } from "./crc32.mjs";

export const SECTOR = 4096;
export const RECORD = 40;
export const HDR = 0;                  // sector 0: "WXC1", the zone table
export const MEMB = 1;                 // sectors 1-2: the zone member list
export const RECS = 3;                 // sector 3 on: the 40-byte channel records
export const ZONES = 128;
export const ZONE_NAME = 16;
export const MEMBERS = 4096;
export const RECORDS = 4000;

const DIGITAL = { FM: 0, DMR: 1, NXDN48: 2, P25: 3, NXDN96: 4, YSF: 6, M17: 7, DSTAR: 8 };
const POWER_BITS = { radio: 0, low: 1, mid: 2, high: 3 };

/// One channel-file channel as the radio's 40-byte record. `rxHz` 0 marks a free record.
export function encodeRecord(channel) {
  const r = new Uint8Array(RECORD);
  const name = String(channel.name ?? "").slice(0, 14);
  for (let i = 0; i < name.length; i++) r[i] = name.charCodeAt(i) & 0x7F;
  const u32 = (o, v) => { r[o] = v & 255; r[o + 1] = (v >> 8) & 255; r[o + 2] = (v >> 16) & 255; r[o + 3] = (v >>> 24) & 255; };
  u32(14, channel.rxHz | 0);
  u32(18, channel.txHz ?? 0);
  const rt = toneBits(channel.rxTone), tt = toneBits(channel.txTone);
  r[22] = rt & 255; r[23] = (rt >> 8) & 255;
  r[24] = tt & 255; r[25] = (tt >> 8) & 255;
  const wide = /NFM|NXDN/.test(channel.mode ?? "") ? 0 : 1;
  r[26] = (wide & 1) | ((POWER_BITS[channel.power] ?? 0) << 4) | (channel.scan === false ? 0x40 : 0);
  r[27] = DIGITAL[channel.mode] ?? 0;
  const d = channel.digital || {};
  r[28] = ((d.colorCode ?? 1) & 15) | (d.slot === 2 ? 0x10 : 0);
  r[29] = Math.max(0, Math.min(10, channel.squelch ?? 0));
  u32(30, d.talkGroup ?? 0);
  return r;
}

function toneBits(tone) {
  if (!tone) return 0;
  if (tone.type === "ctcss") return Math.round(tone.tenthsHz);
  if (tone.type === "dcs") return 0x8000 | (tone.inverted ? 0x4000 : 0) | parseInt(tone.code, 8);
  return 0;
}

/// Where record `i` sits in the area, and the sector(s) a record spans.
function recordSpan(i) {
  const at = RECS * SECTOR + RECORD * i;
  const first = Math.floor(at / SECTOR);
  const last = Math.floor((at + RECORD - 1) / SECTOR);
  return { at, first, last };
}

/// Where member entry `k` sits, and its sector(s).
function memberSpan(k) {
  const at = MEMB * SECTOR + 2 * k;
  const first = Math.floor(at / SECTOR);
  const last = Math.floor((at + 1) / SECTOR);
  return { at, first, last };
}

/// Build the sector images a file needs, starting from the sectors already read off the radio.
///
/// `sectors` maps sector number -> its 4 KB as read with 'L' (missing sectors start FF, which is what an erased flash
/// holds). Returns the same shape plus which of them differ, so the caller sends only those.
export function buildArea(file, sectors = {}) {
  const channels = (file && file.channels) || [];
  const zones = (file && file.zones) || [];
  if (channels.length > RECORDS) throw new Error(`the file has ${channels.length} channels; the radio holds ${RECORDS}`);
  const ff = () => new Uint8Array(SECTOR).fill(0xFF);
  const img = {};
  const take = (s) => (img[s] ? img[s] : (img[s] = (sectors[s] ? Uint8Array.from(sectors[s]) : ff())));

  // The member list: zone by zone, in the order the file lists its zones.
  let memberAt = 0;
  const members = [];
  for (const z of zones) {
    for (const id of z.members || []) {
      const rec = channels.findIndex((c) => c.id === id);
      if (rec < 0) continue;
      members.push(rec);
      const sp = memberSpan(memberAt);
      for (let s = sp.first; s <= sp.last; s++) take(s);
      img[sp.first][sp.at % SECTOR] = rec & 255;
      img[sp.first][(sp.at % SECTOR) + 1] = (rec >> 8) & 255;
      memberAt++;
    }
  }
  if (memberAt > MEMBERS) throw new Error(`the file names ${memberAt} zone members; the radio holds ${MEMBERS}`);
  // The records: this zone's channels go into the first free records. A sector is only touched when a record
  // actually lands in it, so a channel-less file writes no record sector at all.
  let placed = 0;
  const usedRecords = [];
  for (let i = 0; i < channels.length; i++) {
    const rec = firstFreeRecord(img, usedRecords);
    if (rec < 0) break;
    usedRecords.push(rec);
    const r = encodeRecord(channels[i]);
    const sp = recordSpan(rec);
    for (let s = sp.first; s <= sp.last; s++) take(s);
    for (let b = 0; b < RECORD; b++) img[sp.first + Math.floor((sp.at - sp.first * SECTOR + b) / SECTOR)][(sp.at + b) % SECTOR] = r[b];
    placed++;
  }


  // The header. The firmware rewrites only the zone table here; past it the sector holds the receive talk group
  // lists, so every other byte of sector 0 is carried through from what was read.
  const h = take(HDR);
  const existing = zoneTable(h);
  const name = String(zones[0]?.name ?? "Home").slice(0, ZONE_NAME);
  let entry = existing.findIndex((z) => z.name === name);
  if (entry < 0) {
    entry = existing.length;
    if (entry >= ZONES) throw new Error(`the radio already lists ${existing.length} zones; it holds ${ZONES}`);
    for (let i = 0; i < ZONE_NAME; i++) h[16 + 24 * entry + i] = 0;
    for (let i = 0; i < name.length; i++) h[16 + 24 * entry + i] = name.charCodeAt(i) & 0x7F;
  }
  const count = Math.max(existing.length, entry + 1);
  h[0] = 0x57; h[1] = 0x58; h[2] = 0x43; h[3] = 0x31;                 // "WXC1"
  h[4] = count & 255; h[5] = count >> 8;
  const e = 16 + 24 * entry;
  h[e + 16] = 0; h[e + 17] = 0;                                       // this zone's members start at 0
  h[e + 18] = memberAt & 255; h[e + 19] = (memberAt >> 8) & 255;
  h[e + 20] = 3;                                                     // shown and ticked, channel mode

  const changed = Object.keys(img).map(Number).filter((s) => {
    const now = sectors[s];
    if (!now || now.length !== SECTOR) return true;
    const a = img[s], b = now;
    for (let i = 0; i < SECTOR; i++) if (a[i] !== b[i]) return true;
    return false;
  });
  return { sectors: img, changed, records: placed, members: memberAt, zone: entry };
}

/// The first record the radio is not using. Reads only: it never fills a sector, so a file with no channels
/// does not mark record sectors as changed.
function firstFreeRecord(img, used) {
  const free = (r) => {
    const sp = recordSpan(r), off = sp.at % SECTOR;
    const s = img[sp.first];
    if (!s) return true;                       // nothing read yet: an erased sector is free
    return (s[off] | s[off + 1] << 8 | s[off + 2] << 16 | s[off + 3] * 2 ** 24) === 0xFFFFFFFF;
  };
  for (let r = 0; r < RECORDS; r++) if (!used.includes(r) && free(r)) return r;
  return -1;
}


/// Zone entries already in a header sector: [{name, first, n}], in the radio's own reading: the count in the header
/// is taken at its word (chans_load), a name byte of 0xFF ends it, and an entry with no name becomes "Zone".
function zoneTable(sector) {
  const out = [];
  if (sector[0] !== 0x57 || sector[1] !== 0x58 || sector[2] !== 0x43 || sector[3] !== 0x31) return out;
  const n = Math.min((sector[4] | sector[5] << 8), ZONES);
  for (let z = 0; z < n; z++) {
    const e = 16 + 24 * z;
    let name = "";
    for (let i = 0; i < ZONE_NAME && sector[e + i] && sector[e + i] !== 0xFF; i++) {
      const c = sector[e + i];
      name += String.fromCharCode(c >= 32 && c < 127 ? c : "?");
    }
    out.push({
      name: name || "Zone",
      first: sector[e + 16] | sector[e + 17] << 8,
      n: sector[e + 18] | sector[e + 19] << 8,
    });
  }
  return out;
}

/// A sector's CRC-32, the same value the firmware reports for 'h'.
export function sectorCrc(bytes) { return crc32(bytes); }

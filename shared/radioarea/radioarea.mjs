// SPDX-License-Identifier: MIT
// The radio's channel area: the 4 KB sectors a channel file needs, starting from what was read off the radio.
//
// Nothing here guesses. A page reads the header, both member sectors and every record sector with 'L' before it
// plans, because a sector that was never read cannot tell a used record from an erased one. buildArea throws when
// one of those sectors is missing, so a half-read radio is never written from.
//
// Record layout (src/chans.h, all little-endian):
//   0 name (14, zero padded)   14 rx Hz (u32)   18 tx Hz (u32, 0 = receive only)
//   22 rx tone (u16)   24 tx tone (u16)   (0 none; CTCSS 0.1 Hz; DCS 0x8000 | octal, 0x4000 inverted)
//   26 flags: bit 0 wide, bit 1 group call, bits 2-3 AM/SSB on FM, bits 4-5 power, bit 6 left out of scans,
//      bit 7 our name in the P25 low speed data (the channel file's extra.galena.alias)
//   27 digital: 0 FM, 1 DMR, 2 NXDN, 3 P25, 4 NXDN 9600, 5 dPMR, 6 YSF, 7 M17, 8 D-STAR
//   28 DMR color code (low 4 bits), timeslot 2 (bit 4)   29 squelch   30 talk group or ID (u32)
//   34 receive talk group list
// A free record starts FF FF FF FF at its receive frequency, offset 14 (src/chans.h:9).
//
// The area is one contiguous run of sectors: 0 the header, 1-2 the zone member list, 3 on the 40-byte records.
// Records and members are packed, so one can straddle two sectors; the writers go byte by byte for that reason.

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

/// The last sector a record can touch: 4000 records of 40 bytes start at sector 3.
export const LAST_RECORD_SECTOR = RECS + Math.ceil(RECORDS * RECORD / SECTOR) - 1;

const DIGITAL = { FM: 0, DMR: 1, NXDN48: 2, P25: 3, NXDN96: 4, dPMR: 5, YSF: 6, M17: 7, DSTAR: 8 };
const POWER_BITS = { radio: 0, low: 1, mid: 2, high: 3 };

/// Every sector a plan needs: the header, both member sectors and all the record sectors. About 172 KB.
export function areaSectors() {
  const out = [HDR, MEMB, MEMB + 1];
  for (let s = RECS; s <= LAST_RECORD_SECTOR; s++) out.push(s);
  return out;
}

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
  const receiveMode = channel.mode === "AM" ? 1 : (channel.mode === "USB" || channel.mode === "LSB") ? 2 : 0;
  const d = channel.digital || {};
  const alias = channel.extra?.galena?.alias ?? channel.alias;
  r[26] = (wide & 1) | (d.group ? 2 : 0) | (receiveMode << 2) | ((POWER_BITS[channel.power] ?? 0) << 4) | (channel.scan === false ? 0x40 : 0) | (alias ? 0x80 : 0);
  r[27] = DIGITAL[channel.mode] ?? 0;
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

/// `n` bytes at an absolute position, across a sector boundary if they have to. `read` holds every sector.
function bytesAt(read, at, n) {
  const out = new Uint8Array(n);
  for (let i = 0; i < n; i++) {
    const a = at + i, sec = read[Math.floor(a / SECTOR)];
    if (!sec) throw new Error(`sector ${Math.floor(a / SECTOR)} was not read off the radio`);
    out[i] = sec[a % SECTOR];
  }
  return out;
}

/// Four bytes at an absolute position, as unsigned (`>>> 0`): a plain `|` gives -1 where the flash holds FFFFFFFF.
function u32At(read, at) {
  const b = bytesAt(read, at, 4);
  return (b[0] | b[1] << 8 | b[2] << 16 | b[3] * 2 ** 24) >>> 0;
}

/// Put two bytes at an absolute position, across a sector boundary if they have to. A member entry is a u16, so
/// this writes exactly its two bytes: a four-byte write would land on the entry after it and zero that record.
function putU16(img, at, v) {
  for (let i = 0; i < 2; i++) img[Math.floor((at + i) / SECTOR)][(at + i) % SECTOR] = (v >>> (8 * i)) & 255;
}

/// The first record neither in use on the radio nor already given to a channel of this plan.
function firstFreeRecord(read, used, claimed) {
  for (let r = 0; r < RECORDS; r++) {
    if (used[r] || claimed[r]) continue;
    return r;
  }
  return -1;
}

// Compare only fields the channel file can express. A marked digital record
// stores settings where legacy records store tones. Match it to an empty tone
// pair, but keep the original record intact when writing the plan.
function channelKey(record) {
  const key = record.slice(0, 34);
  if (key[27] >= 1 && key[27] <= 8 && key[28] !== 0xFF && (key[28] & 0x80)) key.fill(0, 22, 26);
  key[28] &= 0x1F;
  return String.fromCharCode(...key);
}

/// Zone entries already in a header sector: [{name, first, n}], in the radio's own reading: the count in the header
/// is taken at its word (chans_load), a name byte of 0xFF ends it, and an entry with no name becomes "Zone". A
/// range the radio itself would reject (chans.c:45) reads as no members.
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
    let first = sector[e + 16] | sector[e + 17] << 8;
    let count = sector[e + 18] | sector[e + 19] << 8;
    if (first >= MEMBERS || first + count > MEMBERS) count = 0;
    out.push({ name: name || "Zone", first, n: count });
  }
  return out;
}

/// Build the sector images a file needs, starting from the sectors read off the radio.
///
/// `sectors` maps sector number -> its 4 KB as read with 'L'. Every sector [`areaSectors`] names must be there:
/// buildArea throws rather than treat an unread sector as erased. Nothing is assumed about a sector that was not
/// read, so a record in use is never overwritten.
///
/// Every channel in the file gets a free record first, then the zones' members hold those record numbers. Members
/// are appended after the highest `first + n` of the zones already on the radio, so an existing member list is
/// never walked over; no room is a refusal. Each of the file's zones becomes its own entry: a name the radio
/// already has is passed to `options.duplicate(name)`, which answers "replace" or "add" (and may answer "add" to
/// put it beside the old one); with no answer given, a duplicate is an error rather than a silent overwrite.
///
/// Returns the sectors, which of them differ, how many records were placed, how many members were appended, and the
/// zone entries the file got.
export function buildArea(file, sectors = {}, options = {}) {
  const channels = (file && file.channels) || [];
  const zones = (file && file.zones) || [];
  if (channels.length > RECORDS) throw new Error(`the file has ${channels.length} channels; the radio holds ${RECORDS}`);
  for (const s of areaSectors()) {
    const b = sectors[s];
    if (!b || b.length !== SECTOR) throw new Error(`sector ${s} was not read off the radio; read the whole channel area before writing`);
  }
  const read = {};
  for (const s of areaSectors()) read[s] = Uint8Array.from(sectors[s]);

  // Reuse exact matches anywhere. Only a replacement can keep extra settings
  // from an existing member of the same zone.
  const indexOf = new Map(channels.map((c, i) => [String(c && c.id), i]));
  const enc = channels.map((c) => encodeRecord(c));
  const used = new Uint8Array(RECORDS);      // the radio is using this record
  const claimed = new Uint8Array(RECORDS);   // this plan has given it to a channel
  const byBytes = new Map();
  const records = [];
  for (let r = 0; r < RECORDS; r++) {
    const sp = recordSpan(r);
    if (u32At(read, sp.at + 14) === 0xFFFFFFFF) continue;
    used[r] = 1;
    records[r] = bytesAt(read, sp.at, RECORD);
    const key = String.fromCharCode(...records[r]);
    if (!byBytes.has(key)) byBytes.set(key, []);
    byBytes.get(key).push(r);
  }

  // Two zones with one name in the same file are the file's own mistake, not a name the radio already has: say so
  // before asking anything about the radio.
  const seenNames = new Set();
  for (const z of zones) {
    const name = String((z && z.name) ?? "").slice(0, ZONE_NAME);
    if (!name) throw new Error("a zone in the file has no name");
    if (seenNames.has(name)) throw new Error(`the file has two zones named ${name}`);
    seenNames.add(name);
  }

  // The zones: keep the radio's entries, then the file's zones. A repeated name is the caller's choice.
  const entries = zoneTable(read[HDR]).map((z) => ({ ...z }));
  const wanted = [];
  for (const z of zones) {
    const name = String((z && z.name) ?? "").slice(0, ZONE_NAME);
    if (!name) throw new Error("a zone in the file has no name");
    let entry = null, replace = false;
    const at = entries.findIndex((e) => e.name === name);
    if (at >= 0) {
      const answer = typeof options.duplicate === "function" ? options.duplicate(name) : null;
      if (answer === "replace") { entry = entries[at]; replace = true; }
      else if (answer === "add") entry = null;
      else throw new Error(`the radio already has a zone named ${name}; choose replace it or add one beside it`);
    }
    if (!entry) {
      if (entries.length >= ZONES) throw new Error(`the radio already lists ${entries.length} zones; it holds ${ZONES}`);
      entry = { name, first: 0, n: 0 };
      entries.push(entry);
    }
    wanted.push({ name, entry, replace, members: Array.isArray(z.members) ? z.members : [] });
  }
  for (const w of wanted) if (w.replace) { w.oldFirst = w.entry.first; w.oldN = w.entry.n; }

  // Where each of the file's zones starts in the member list. A zone added beside the ones there goes after the
  // highest first+n of every zone, so no existing member list is walked over (chans.c: a zone's members must be
  // last for chans_append). A zone that replaces an existing one keeps that zone's own place and rewrites its list
  // in place, which is what makes planning the same file twice change nothing; it may only grow until the next
  // zone's list, or the whole file is refused before a byte is written.
  let base = 0;
  for (const e of entries) if (e.first + e.n > base) base = e.first + e.n;
  const memberValue = (src, k) => {
    const at = MEMB * SECTOR + 2 * k;
    return src[Math.floor(at / SECTOR)][at % SECTOR] | src[Math.floor((at + 1) / SECTOR)][(at + 1) % SECTOR] << 8;
  };

  const candidates = new Map();
  for (const w of wanted) {
    if (!w.replace) continue;
    const local = new Map();
    for (let k = w.oldFirst; k < w.oldFirst + w.oldN; k++) {
      const r = memberValue(read, k);
      if (!used[r]) continue;
      const key = channelKey(records[r]);
      if (!local.has(key)) local.set(key, []);
      local.get(key).push(r);
    }
    for (const id of w.members) {
      const i = indexOf.get(String(id));
      if (i === undefined) continue;
      const matches = local.get(channelKey(enc[i]));
      if (!matches) continue;
      if (!candidates.has(i)) candidates.set(i, new Set());
      for (const r of matches) candidates.get(i).add(r);
    }
  }

  const recOf = new Array(channels.length).fill(-1);
  for (let i = 0; i < channels.length; i++) {
    const matches = Array.from(candidates.get(i) || []).filter((r) => !claimed[r]);
    let rec = matches[0] ?? -1;
    if (matches.some((r) => !records[r].every((v, j) => v === records[rec][j]))) {
      throw new Error(`channel ${channels[i].id} matches more than one record (${matches.join(", ")}) with different settings`);
    }
    if (rec < 0) {
      const held = byBytes.get(String.fromCharCode(...enc[i]));
      if (held) for (const r of held) if (!claimed[r]) { rec = r; break; }
    }
    if (rec < 0) rec = firstFreeRecord(read, used, claimed);
    if (rec < 0) {
      let inUse = 0;
      for (let r = 0; r < RECORDS; r++) if (used[r]) inUse++;
      throw new Error(`${channels.length - i} of ${channels.length} channels did not fit: the radio holds ${RECORDS} records and ${inUse} are in use`);
    }
    claimed[rec] = 1;
    recOf[i] = rec;
  }

  const memberAt = [];
  for (const w of wanted) {
    const recs = [];
    for (const id of w.members) {
      const i = indexOf.get(String(id));
      if (i === undefined) throw new Error(`zone ${w.name} names ${id}, which is not a channel in the file`);
      recs.push(recOf[i]);
    }
    let start;
    if (w.replace) {
      start = w.entry.first;
      let limit = MEMBERS;
      for (const e of entries) if (e !== w.entry && e.first > start && e.first < limit) limit = e.first;
      if (start + recs.length > limit) {
        throw new Error(`zone ${w.name} needs ${recs.length} member entries and only ${limit - start} fit before the next zone on the radio; the write was refused`);
      }
    } else {
      start = base;
      if (start + recs.length > MEMBERS) {
        throw new Error(`the zones need ${start + recs.length} member entries; the radio holds ${MEMBERS}`);
      }
    }
    w.entry.first = start;
    w.entry.n = recs.length;
    memberAt.push({ start, recs });
    if (start + recs.length > base) base = start + recs.length;
  }

  const img = {};
  for (const s of areaSectors()) img[s] = Uint8Array.from(read[s]);

  // A reused record already has the right bytes, including any settings
  // the channel file cannot express.
  for (let i = 0; i < channels.length; i++) {
    if (used[recOf[i]]) continue;
    const r = enc[i];
    const a = recordSpan(recOf[i]).at;
    for (let b = 0; b < RECORD; b++) img[Math.floor((a + b) / SECTOR)][(a + b) % SECTOR] = r[b];
  }

  // The members, at each zone's own place. Each is the record number, not the file's index.
  let memberCount = 0;
  for (const { start, recs } of memberAt) {
    for (let i = 0; i < recs.length; i++) putU16(img, MEMB * SECTOR + 2 * (start + i), recs[i]);
    memberCount += recs.length;
  }

  // A replaced zone's old records go back to free once no zone of the new plan holds them any more, the way the
  // firmware's chans_remove does: otherwise every replace leaves its records behind until all 4000 are used. A
  // member entry names a record, so `first`/`n` are read as the list they index; a record another zone still
  // holds, or one this file's channels now occupies, is left exactly as it was.
  const heldAfter = new Uint8Array(RECORDS);
  for (const e of entries) {
    for (let k = e.first; k < e.first + e.n; k++) {
      const v = memberValue(img, k);
      if (v < RECORDS) heldAfter[v] = 1;
    }
  }
  for (const w of wanted) {
    if (!w.replace) continue;
    for (let k = w.oldFirst; k < w.oldFirst + w.oldN; k++) {
      const v = memberValue(read, k);          // what the old list held, before the new one overwrote it
      if (v >= RECORDS || heldAfter[v] || claimed[v]) continue;
      const at = recordSpan(v).at + 14;        // a free record is FFFFFFFF at its receive frequency
      for (let i = 0; i < 4; i++) img[Math.floor((at + i) / SECTOR)][(at + i) % SECTOR] = 0xFF;
    }
  }

  // The header. The firmware rewrites only the zone table here; past it the sector holds the receive talk group
  // lists, so every other byte of sector 0 is carried through from what was read.
  const h = img[HDR];
  h[0] = 0x57; h[1] = 0x58; h[2] = 0x43; h[3] = 0x31;                 // "WXC1"
  h[4] = entries.length & 255; h[5] = entries.length >> 8;
  const existingNames = new Set(zoneTable(read[HDR]).map((z) => z.name));
  for (let i = 0; i < entries.length; i++) {
    const e = entries[i], atE = 16 + 24 * i;
    const isNew = !existingNames.has(e.name) || wanted.some((w) => w.entry === e);
    if (!isNew) continue;                       // an untouched zone stays byte for byte
    h.fill(0, atE, atE + 24);
    for (let c = 0; c < e.name.length; c++) h[atE + c] = e.name.charCodeAt(c) & 0x7F;
    h[atE + 16] = e.first & 255; h[atE + 17] = e.first >> 8;
    h[atE + 18] = e.n & 255; h[atE + 19] = e.n >> 8;
    h[atE + 20] = 3;                            // shown and ticked, channel mode
  }

  const changed = areaSectors().filter((s) => {
    const a = img[s], b = read[s];
    for (let i = 0; i < SECTOR; i++) if (a[i] !== b[i]) return true;
    return false;
  });
  return {
    sectors: img,
    changed,
    records: channels.length,
    members: memberCount,
    zone: wanted.length ? entries.indexOf(wanted[0].entry) : -1,
    zones: wanted.map((w) => ({ name: w.name, entry: entries.indexOf(w.entry), first: w.entry.first, n: w.entry.n })),
  };
}

/// A sector's CRC-32, the same value the firmware reports for 'h'.
export function sectorCrc(bytes) { return crc32(bytes); }

// SPDX-License-Identifier: MIT
// The radio channel area's unit tests: a record's bytes, which sectors a file changes, and that an unchanged
// sector is never written again.

import test from "node:test";
import assert from "node:assert/strict";
import { encodeRecord, buildArea, sectorCrc, RECORD, SECTOR } from "./radioarea.mjs";
import { crc32 } from "./crc32.mjs";

const ch = (over = {}) => ({
  id: "c1", name: "Made Up A", rxHz: 146940000, txHz: 146340000, mode: "NFM",
  rxTone: null, txTone: null, power: "high", scan: true, squelch: 1, digital: null, extra: null, ...over,
});

const file = (channels, zones) => ({ format: "radio-channels", version: 1, channels, zones });
const oneZone = (chs) => [file(chs, [{ name: "Home", members: chs.map((c) => c.id) }])];

test("the CRC is the zip one", () => {
  assert.equal(crc32(new TextEncoder().encode("123456789")), 0xCBF43926);
});

test("a record is 40 bytes with the name, frequencies and tones where chans.h puts them", () => {
  const r = encodeRecord(ch());
  assert.equal(r.length, RECORD);
  assert.equal(String.fromCharCode(...r.slice(0, 9)), "Made Up A");
  const u32 = (o) => r[o] | r[o + 1] << 8 | r[o + 2] << 16 | r[o + 3] * 2 ** 24;
  assert.equal(u32(14), 146940000);
  assert.equal(u32(18), 146340000);
  // high power is bits 4-5 of flags; NFM leaves the wide bit clear
  assert.equal((r[26] >> 4) & 3, 3);
  assert.equal(r[26] & 1, 0);
});

test("a receive-only channel writes tx Hz as 0", () => {
  const r = encodeRecord(ch({ txHz: null }));
  assert.equal(r[18] | r[19] << 8 | r[20] << 16 | r[21] * 2 ** 24, 0);
});

test("a CTCSS tone keeps its 0.1 Hz value; DCS sets the flag and inversion bits", () => {
  assert.equal(encodeRecord(ch({ rxTone: { type: "ctcss", tenthsHz: 1230 } }))[22], 1230 & 255);
  const dcs = encodeRecord(ch({ txTone: { type: "dcs", code: "047", inverted: true } }));
  assert.equal(dcs[24] | dcs[25] << 8, 0x8000 | 0x4000 | parseInt("047", 8));
});

test("a channel left out of scans sets flags bit 6", () => {
  assert.equal(encodeRecord(ch({ scan: false }))[26] & 0x40, 0x40);
  assert.equal(encodeRecord(ch({ scan: true }))[26] & 0x40, 0);
});

test("the digital byte follows chans.h and a talk group lands at offset 30", () => {
  const r = encodeRecord(ch({ mode: "P25", digital: { colorCode: 5, slot: 2, talkGroup: 9 } }));
  assert.equal(r[27], 3);
  assert.equal(r[28] & 15, 5);
  assert.equal(r[28] & 0x10, 0x10);
  assert.equal(r[30] | r[31] << 8 | r[32] << 16 | r[33] * 2 ** 24, 9);
});

test("an erased radio gets the header, member list and record sectors", () => {
  const [f] = oneZone([ch()]);
  const plan = buildArea(f, {});
  assert.ok(plan.changed.includes(0), "header");
  assert.ok(plan.changed.includes(1), "member list");
  assert.ok(plan.changed.includes(3), "first record sector");
  assert.equal(plan.records, 1);
  assert.equal(plan.members, 1);
});

test("the header says WXC1, names the zone and counts its members", () => {
  const [f] = oneZone([ch(), ch({ id: "c2", name: "Simplex" })]);
  const plan = buildArea(f, {});
  const h = plan.sectors[0];
  assert.equal(String.fromCharCode(h[0], h[1], h[2], h[3]), "WXC1");
  assert.equal(h[4], 1, "one zone");
  assert.equal(String.fromCharCode(...h.slice(16, 20)).trim(), "Home");
  assert.equal(h[16 + 18] | h[16 + 19] << 8, 2, "two members");
});

test("rebuilding from what was just built changes nothing", () => {
  // The diff-only property: write once, then plan again from those exact sectors.
  const [f] = oneZone([ch()]);
  const first = buildArea(f, {});
  const second = buildArea(f, first.sectors);
  assert.deepEqual(second.changed, []);
});

test("changing one channel changes only its record's sector, not the whole area", () => {
  const [f] = oneZone([ch()]);
  const first = buildArea(f, {});
  const moved = buildArea(oneZone([ch({ rxHz: 145270000 })])[0], first.sectors);
  assert.deepEqual(moved.changed, [3], "only the record sector differs");
});

test("an existing zone in the radio is kept and this file's zone is appended after it", () => {
  const header = new Uint8Array(SECTOR).fill(0xFF);
  header[0] = 0x57; header[1] = 0x58; header[2] = 0x43; header[3] = 0x31;
  header[4] = 2; header[5] = 0;                    // two zones already there
  const e = 16;
  const oldName = "Old Zone";
  for (let i = 0; i < oldName.length; i++) header[e + i] = oldName.charCodeAt(i) & 0x7F;
  header[e + 16] = 0; header[e + 17] = 0; header[e + 18] = 1; header[e + 19] = 0;
  // a second entry, blank: the radio reads it as "Zone" with no members, and this file's zone goes after both
  const plan = buildArea(oneZone([ch()])[0], { 0: header });
  assert.equal(plan.zone, 2, "third entry");
  assert.equal(plan.sectors[0][4], 3, "zone count now three");
  assert.equal(String.fromCharCode(...plan.sectors[0].slice(e, e + 8)), "Old Zone", "the existing zone is untouched");
});
test("more channels than the radio holds is refused, not truncated", () => {
  const many = Array.from({ length: 4001 }, (_, i) => ch({ id: "c" + i }));
  assert.throws(() => buildArea(file(many, []), {}), /holds 4000/);
});

test("sectorCrc agrees with the shared crc32", () => {
  assert.equal(sectorCrc(new TextEncoder().encode("123456789")), 0xCBF43926);
});

// SPDX-License-Identifier: MIT
// The radio channel area's unit tests: a record's bytes, which sectors a file changes, and that what the radio
// already holds is never overwritten. Every plan starts from sectors that were "read", because a sector nobody
// read cannot tell a used record from an erased one.

import test from "node:test";
import assert from "node:assert/strict";
import {
  encodeRecord, buildArea, sectorCrc, areaSectors, RECORD, SECTOR, RECS, MEMB, MEMBERS, RECORDS,
} from "./radioarea.mjs";
import { crc32 } from "./crc32.mjs";

const ch = (over = {}) => ({
  id: "c1", name: "Made Up A", rxHz: 146940000, txHz: 146340000, mode: "NFM",
  rxTone: null, txTone: null, power: "high", scan: true, squelch: 1, digital: null, extra: null, ...over,
});

const file = (channels, zones) => ({ format: "radio-channels", version: 1, channels, zones });
const oneZone = (chs) => [file(chs, [{ name: "Home", members: chs.map((c) => c.id) }])];

/// Every sector a plan needs, erased (all FF).
const blankArea = () => Object.fromEntries(areaSectors().map((s) => [s, new Uint8Array(SECTOR).fill(0xFF)]));

/// Write one record's bytes at record `i`, across a sector boundary if it has to.
function putRecord(area, i, record) {
  const at = RECS * SECTOR + RECORD * i;
  for (let b = 0; b < RECORD; b++) area[Math.floor((at + b) / SECTOR)][(at + b) % SECTOR] = record[b];
}

const recordAt = (sectors, i) => {
  const at = RECS * SECTOR + RECORD * i, out = [];
  for (let b = 0; b < RECORD; b++) out.push(sectors[Math.floor((at + b) / SECTOR)][(at + b) % SECTOR]);
  return Uint8Array.from(out);
};

/// A radio with `n` used records and a two-zone member list, as the probes make one.
function usedRadio(n) {
  const area = blankArea();
  for (let i = 0; i < n; i++) putRecord(area, i, encodeRecord(ch({ id: "o" + i, name: "OLD" + i, rxHz: 146000000 + i * 5000 })));
  const h = area[0];
  h.set([0x57, 0x58, 0x43, 0x31, 2, 0]);
  const zone = (e, name, first, count) => {
    const at = 16 + 24 * e;
    h.fill(0, at, at + 24);
    for (let i = 0; i < name.length; i++) h[at + i] = name.charCodeAt(i) & 0x7F;
    h.set([first & 255, first >> 8, count & 255, count >> 8, 3], at + 16);
  };
  zone(0, "Local", 0, Math.min(n, 100));
  zone(1, "Travel", 100, Math.max(0, n - 100));
  for (let k = 0; k < n; k++) {
    const at = SECTOR + 2 * k;
    area[Math.floor(at / SECTOR)][at % SECTOR] = k & 255;
    area[Math.floor((at + 1) / SECTOR)][(at + 1) % SECTOR] = k >> 8;
  }
  return area;
}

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

test("the P25 name switch is flags bit 7, off by default, carried in extra.galena.alias", () => {
  assert.equal(encodeRecord(ch())[26] & 0x80, 0);
  assert.equal(encodeRecord(ch({ extra: { galena: { alias: true } } }))[26] & 0x80, 0x80);
  assert.equal(encodeRecord(ch({ extra: { galena: { alias: false } } }))[26] & 0x80, 0);
  assert.equal(encodeRecord(ch({ extra: { galena: { alias: true } }, scan: false }))[26] & 0xC0, 0xC0,
    "bit 7 and bit 6 live in the same byte");
});

test("the digital byte follows chans.h and a talk group lands at offset 30", () => {
  const r = encodeRecord(ch({ mode: "P25", digital: { colorCode: 5, slot: 2, talkGroup: 9 } }));
  assert.equal(r[27], 3);
  assert.equal(r[28] & 15, 5);
  assert.equal(r[28] & 0x10, 0x10);
  assert.equal(r[30] | r[31] << 8 | r[32] << 16 | r[33] * 2 ** 24, 9);
});

test("dPMR is digital mode 5", () => {
  assert.equal(encodeRecord(ch({ mode: "dPMR" }))[27], 5);
});

test("the shared layout vector encodes to the firmware's 40 bytes", () => {
  // The same synthetic channel is VECTOR in tests/chans_layout_test.c.
  // An S4 record change must update both together.
  const r = encodeRecord({
    id: "vec", name: "VEC-DMR-01", rxHz: 438425000, txHz: 430850000, mode: "DMR",
    rxTone: { type: "ctcss", tenthsHz: 885 }, txTone: { type: "dcs", code: "047", inverted: false },
    power: "mid", scan: true, squelch: 0,
    digital: { colorCode: 1, slot: 2, talkGroup: 9 }, extra: null,
  });
  assert.equal(Buffer.from(r).toString("hex"),
    "5645432d444d522d303100000000a8d5211ad03fae19750327802101110009000000000000000000");
});

test("a sector nobody read is refused, not taken for erased", () => {
  assert.throws(() => buildArea(oneZone([ch()])[0], {}), /was not read off the radio/);
  const half = blankArea();
  delete half[3];
  assert.throws(() => buildArea(oneZone([ch()])[0], half), /sector 3 was not read/);
});

test("an erased radio gets the header, member list and record sectors", () => {
  const [f] = oneZone([ch()]);
  const plan = buildArea(f, blankArea());
  assert.ok(plan.changed.includes(0), "header");
  assert.ok(plan.changed.includes(1), "member list");
  assert.ok(plan.changed.includes(3), "first record sector");
  assert.equal(plan.records, 1);
  assert.equal(plan.members, 1);
});

test("the header says WXC1, names the zone and counts its members", () => {
  const [f] = oneZone([ch(), ch({ id: "c2", name: "Simplex" })]);
  const plan = buildArea(f, blankArea());
  const h = plan.sectors[0];
  assert.equal(String.fromCharCode(h[0], h[1], h[2], h[3]), "WXC1");
  assert.equal(h[4], 1, "one zone");
  assert.equal(String.fromCharCode(...h.slice(16, 20)).trim(), "Home");
  assert.equal(h[16 + 18] | h[16 + 19] << 8, 2, "two members");
});

test("rebuilding from what was just built changes nothing", () => {
  const [f] = oneZone([ch()]);
  const first = buildArea(f, blankArea());
  // The zone name is now on the radio; choosing "replace it" rewrites the same zone in place.
  const second = buildArea(f, first.sectors, { duplicate: () => "replace" });
  assert.deepEqual(second.changed, []);
});

test("changing one channel moves it to the next free record, frees the old one, and touches nothing else", () => {
  const [f] = oneZone([ch(), ch({ id: "c2", name: "Simplex" })]);
  const first = buildArea(f, blankArea());
  const before1 = recordAt(first.sectors, 1);
  const moved = buildArea(oneZone([ch({ rxHz: 145270000 }), ch({ id: "c2", name: "Simplex" })])[0],
    first.sectors, { duplicate: () => "replace" });
  const freed = recordAt(moved.sectors, 0);
  assert.equal((freed[14] | freed[15] << 8 | freed[16] << 16 | freed[17] * 2 ** 24) >>> 0, 0xFFFFFFFF,
    "the replaced zone's old record for the changed channel goes back to free");
  assert.deepEqual(recordAt(moved.sectors, 1), before1, "the unchanged channel keeps its record");
  const movedRec = recordAt(moved.sectors, 2);
  assert.equal(String.fromCharCode(...movedRec.slice(0, 9)), "Made Up A", "the changed channel went into the next free record");
  assert.equal(movedRec[14] | movedRec[15] << 8 | movedRec[16] << 16 | movedRec[17] * 2 ** 24, 145270000);
});

test("an existing zone in the radio is kept and this file's zone is appended after it", () => {
  const area = usedRadio(1);
  const plan = buildArea(oneZone([ch()])[0], area);
  assert.equal(plan.zone, 2, "third entry");
  assert.equal(plan.sectors[0][4], 3, "zone count now three");
  assert.equal(String.fromCharCode(...plan.sectors[0].slice(16, 24)).replace(/\0+$/, ""), "Local", "the existing zone is untouched");
});

test("a record is free only at its receive frequency, offset 14", () => {
  const area = blankArea();
  const r = encodeRecord(ch({ name: "Used" }));
  r.fill(0xFF, 0, 14);              // the name is gone; the receive frequency still says this record is held
  putRecord(area, 0, r);
  const plan = buildArea(file([ch({ id: "c2", name: "Second" })], []), area);
  assert.equal(plan.records, 1);
  assert.deepEqual(recordAt(plan.sectors, 0), r, "the held record is left alone");
  assert.equal(String.fromCharCode(...recordAt(plan.sectors, 1).slice(0, 6)), "Second", "the free record is number 1");
});

test("a free record in the middle is used, and the ones around it stay", () => {
  const area = usedRadio(3);
  // record 1 free: wipe its receive frequency to FFFFFFFF
  const at = RECS * SECTOR + RECORD * 1 + 14;
  for (let i = 0; i < 4; i++) area[Math.floor((at + i) / SECTOR)][(at + i) % SECTOR] = 0xFF;
  const before0 = recordAt(area, 0), before2 = recordAt(area, 2);
  const plan = buildArea(file([ch({ id: "new", name: "Middle" })], []), area);
  assert.equal(plan.records, 1);
  assert.deepEqual(recordAt(plan.sectors, 0), before0);
  assert.deepEqual(recordAt(plan.sectors, 2), before2);
  assert.equal(String.fromCharCode(...recordAt(plan.sectors, 1).slice(0, 6)), "Middle", "the hole is filled");
});

test("a record that straddles two sectors lands whole", () => {
  // Records are packed, so some start 8 bytes before a sector boundary. 307 is the first of those.
  const area = blankArea();
  for (let i = 0; i < 307; i++) putRecord(area, i, encodeRecord(ch({ id: "o" + i, name: "old" + i })));
  const plan = buildArea(file([ch({ id: "new", name: "Straddle" })], []), area);
  const want = encodeRecord(ch({ id: "new", name: "Straddle" }));
  assert.deepEqual(recordAt(plan.sectors, 307), want, "all 40 bytes, across the boundary");
  assert.equal(plan.changed.includes(6), true, "the next sector was written too");
});

test("members go after the zones already on the radio, and old members are untouched", () => {
  const area = usedRadio(150);
  const before = Uint8Array.from(area[1]);
  const plan = buildArea(file([ch({ id: "n", name: "New" })], [{ name: "Club", members: ["n"] }]), area);
  assert.equal(plan.zones[0].first, 150, "after Local and Travel");
  assert.equal(plan.sectors[1][0], before[0], "the old list starts as it was");
  assert.equal(plan.sectors[1][2 * 150], 150, "the new member names record 150");
});

test("each of the file's zones becomes its own entry", () => {
  const plan = buildArea(file([ch({ id: "a" }), ch({ id: "b" })],
    [{ name: "Club", members: ["a"] }, { name: "Event", members: ["b"] }]), blankArea());
  assert.deepEqual(plan.zones.map((z) => z.name), ["Club", "Event"]);
  assert.deepEqual(plan.zones.map((z) => z.n), [1, 1]);
  assert.equal(plan.sectors[0][4], 2, "two zones");
});

test("a zone name the radio already has is replaced only when asked", () => {
  const area = usedRadio(1);
  const f = file([ch({ id: "n", name: "New" })], [{ name: "Local", members: ["n"] }]);
  assert.throws(() => buildArea(f, area), /already has a zone named Local/);
  const added = buildArea(f, area, { duplicate: () => "add" });
  assert.equal(added.sectors[0][4], 3, "a copy beside the old one");
  const replaced = buildArea(f, area, { duplicate: () => "replace" });
  assert.equal(replaced.sectors[0][4], 2, "still two zones");
  assert.equal(replaced.zones[0].entry, 0, "the old entry is the one rewritten");
  assert.equal(String.fromCharCode(...replaced.sectors[0].slice(16, 21)), "Local", "under the same name");
});

test("more channels than the radio holds is refused, not truncated", () => {
  const many = Array.from({ length: RECORDS + 1 }, (_, i) => ch({ id: "c" + i }));
  assert.throws(() => buildArea(file(many, []), blankArea()), /holds 4000/);
});

test("a file that does not fit in the free records is refused before anything is written", () => {
  const area = usedRadio(3999);
  const f = file([ch({ id: "a" }), ch({ id: "b" })], []);
  assert.throws(() => buildArea(f, area), /did not fit/);
});

test("a full member list fits, and one more is refused", () => {
  const fit = file([ch()], [{ name: "All", members: Array(MEMBERS).fill("c1") }]);
  const plan = buildArea(fit, blankArea());
  assert.equal(plan.members, MEMBERS);
  const over = file([ch()], [{ name: "All", members: Array(MEMBERS + 1).fill("c1") }]);
  assert.throws(() => buildArea(over, blankArea()), /member entries/);
});

test("4000 records fit and the whole record area is written", () => {
  const many = Array.from({ length: RECORDS }, (_, i) => ch({ id: "c" + i, name: "Ch" + i }));
  const plan = buildArea(file(many, [{ name: "Full", members: many.map((c) => c.id) }]), blankArea());
  assert.equal(plan.records, RECORDS);
  assert.ok(plan.changed.includes(RECS) && plan.changed.includes(RECS + 39), "first and last record sectors");
});

test("sectorCrc agrees with the shared crc32", () => {
  assert.equal(sectorCrc(new TextEncoder().encode("123456789")), 0xCBF43926);
});

/// A member entry (a record number) at index `i`, across a sector boundary if it has to.
const memberAt = (sectors, i) => {
  const at = SECTOR + 2 * i;
  return sectors[Math.floor(at / SECTOR)][at % SECTOR] | sectors[Math.floor((at + 1) / SECTOR)][(at + 1) % SECTOR] << 8;
};

const putMember = (area, i, v) => {
  const at = SECTOR + 2 * i;
  area[Math.floor(at / SECTOR)][at % SECTOR] = v & 255;
  area[Math.floor((at + 1) / SECTOR)][(at + 1) % SECTOR] = v >> 8;
};

/// A made-up radio with three zones, Home holding records 1-3, Travel 4-6 and Club 7-8, as probe-replace.mjs
/// makes one. Record 0 is free; all nine of 1-9 are in use.
function threeZones() {
  const area = blankArea();
  for (let i = 0; i < 9; i++) putRecord(area, i, encodeRecord(ch({ id: "o" + i, name: "OLD" + i })));
  const h = area[0];
  h.set([0x57, 0x58, 0x43, 0x31, 3, 0]);
  const zone = (e, name, first, count) => {
    const at = 16 + 24 * e;
    h.fill(0, at, at + 24);
    for (let i = 0; i < name.length; i++) h[at + i] = name.charCodeAt(i) & 0x7F;
    h.set([first & 255, first >> 8, count & 255, count >> 8, 3], at + 16);
  };
  zone(0, "Home", 1, 3); zone(1, "Travel", 4, 3); zone(2, "Club", 7, 2);
  for (let k = 0; k < 9; k++) putMember(area, k, k);
  return area;
}

test("replacing a zone that is not the last leaves every later zone's members byte for byte", () => {
  const area = threeZones();
  const before = Uint8Array.from(area[1]);
  const f = file(
    [ch({ id: "n0", name: "NEW0" }), ch({ id: "n1", name: "NEW1" }), ch({ id: "n2", name: "NEW2" })],
    [{ name: "Home", members: ["n0", "n1", "n2"] }],
  );
  const plan = buildArea(f, area, { duplicate: () => "replace" });
  assert.equal(memberAt(plan.sectors, 4), 4, "Travel's first member is still record 4");
  assert.deepEqual(Uint8Array.from(plan.sectors[1].slice(2 * 4)), before.slice(2 * 4), "Travel and Club are untouched");
});

test("a member list that fills its last entry does not reach into the records", () => {
  const area = blankArea();
  for (let i = 0; i < 3999; i++) putRecord(area, i, encodeRecord(ch({ id: "o" + i, name: "OLD" + i })));
  const h = area[0];
  h.set([0x57, 0x58, 0x43, 0x31, 1, 0]);
  for (let i = 0; i < 3; i++) h[16 + i] = "Big".charCodeAt(i);
  h.set([0, 0, 4095 & 255, 4095 >> 8, 3], 32);
  for (let k = 0; k < 4095; k++) putMember(area, k, k % 3999);
  const rec0 = recordAt(area, 0);
  const plan = buildArea(file([ch({ id: "n", name: "Last" })], [{ name: "Last", members: ["n"] }]), area);
  assert.deepEqual(recordAt(plan.sectors, 0), rec0, "record 0's name and bytes are untouched");
  assert.equal(memberAt(plan.sectors, 4095), 3999, "the new entry lands at 4095, beside the full list");
});

test("replacing a zone frees its old records when no zone holds them any more, and leaves a record another zone holds alone", () => {
  const area = blankArea();
  for (let i = 0; i < 3; i++) putRecord(area, i, encodeRecord(ch({ id: "o" + i, name: "OLD" + i })));
  const h = area[0];
  h.set([0x57, 0x58, 0x43, 0x31, 2, 0]);
  const zone = (e, name, first, count) => {
    const at = 16 + 24 * e;
    h.fill(0, at, at + 24);
    for (let i = 0; i < name.length; i++) h[at + i] = name.charCodeAt(i) & 0x7F;
    h.set([first & 255, first >> 8, count & 255, count >> 8, 3], at + 16);
  };
  zone(0, "Home", 0, 2); zone(1, "Travel", 2, 1);
  for (let k = 0; k < 3; k++) putMember(area, k, k);
  const travel = recordAt(area, 2);
  const plan = buildArea(file([ch({ id: "n", name: "New" })], [{ name: "Home", members: ["n"] }]), area, { duplicate: () => "replace" });
  const rxHz = (i) => {
    const r = recordAt(plan.sectors, i);
    return (r[14] | r[15] << 8 | r[16] << 16 | r[17] * 2 ** 24) >>> 0;
  };
  assert.equal(rxHz(0), 0xFFFFFFFF, "Home's first old record is free");
  assert.equal(rxHz(1), 0xFFFFFFFF, "Home's second old record is free");
  assert.deepEqual(recordAt(plan.sectors, 2), travel, "Travel's record is still held");
});

test("two zones with one name in the same file are refused as the file's own duplicate", () => {
  const f = file([ch({ id: "a" }), ch({ id: "b" })],
    [{ name: "Home", members: ["a"] }, { name: "Home", members: ["b"] }]);
  assert.throws(() => buildArea(f, blankArea()), /two zones named Home/);
});

test("the channel area preserves receive-only AM and SSB flags alongside power and scan", () => {
  for (const [mode, flags] of [["AM", 0x35], ["USB", 0x39], ["LSB", 0x39], ["FM", 0x31], ["NFM", 0x30], ["DMR", 0x31]]) {
    const [input] = oneZone([ch({ mode })]);
    const { sectors } = buildArea(input, blankArea());
    assert.equal(recordAt(sectors, 0)[26], flags, mode);
    assert.equal(encodeRecord(ch({ mode, scan: false }))[26], flags | 0x40, mode);
  }
});

test("byte 26 bit 1 carries digital.group and leaves the other flag bits alone", () => {
  const flag = (over) => encodeRecord(ch(over))[26];
  // absent, false and 0 leave bit 1 clear
  assert.equal(flag({ digital: null }) & 2, 0, "digital absent");
  assert.equal(flag({}) & 2, 0, "group absent");
  assert.equal(flag({ digital: {} }) & 2, 0, "group missing");
  assert.equal(flag({ digital: { group: false } }) & 2, 0, "group false");
  assert.equal(flag({ digital: { group: 0 } }) & 2, 0, "group 0");
  // true and 1 set bit 1
  assert.equal(flag({ digital: { group: true } }) & 2, 2, "group true");
  assert.equal(flag({ digital: { group: 1 } }) & 2, 2, "group 1");
  // the other bits are unchanged: NFM wide clear, no AM/SSB, high power, scan on
  assert.equal(flag({ digital: { group: true } }), 0x32, "NFM + group + high power");
  assert.equal(flag({ digital: { group: false } }), 0x30, "NFM + no group + high power");
  // wide, group, AM receive, low power and skip each keep their own bit
  assert.equal(flag({ mode: "AM", power: "low", scan: false, digital: { group: true } }), 0x57,
    "wide + group + AM + low power + skip");
  assert.equal(flag({ mode: "DMR", digital: { group: true, colorCode: 1, slot: 2, talkGroup: 9 } }), 0x33,
    "DMR wide + group + high power");
});


/// A one-zone radio whose only record is `record`, as a legacy image would hold it.
function legacyRadio(record) {
  const area = blankArea();
  putRecord(area, 0, record);
  const h = area[0];
  h.set([0x57, 0x58, 0x43, 0x31, 1, 0]);
  for (let i = 0; i < 4; i++) h[16 + i] = "Home".charCodeAt(i);
  h.set([0, 0, 1, 0, 3], 32);       // first 0, one member, channel mode
  area[1][0] = 0; area[1][1] = 0;   // member 0 -> record 0
  return area;
}

/// The record the plan gave to file channel `i`, resolved through the plan's own zone and
/// member list rather than assumed to be record 0.
function plannedRecord(plan, i = 0) {
  const at = MEMB * SECTOR + 2 * (plan.zones[0].first + i);
  const rec = plan.sectors[Math.floor(at / SECTOR)][at % SECTOR] |
    plan.sectors[Math.floor((at + 1) / SECTOR)][(at + 1) % SECTOR] << 8;
  return recordAt(plan.sectors, rec);
}

test("an unchanged legacy analog record keeps byte 34 and its spare bytes", () => {
  // A pre-1.7 record: no settings marker, bytes 22-25 are analog tones, byte 34 is the
  // receive talk group list and bytes 35-39 are spare. The file describes the same channel.
  const legacy = encodeRecord(ch({ name: "LEGACY", mode: "FM", rxTone: { type: "ctcss", tenthsHz: 885 }, txTone: null, power: "high", squelch: 3 }));
  legacy[34] = 3;
  legacy[35] = 0x01; legacy[36] = 0x02; legacy[37] = 0x03; legacy[38] = 0x04; legacy[39] = 0x05;
  const [f] = oneZone([ch({ name: "LEGACY", mode: "FM", rxTone: { type: "ctcss", tenthsHz: 885 }, txTone: null, power: "high", squelch: 3 })]);
  const plan = buildArea(f, legacyRadio(legacy), { duplicate: () => "replace" });
  const planned = plannedRecord(plan);
  assert.deepEqual(planned, legacy, "the file channel's record keeps byte 34 and the spare bytes");
  assert.equal(planned[34], 3, "the receive talk group list survives");
  assert.ok(!plan.changed.includes(RECS), "an unchanged record is not rewritten");
});

test("an unchanged 1.7 record keeps its settings block and byte 34", () => {
  const rec = encodeRecord(ch({ name: "VEC-17", mode: "DMR", power: "high", squelch: 0, digital: { colorCode: 5, slot: 2, talkGroup: 9 } }));
  rec[22] = 0x11; rec[23] = 0x22; rec[24] = 0x33; rec[25] = 0x44;
  // x28 = 4: byte 28 bit 7 is the "set" marker, bits 5-7 are x28 (chans.h 1.7).
  rec[28] = (rec[28] & ~0x80) | 0x80;
  rec[34] = 2;
  rec[35] = 0xAA; rec[36] = 0xBB; rec[37] = 0xCC; rec[38] = 0xDD; rec[39] = 0xEE;
  const [f] = oneZone([ch({ name: "VEC-17", mode: "DMR", power: "high", squelch: 0, digital: { colorCode: 5, slot: 2, talkGroup: 9 } })]);
  const plan = buildArea(f, legacyRadio(rec), { duplicate: () => "replace" });
  const planned = plannedRecord(plan);
  assert.deepEqual(planned, rec, "the file channel's record keeps the settings block and byte 34");
  assert.equal(planned[28] & 0x80, 0x80, "the settings marker survives");
  assert.equal(planned[34], 2, "the receive talk group list survives");
  assert.ok(!plan.changed.includes(RECS), "an unchanged record is not rewritten");
});


/// A radio from explicit zones and records: zones are {name, first, members:[record numbers]},
/// records maps a record number to its 40 bytes.
function radioWith(zones, records) {
  const area = blankArea();
  const h = area[0];
  h.set([0x57, 0x58, 0x43, 0x31, zones.length, 0]);
  zones.forEach((z, zi) => {
    const at = 16 + 24 * zi;
    h.fill(0, at, at + 24);
    for (let i = 0; i < z.name.length; i++) h[at + i] = z.name.charCodeAt(i) & 0x7F;
    h.set([z.first & 255, z.first >> 8, z.members.length & 255, z.members.length >> 8, 3], at + 16);
    z.members.forEach((recNo, i) => {
      const atM = SECTOR + 2 * (z.first + i);
      area[Math.floor(atM / SECTOR)][atM % SECTOR] = recNo & 255;
      area[Math.floor((atM + 1) / SECTOR)][(atM + 1) % SECTOR] = recNo >> 8;
    });
  });
  for (const [recNo, bytes] of Object.entries(records)) putRecord(area, Number(recNo), bytes);
  return area;
}

test("two same-zone records identical on modeled fields but different extras refuse, not guess", () => {
  const modeled = encodeRecord(ch({ name: "DUP", mode: "FM", power: "high" }));
  const a = Uint8Array.from(modeled); a[34] = 3; a[35] = 1;
  const b = Uint8Array.from(modeled); b[34] = 5; b[35] = 2;
  const area = radioWith([{ name: "Home", first: 0, members: [0, 1] }], { 0: a, 1: b });
  const [f] = oneZone([ch({ name: "DUP", mode: "FM", power: "high" })]);
  assert.throws(() => buildArea(f, area, { duplicate: () => "replace" }),
    (e) => /ambiguous|more than one|multiple/i.test(e.message) && /0/.test(e.message) && /1/.test(e.message),
    "an ambiguous same-zone duplicate must be refused, naming both records");
});

test("a replacement resolves to the target zone's record and leaves an unrelated zone alone", () => {
  const modeled = encodeRecord(ch({ name: "SHARED", mode: "FM", power: "high" }));
  const home = Uint8Array.from(modeled); home[34] = 3;
  const away = Uint8Array.from(modeled); away[34] = 5;
  const area = radioWith([
    { name: "Home", first: 0, members: [0] },
    { name: "Away", first: 1, members: [1] },
  ], { 0: home, 1: away });
  const [f] = oneZone([ch({ name: "SHARED", mode: "FM", power: "high" })]);
  const plan = buildArea(f, area, { duplicate: () => "replace" });
  const planned = plannedRecord(plan);
  assert.deepEqual(planned, home, "the file channel keeps the target zone's record bytes");
  assert.equal(planned[34], 3, "it does not inherit the unrelated zone's byte 34");
  assert.deepEqual(recordAt(plan.sectors, 1), away, "the unrelated zone's record is untouched");
  assert.equal(memberAt(plan.sectors, 1), 1, "the unrelated zone's member is untouched");
});

test("a record shared by two zones keeps its extras and is not freed while the other zone holds it", () => {
  const shared = encodeRecord(ch({ name: "SHARED", mode: "FM", power: "high" }));
  shared[34] = 3; shared[35] = 7;
  const area = radioWith([
    { name: "Home", first: 0, members: [0] },
    { name: "Away", first: 1, members: [0] },
  ], { 0: shared });
  const [f] = oneZone([ch({ name: "SHARED", mode: "FM", power: "high" })]);
  const plan = buildArea(f, area, { duplicate: () => "replace" });
  const planned = plannedRecord(plan);
  assert.deepEqual(planned, shared, "the unchanged channel keeps the shared record's bytes");
  assert.equal(planned[34], 3, "the shared record's byte 34 survives");
  assert.deepEqual(recordAt(plan.sectors, 0), shared, "the shared record is not freed or rewritten");
  assert.equal(memberAt(plan.sectors, 1), 0, "the other zone still names the shared record");
});

test("a changed legacy tone takes a fresh record and does not inherit the old extras", () => {
  const legacy = encodeRecord(ch({ name: "TONE", mode: "FM", power: "high", rxTone: { type: "ctcss", tenthsHz: 885 } }));
  legacy[34] = 3; legacy[35] = 9;
  const area = radioWith([{ name: "Home", first: 0, members: [0] }], { 0: legacy });
  const [f] = oneZone([ch({ name: "TONE", mode: "FM", power: "high", rxTone: { type: "ctcss", tenthsHz: 1000 } })]);
  const plan = buildArea(f, area, { duplicate: () => "replace" });
  const planned = plannedRecord(plan);
  assert.equal(planned[22] | planned[23] << 8, 1000, "the new tone is written");
  assert.equal(planned[34], 0, "the old record's byte 34 is not inherited");
  assert.equal(planned[35], 0, "the old record's spare is not inherited");
  const old = recordAt(plan.sectors, 0);
  assert.equal((old[14] | old[15] << 8 | old[16] << 16 | old[17] * 2 ** 24) >>> 0, 0xFFFFFFFF,
    "the replaced record is free");
});


test("an unmarked digital record's own tones are compared, not read as settings", () => {
  // Pre-1.7 DMR: byte 28 bit 7 clear, so bytes 22-25 still hold the channel's tones even though the file
  // has no field for them. A file channel asking for the same tone must reuse the record; asking for a
  // different one must not inherit it.
  const stored = encodeRecord(ch({ name: "DGT", mode: "DMR", power: "high",
    digital: { colorCode: 3, slot: 1, talkGroup: 9 } }));
  stored[22] = 0x75; stored[23] = 0x03;              // rxTone 885, as a pre-1.7 encoder wrote it
  stored[28] = stored[28] & ~0x80;                    // marker clear
  stored[34] = 5;                                     // an unmodeled byte, to prove the record was kept
  const area = radioWith([{ name: "Home", first: 0, members: [0] }], { 0: stored });

  const sameTone = buildArea(oneZone([ch({ name: "DGT", mode: "DMR", power: "high",
    rxTone: { type: "ctcss", tenthsHz: 885 }, digital: { colorCode: 3, slot: 1, talkGroup: 9 } })])[0],
    area, { duplicate: () => "replace" });
  assert.equal(plannedRecord(sameTone)[34], 5, "the same tone reuses the stored record");
  assert.deepEqual(recordAt(sameTone.sectors, 0), stored, "and leaves it byte for byte");

  const otherTone = buildArea(oneZone([ch({ name: "DGT", mode: "DMR", power: "high",
    rxTone: { type: "ctcss", tenthsHz: 1000 }, digital: { colorCode: 3, slot: 1, talkGroup: 9 } })])[0],
    area, { duplicate: () => "replace" });
  const planned = plannedRecord(otherTone);
  assert.equal(planned[22] | planned[23] << 8, 1000, "a different tone is written, not absorbed");
  assert.equal(planned[34], 0, "and it does not inherit the stored record's byte 34");
});

for (const [field, colorCode, slot] of [["color code", 7, 2], ["timeslot", 4, 1]]) {
  test(`changing only the DMR ${field} takes a fresh record`, () => {
    const original = ch({ name: "CC", mode: "DMR", power: "high",
      digital: { colorCode: 4, slot: 2, talkGroup: 9 } });
    const stored = encodeRecord(original);
    stored[34] = 6;
    const area = radioWith([{ name: "Home", first: 0, members: [0] }], { 0: stored });
    const changed = { ...original, digital: { colorCode, slot, talkGroup: 9 } };
    const plan = buildArea(oneZone([changed])[0], area, { duplicate: () => "replace" });
    const fresh = plannedRecord(plan);
    assert.equal(fresh[28], colorCode | (slot === 2 ? 0x10 : 0));
    assert.equal(fresh[34], 0);
  });
}

test("clearing a legacy DMR tone writes zero", () => {
  const channel = ch({ name: "DGT", mode: "DMR", power: "high", rxTone: null, txTone: null,
    digital: { colorCode: 3, slot: 1, talkGroup: 9 } });
  const stored = encodeRecord(channel);
  stored[22] = 0x75;
  stored[23] = 0x03;
  const area = radioWith([{ name: "Home", first: 0, members: [0] }], { 0: stored });
  const plan = buildArea(oneZone([channel])[0], area, { duplicate: () => "replace" });
  const record = plannedRecord(plan);
  assert.equal(record[22] | record[23] << 8, 0);
});
test("two byte-identical records left by a zone are one candidate, not an ambiguity", () => {
  // An earlier double-write can leave the same channel twice. Both agree on every byte, so there is no
  // choice to make: take the first and keep its extras.
  const stored = encodeRecord(ch({ name: "DUP", mode: "FM", power: "high" }));
  stored[34] = 4; stored[35] = 1;
  const copy = Uint8Array.from(stored);
  const area = radioWith([{ name: "Home", first: 0, members: [0, 1] }], { 0: stored, 1: copy });
  const [f] = oneZone([ch({ name: "DUP", mode: "FM", power: "high" })]);
  const plan = buildArea(f, area, { duplicate: () => "replace" });
  const planned = plannedRecord(plan);
  assert.equal(planned[34], 4, "the kept record's unmodeled byte survives");
  assert.deepEqual(recordAt(plan.sectors, 0), stored, "record 0 is reused as it stood");
  const twin = recordAt(plan.sectors, 1);
  assert.equal((twin[14] | twin[15] << 8 | twin[16] << 16 | twin[17] * 2 ** 24) >>> 0, 0xFFFFFFFF,
    "the unreferenced twin is reclaimed, as any replaced zone's unused record is");
});

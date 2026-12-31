// SPDX-License-Identifier: GPL-3.0-or-later
// The channel page's radio side, run in Node with a made-up cable: planning writes nothing and reads every sector,
// only the sectors whose bytes differ are sent, records go before members and the header last, a backup holds what
// was read, and a write that stops part way can be put back exactly.

import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { dirname, join } from "node:path";
import { planForRadio, writeToRadio, restoreBackup, unpackBackup, checkBackup, planStillHolds, BACKUP_SECTORS } from "./channels-radio.mjs";
import { SECTOR, RECS, RECORD, MEMB, LAST_RECORD_SECTOR, encodeRecord } from "../../shared/radioarea/radioarea.mjs";
import { crc32 } from "../../shared/radioarea/crc32.mjs";

const here = dirname(fileURLToPath(import.meta.url));

/// A radio made of erased sectors. It answers 'I', 'L' (a sector back), 'H' (store a part) and 'h' (the firmware's
/// sector checksums), and records every sector it was asked to write, so the test can see exactly what would go
/// over the cable. `failAt` throws on that 'H' call, as a cable pulled out mid-write would.
function fakeRadio({ failAt = -1, seed = null } = {}) {
  const area = {};
  const sent = [];
  let hCalls = 0;
  const secOf = (s) => area[s] || (seed ? seed.slice(s * SECTOR, (s + 1) * SECTOR) : new Uint8Array(SECTOR).fill(0xFF));
  const cmd = async (c, payload = []) => {
    if (c === "I") return Uint8Array.from([...Buffer.from("WAVEX DM-32 TEST"), ...new Array(16).fill(0)]);
    if (c === "L") {
      const s = payload[0] | payload[1] << 8, part = payload[2];
      return secOf(s).slice(1024 * part, 1024 * part + 1024);
    }
    if (c === "H") {
      if (hCalls++ === failAt) throw new Error("the cable came out");
      const s = payload[0] | payload[1] << 8, part = payload[2];
      const sec = Uint8Array.from(secOf(s));
      for (let i = 0; i < 1024; i++) sec[1024 * part + i] = payload[3 + i];
      area[s] = sec;
      if (!sent.includes(s)) sent.push(s);
      return Uint8Array.from([1]);
    }
    if (c === "h") {
      if (payload[0] !== 0) throw new Error("only area 0 has checksums");
      const n = 48, out = new Uint8Array(2 + 4 * n);
      out[0] = 0; out[1] = n;
      for (let s = 0; s < n; s++) {
        const v = crc32(secOf(s)), at = 2 + 4 * s;
        out[at] = v & 255; out[at + 1] = (v >> 8) & 255; out[at + 2] = (v >> 16) & 255; out[at + 3] = (v >>> 24) & 255;
      }
      return out;
    }
    throw new Error("no such command " + c);
  };
  const snapshot = () => {
    const out = {};
    for (let s = 0; s <= LAST_RECORD_SECTOR; s++) out[s] = Uint8Array.from(secOf(s));
    return out;
  };
  return { cmd, sent, area, snapshot };
}

/// Every sector of two snapshots, byte for byte.
function sameArea(a, b) {
  for (const s of Object.keys(a)) {
    const x = a[s], y = b[s];
    if (!y || x.length !== y.length) return false;
    for (let i = 0; i < x.length; i++) if (x[i] !== y[i]) return false;
  }
  return true;
}

const FILE = {
  format: "radio-channels",
  version: 1,
  channels: [
    { id: "c1", name: "Repeater A", rxHz: 146940000, txHz: 146340000, mode: "NFM", rxTone: null, txTone: null, power: "high", scan: true, squelch: 1, digital: null, extra: null },
    { id: "c2", name: "Simplex", rxHz: 146520000, txHz: 146520000, mode: "FM", rxTone: null, txTone: null, power: "low", scan: false, squelch: 2, digital: null, extra: null },
  ],
  zones: [{ name: "Home", members: ["c1", "c2"] }],
};

test("planning reads every sector the plan needs and writes nothing", async () => {
  const radio = fakeRadio();
  const plan = await planForRadio(FILE, radio.cmd);
  assert.deepEqual(radio.sent, [], "planning sends no write");
  assert.equal(plan.records, 2);
  assert.ok(plan.changed.length > 0 && plan.changed.length < 12, "only the touched sectors: " + plan.changed);
});

test("the backup holds every sector that was read, and only those", async () => {
  const radio = fakeRadio();
  const plan = await planForRadio(FILE, radio.cmd);
  assert.equal(plan.backup.length, BACKUP_SECTORS * SECTOR);
  assert.equal(BACKUP_SECTORS, LAST_RECORD_SECTOR + 1, "the header, member and record sectors");
  const back = unpackBackup(plan.backup);
  for (let s = 0; s <= LAST_RECORD_SECTOR; s++) assert.deepEqual(back[s], radio.area[s] || new Uint8Array(SECTOR).fill(0xFF), "sector " + s);
  assert.deepEqual(plan.headerRead, back[0], "the plan keeps the header it read, to compare before writing");
});

test("writing sends the differing sectors with the header last", async () => {
  const radio = fakeRadio();
  const plan = await planForRadio(FILE, radio.cmd);
  const n = await writeToRadio(plan, radio.cmd);
  assert.equal(n, radio.sent.length);
  assert.equal(radio.sent.at(-1), 0, "sector 0 lands last, so the zone list is reloaded after the members");
  assert.ok(radio.sent.includes(1), "the member list is written");
  assert.ok(radio.sent.every((s) => s <= 4), "two records sit in sectors 3 and 4");
});

test("records go before the member list, which goes before the header", async () => {
  const radio = fakeRadio();
  const plan = await planForRadio(FILE, radio.cmd);
  await writeToRadio(plan, radio.cmd);
  const recs = radio.sent.filter((s) => s >= RECS);
  const membs = radio.sent.filter((s) => s >= MEMB && s < RECS);
  assert.ok(recs.length && membs.length && radio.sent.at(-1) === 0, "all three kinds went");
  assert.ok(radio.sent.indexOf(recs.at(-1)) < radio.sent.indexOf(membs[0]), "the records first");
  assert.ok(radio.sent.indexOf(membs.at(-1)) < radio.sent.indexOf(0), "then the members, then the header");
});

test("a second write of the same file changes nothing", async () => {
  const radio = fakeRadio();
  const first = await planForRadio(FILE, radio.cmd);
  await writeToRadio(first, radio.cmd);
  // Plan again from what the radio now holds: the page would have to read it, so feed the fake's own sectors.
  const after = await planForRadio(FILE, async (c, payload = []) => {
    if (c === "L") {
      const s = payload[0] | payload[1] << 8, part = payload[2];
      const sec = radio.area[s] || new Uint8Array(4096).fill(0xFF);
      return sec.slice(1024 * part, 1024 * part + 1024);
    }
    throw new Error("a second plan must not write");
  }, { duplicate: () => "replace" });
  assert.deepEqual(after.changed, [], "nothing differs once the radio holds the file");
});

for (const group of [true, 1]) {
  test(`a digital group call (${group}) writes record byte 26 bit 1 and an absent group leaves it clear`, async () => {
    const radio = fakeRadio();
    const file = {
      format: "radio-channels", version: 1,
      channels: [
        { ...FILE.channels[0], mode: "DMR", digital: { colorCode: 1, slot: 1, talkGroup: 9, group } },
        { ...FILE.channels[1], mode: "DMR", digital: { colorCode: 1, slot: 1, talkGroup: 9 } },
      ],
      zones: [{ name: "Home", members: ["c1", "c2"] }],
    };
    const plan = await planForRadio(file, radio.cmd);
    await writeToRadio(plan, radio.cmd);
    const recs = radio.snapshot()[RECS];
    assert.equal(recs[26] & 2, 2, "digital.group sets byte 26 bit 1");
    assert.equal(recs[RECORD + 26] & 2, 0, "an absent digital.group leaves byte 26 bit 1 clear");
    assert.equal(recs[26], 0x33, "wide + group + high power, the other flag bits untouched");
  });
}

test("a write that stops part way is put back exactly from the backup", async () => {
  const radio = fakeRadio({ failAt: 2 });   // the third stored part fails
  const plan = await planForRadio(FILE, radio.cmd);
  const before = radio.snapshot();
  await assert.rejects(() => writeToRadio(plan, radio.cmd), /cable came out/);
  assert.ok(!sameArea(before, radio.snapshot()), "the stopped write really disturbed the radio");
  await restoreBackup(plan.backup, radio.cmd);
  assert.ok(sameArea(before, radio.snapshot()), "every sector is byte for byte as it was");
});

test("restoring from a blob of the wrong size is refused", () => {
  assert.throws(() => unpackBackup(new Uint8Array(10)), /backup is 10 bytes/);
});

test("the plan notices a radio that changed since it was taken, and an unchanged one still holds", async () => {
  const radio = fakeRadio();
  const plan = await planForRadio(FILE, radio.cmd);
  assert.equal(await planStillHolds(plan, radio.cmd), true, "the same bytes are still there");
  radio.area[RECS] = radio.area[RECS] || new Uint8Array(SECTOR).fill(0xFF);
  radio.area[RECS][(RECS * SECTOR + RECORD * 2) % SECTOR] = 0x00;   // a record edited on the radio
  assert.equal(await planStillHolds(plan, radio.cmd), false, "a change in any sector is seen, not only the header");
});

test("restoring puts the records and the member list back before the header", async () => {
  const radio = fakeRadio();
  const plan = await planForRadio(FILE, radio.cmd);
  const n = await restoreBackup(plan.backup, radio.cmd);
  assert.equal(n, BACKUP_SECTORS);
  assert.equal(radio.sent.at(-1), 0, "sector 0 lands last, so the zones reload after the members");
  assert.ok(radio.sent.indexOf(MEMB) > radio.sent.indexOf(RECS), "the member sectors go after the records");
});

test("checkBackup accepts a backup and refuses a blob that is not one", async () => {
  const radio = fakeRadio();
  const plan = await planForRadio(FILE, radio.cmd);
  assert.equal(checkBackup(plan.backup), true);
  const erased = Uint8Array.from(plan.backup);
  erased.fill(0xFF, 0, SECTOR);                 // an erased header is allowed too
  assert.equal(checkBackup(erased), true);
  assert.throws(() => checkBackup(new Uint8Array(10)), /backup is 10 bytes/);
  const junk = Uint8Array.from(plan.backup);
  junk[0] = 0x00;                               // neither WXC1 nor erased
  assert.throws(() => checkBackup(junk), /not a Galena channel backup/);
});

test("the wrapper exports what the page imports", () => {
  const html = readFileSync(join(here, "..", "..", "tools", "channels.html"), "utf8");
  assert.match(html, /from "\.\/galena\/channels-radio\.mjs"/, "the page imports the radio module");
  for (const name of ["planForRadio", "writeToRadio", "planStillHolds", "restoreBackup", "checkBackup", "BACKUP_SECTORS"]) {
    assert.match(html, new RegExp(name), "the page uses " + name);
  }
});

/// A made-up radio with `n` channels in two zones, the way the probes do it: every record used, a two-entry zone
/// table and a member list holding each record's number.
function oldRadio(n) {
  const radio = new Uint8Array(BACKUP_SECTORS * SECTOR).fill(0xFF);
  radio.set([0x57, 0x58, 0x43, 0x31, 2, 0]);
  const zone = (e, name, first, count) => {
    const at = 16 + 24 * e;
    radio.fill(0, at, at + 24);
    for (let i = 0; i < name.length; i++) radio[at + i] = name.charCodeAt(i);
    radio.set([first & 255, first >> 8, count & 255, count >> 8, 3], at + 16);
  };
  zone(0, "Local", 0, Math.min(100, n));
  if (n > 100) zone(1, "Travel", 100, n - 100);
  for (let i = 0; i < n; i++) {
    radio.set(encodeRecord({ name: "OLD" + i, rxHz: 146000000 + i * 5000, txHz: 146000000 + i * 5000, mode: "FM" }),
      RECS * SECTOR + RECORD * i);
    radio.set([i & 255, i >> 8], SECTOR + 2 * i);
  }
  return radio;
}

const ch = (id, name, rxHz) => ({
  id, name, rxHz, txHz: rxHz, mode: "FM", rxTone: null, txTone: null, power: "high", scan: true, squelch: 1, digital: null, extra: null,
});

/// Write a file onto a radio that already holds `old` channels, and return what the radio holds now. Every old
/// record and member byte is compared with what was there before.
async function writeOver(old, file) {
  const seed = oldRadio(old);
  const radio = fakeRadio({ seed });
  const plan = await planForRadio(file, radio.cmd);
  await writeToRadio(plan, radio.cmd);
  const now = radio.snapshot();
  let lost = 0;
  for (let i = 0; i < old; i++) {
    const at = RECS * SECTOR + RECORD * i;
    for (let k = 0; k < RECORD; k++) if (now[Math.floor((at + k) / SECTOR)][(at + k) % SECTOR] !== seed[at + k]) lost++;
  }
  for (let k = 0; k < 2 * old; k++) if (now[1][k] !== seed[SECTOR + k]) lost++;
  return { now, seed, lost, plan };
}

test("the small probe: a 150-channel radio keeps every old channel and gains the file's zones", async () => {
  const file = {
    format: "radio-channels", version: 1,
    channels: [ch("n1", "NEW-A", 146950000), ch("n2", "NEW-B", 146960000), ch("n3", "NEW-C", 146970000)],
    zones: [{ name: "Club", members: ["n1", "n2"] }, { name: "Event", members: ["n3"] }],
  };
  const { now, seed, lost, plan } = await writeOver(150, file);
  assert.equal(lost, 0, "not one old record or member byte changed");
  assert.equal(plan.records, 3);
  assert.equal(plan.zone, 2, "the file's zones go after the two already there");
  assert.equal(now[0][4], 4, "four zones now");
  const nameAt = (e) => String.fromCharCode(...now[0].slice(16 + 24 * e, 16 + 24 * e + 6)).replace(/\0+$/, "");
  assert.equal(nameAt(0), "Local");
  assert.equal(nameAt(1), "Travel");
  assert.equal(nameAt(2), "Club");
  assert.equal(nameAt(3), "Event");
  for (let i = 0; i < 3; i++) {
    const at = RECS * SECTOR + RECORD * (150 + i);
    const rec = now[Math.floor(at / SECTOR)].slice(at % SECTOR, at % SECTOR + RECORD);
    assert.equal(String.fromCharCode(...rec.slice(0, 6)).replace(/\0+$/, ""), "NEW-" + "ABC"[i], "the new channel is on the radio");
  }
});

test("the big probe: a 1500-channel radio keeps every old channel and takes 60 more", async () => {
  const channels = [], zones = [{ name: "Club", members: [] }, { name: "Event", members: [] }];
  for (let i = 0; i < 60; i++) {
    channels.push(ch("n" + i, "NEW" + i, 146500000 + i * 5000));
    zones[i % 2].members.push("n" + i);
  }
  const { now, seed, lost, plan } = await writeOver(1500, { format: "radio-channels", version: 1, channels, zones });
  assert.equal(lost, 0, "not one of the 1500 old records or members changed");
  assert.equal(plan.records, 60);
  assert.equal(plan.zone, 2);
  assert.equal(now[0][4], 4, "four zones now");
  assert.equal(now[0][16 + 24 * 2] | 0, "C".charCodeAt(0), "Club is the third entry");
});

// SPDX-License-Identifier: GPL-3.0-or-later
// The channel page's radio side, run in Node with a made-up cable: planning writes nothing, only the sectors whose
// bytes differ are sent, and the header goes last so the radio reloads its zones.

import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { dirname, join } from "node:path";
import { planForRadio, writeToRadio } from "./channels-radio.mjs";

const here = dirname(fileURLToPath(import.meta.url));

/// A radio made of 48 erased sectors. It answers 'I', 'L' (a sector back) and 'H' (store a part), and records every
/// sector it was asked to write, so the test can see exactly what would go over the cable.
function fakeRadio({ used = [] } = {}) {
  const area = {};
  const sent = [];
  const cmd = async (c, payload = []) => {
    if (c === "I") return Uint8Array.from([...Buffer.from("WAVEX DM-32 TEST"), ...new Array(16).fill(0)]);
    if (c === "L") {
      const s = payload[0] | payload[1] << 8, part = payload[2];
      const sec = area[s] || new Uint8Array(4096).fill(0xFF);
      void used;
      return sec.slice(1024 * part, 1024 * part + 1024);
    }
    if (c === "H") {
      const s = payload[0] | payload[1] << 8, part = payload[2];
      const sec = area[s] || new Uint8Array(4096).fill(0xFF);
      for (let i = 0; i < 1024; i++) sec[1024 * part + i] = payload[3 + i];
      area[s] = sec;
      if (!sent.includes(s)) sent.push(s);
      return Uint8Array.from([1]);
    }
    throw new Error("no such command " + c);
  };
  return { cmd, sent, area };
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

test("planning reads the sectors it may need and writes nothing", async () => {
  const radio = fakeRadio();
  const plan = await planForRadio(FILE, radio.cmd);
  assert.deepEqual(radio.sent, [], "planning sends no write");
  assert.equal(plan.records, 2);
  assert.ok(plan.changed.length > 0 && plan.changed.length < 12, "only the touched sectors: " + plan.changed);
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
  });
  assert.deepEqual(after.changed, [], "nothing differs once the radio holds the file");
});

test("the wrapper exports what the page imports", () => {
  const html = readFileSync(join(here, "..", "..", "tools", "channels.html"), "utf8");
  assert.match(html, /from "\.\/galena\/channels-radio\.mjs"/, "the page imports the radio module");
  for (const name of ["planForRadio", "writeToRadio"]) {
    assert.match(html, new RegExp(name), "the page uses " + name);
  }
});

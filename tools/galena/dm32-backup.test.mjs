// SPDX-License-Identifier: GPL-3.0-or-later
// The DM-32 backup page's resume decision, run in Node with stubs.
//
// tools/dm32-backup.html keeps a partial backup in IndexedDB and offers to continue it. A record that carries no
// radio identity lets a second radio of the same model finish the first radio's image, so one file mixes two
// codeplugs and a later restore can write the wrong radio's channels. This runs the page's own backup() against a
// fake link and requires the connected radio's calibration identity to match the saved record before any saved chunk
// is used. The page is one HTML file, so the block that decides this is extracted and evaluated with stubs, the same
// way tools/ci/check_page_listen.py runs tools/wavex_page.html's Listen control.

import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { dirname, join } from "node:path";

const here = dirname(fileURLToPath(import.meta.url));
const html = readFileSync(join(here, "..", "..", "tools", "dm32-backup.html"), "utf8");

const BEGIN = "function findCalibration";
const END = "// 1.2: keep the computer awake";
const begin = html.indexOf(BEGIN), end = html.indexOf(END);
assert.ok(begin > 0 && end > begin, "the dm32 backup block was not found: update BEGIN/END in this test");
const block = html.slice(begin, end);

const QUICK_END = 0x140000;
const CHUNK = 0x40000;
const CAL = 0x1000;		// the calibration page in the fake radios

// A fake radio: memory whose calibration page carries `seed`, so two seeds are two radios of the same model.
function radio(seed) {
  const mem = new Uint8Array(QUICK_END).fill(0xFF);
  for (let i = 0; i < 0x1000; i++) mem[CAL + i] = (seed + i) & 0xFF;
  mem[CAL + 0xFFF] = 2;		// the calibration page's marker, which findCalibration looks for
  mem[0x20000] = seed;		// a data byte that differs between the two radios
  return mem;
}

// Runs the page's backup() with a fake link over `mem` and a seeded store; returns the page's own API and log.
function runPage(mem, store) {
  const logs = [], reads = [], els = {};
  const document = { getElementById: id => els[id] || (els[id] = { textContent: "", className: "", style: {}, children: [], innerHTML: "" }) };
  const db = Object.assign({}, store);
  const sandbox = {
    document, Uint8Array, Date, console, performance: { now: () => 0 }, setTimeout, clearTimeout,
    CHUNK, DB: { db },
    dbGet: async k => db[k],
    dbPut: async (k, v) => { db[k] = v; },
    status: () => {}, log: s => logs.push(s), fact: () => {}, $: id => document.getElementById(id),
    enterProgram: async () => {}, pickSize: async () => 0x400,
    readBlock: async (link, addr, n) => { reads.push([addr, n]); return mem.subarray(addr, addr + n); },
    stopFlag: false, sleep: async () => {}, crypto: {},
  };
  const factory = new Function("sandbox", `const { ${Object.keys(sandbox).join(", ")} } = sandbox;\n${block}\nreturn { backup, radioId, findCalibration };`);
  return { api: factory(sandbox), logs, reads, db };
}

test("the same radio resumes from its saved chunk", async () => {
  const a = radio(1);
  const id = runPage(a, {}).api.radioId(a, CAL);
  assert.ok(id, "the fake radio has a calibration identity");
  const r = runPage(a, { progress: { end: QUICK_END, done: CHUNK, cal: CAL, id }, c0: a.slice(0, CHUNK).buffer });
  const { img } = await r.api.backup({}, QUICK_END, false);
  assert.ok(r.logs.some(l => /continuing from 0x40000/.test(l)), "the same radio resumes: " + r.logs.join(" | "));
  assert.equal(img[0x20000], a[0x20000]);
  assert.ok(r.reads.filter(([addr, n]) => n === 0x400).every(([addr]) => addr >= CHUNK), "the saved chunk is not read again");
});

test("another radio of the same model does not resume", async () => {
  const a = radio(1), b = radio(2);
  const id = runPage(a, {}).api.radioId(a, CAL);
  const r = runPage(b, { progress: { end: QUICK_END, done: CHUNK, cal: CAL, id }, c0: a.slice(0, CHUNK).buffer });
  const { img } = await r.api.backup({}, QUICK_END, false);
  assert.ok(r.logs.some(l => /another radio/.test(l)), "the mismatch is reported: " + r.logs.join(" | "));
  assert.equal(img[0x20000], b[0x20000], "the first chunk comes from the connected radio, not the saved one");
  assert.notEqual(img[0x20000], a[0x20000], "the saved radio's chunk is not mixed in");
});

test("a saved record with no radio identity does not resume", async () => {
  const a = radio(1), b = radio(2);
  const r = runPage(b, { progress: { end: QUICK_END, done: CHUNK }, c0: a.slice(0, CHUNK).buffer });
  const { img } = await r.api.backup({}, QUICK_END, false);
  assert.ok(r.logs.some(l => /another radio/.test(l)), "the missing identity is reported: " + r.logs.join(" | "));
  assert.equal(img[0x20000], b[0x20000], "the first chunk comes from the connected radio");
});

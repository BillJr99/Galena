// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX 1.8 (wavex-uv32 #196, #185): the backup page asks for the radio again when a cable loses what it sent first,
// and a radio whose password bytes read FF FF has no password. The installer's update-mode hello is said three times
// for the same cable. Both pages are one HTML file, so the functions are extracted and run with a made-up cable.
import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { dirname, join } from "node:path";
import vm from "node:vm";

const here = dirname(fileURLToPath(import.meta.url));
const root = join(here, "..", "..");
const backupHtml = readFileSync(join(root, "tools", "dm32-backup.html"), "utf8");
const flasherHtml = readFileSync(join(root, "tools", "flasher-template.html"), "utf8");

const ascii = (s) => Uint8Array.from([...s].map((c) => c.charCodeAt(0)));
const hex = (b) => Array.from(b, (x) => x.toString(16).padStart(2, "0")).join(" ");

/** A cable: each write is answered from `answers`, keyed by the text of the write. */
function cable(answers, seen) {
  let last = new Uint8Array(0);
  return {
    drop() {},
    async write(b) { last = Uint8Array.from(b); seen.push(last); },
    async read() {
      const text = new TextDecoder().decode(last);
      const key = Object.keys(answers).find((k) => text.startsWith(k)) ?? `0x${last[0]?.toString(16)}`;
      const answer = answers[key];
      return answer ? Uint8Array.from(typeof answer === "function" ? answer(seen) : answer) : new Uint8Array(0);
    },
  };
}

test("the backup page asks PSEARCH again when the cable loses the first answer", async () => {
  const start = backupHtml.indexOf("async function word(");
  const end = backupHtml.indexOf("function readCmd(");
  assert.ok(start > 0 && end > start, "the dm32 backup block was not found");
  const facts = [];
  const ctx = vm.createContext({
    Uint8Array, String, Promise, console,
    sleep: () => Promise.resolve(),
    log: () => {},
    hex,
    ascii,
    fact: (name, value) => facts.push([name, value]),
  });
  vm.runInContext(backupHtml.slice(start, end), ctx);
  let searches = 0;
  const link = cable({
    PSEARCH: () => (++searches === 1 ? [] : [0x06, ...ascii("DP570UV")]),
    PASSSTA: [0x50, 0xff, 0xff],	// never set (another CPS left the boxes empty)
    SYSINFO: [0x06],
    "0x56": new Uint8Array(11),
    "0xff": [0x06],			// PROGRAM
    "0x2": new Uint8Array(8),
    "0x6": [0x06],
  }, []);
  await ctx.enterProgram(link);
  assert.equal(searches, 2, "PSEARCH was not sent again after the silent first answer");
  assert.deepEqual(facts.find(([n]) => n === "Password"), ["Password", "none"]);
});

test("the installer says its hello again while the radio stays silent", async () => {
  const start = flasherHtml.indexOf("// The update mode's hello");
  const end = flasherHtml.indexOf("async function install(");
  assert.ok(start > 0 && end > start, "the installer hello block was not found");
  let hellos = 0;
  const seen = [];
  const ctx = vm.createContext({
    Uint8Array, String, Promise, console,
    sleep: () => Promise.resolve(),
    log: () => {},
    hex,
    performance: { now: () => 0 },
  });
  vm.runInContext(flasherHtml.slice(start, end), ctx);
  let now = 0;
  ctx.performance = { now: () => (now += 1000) };
  const silent = cable({ "0x52": () => (++hellos < 3 ? [] : [0x06]) }, seen);
  assert.equal(await ctx.hello(silent), true, "the third hello should be answered");
  assert.equal(hellos, 3, "the hello was not said again");
  let first = 0;
  const garbled = cable({ "0x52": () => { first++; return [0x00]; } }, []);
  assert.equal(await ctx.hello(garbled), false, "a cable that answers with a wrong byte must not be asked again");
  assert.equal(first, 1, "a wrong answer must stop the retry");
});

// W6: a read is asked again when the cable loses the first answer, stops with null after three silent tries,
// and a flash page write is sent exactly once.
const rbStart = backupHtml.indexOf("function readCmd");
const rbEnd = backupHtml.indexOf("// The largest read size", rbStart);
assert.ok(rbStart > 0 && rbEnd > rbStart, "the dm32 read block was not found");
const wpStart = backupHtml.indexOf("async function writePage(");
const wpEnd = backupHtml.indexOf("async function restore(", wpStart);
assert.ok(wpStart > 0 && wpEnd > wpStart, "the dm32 write block was not found");

test("a lost first read is asked again, and three silent reads stop", async () => {
  const logs = [];
  const ctx = vm.createContext({ Uint8Array, String, Promise, console, sleep: () => Promise.resolve(), log: s => logs.push(s), hex });
  vm.runInContext(backupHtml.slice(rbStart, rbEnd), ctx);
  let reads = 0;
  const link = {
    drop() {},
    async write(b) { this.cmd = Uint8Array.from(b); },
    async read(n) {
      reads++;
      if (reads === 1) return new Uint8Array(0);		// the cable loses the first answer
      const out = new Uint8Array(n); out[0] = 0x57; out.set(this.cmd.subarray(1, 6), 1); out.set(new Uint8Array(n - 6).fill(0xAB), 6);
      return out;
    },
  };
  const got = await ctx.readBlock(link, 0x1000, 1024);
  assert.equal(reads, 2, "the read was not retried after the lost answer");
  assert.equal(got.length, 1024);
  let silent = 0;
  const dead = { drop() {}, async write(b) { this.cmd = Uint8Array.from(b); }, async read() { silent++; return new Uint8Array(0); } };
  assert.equal(await ctx.readBlock(dead, 0x2000, 1024), null, "three silent reads must stop");
  assert.equal(silent, 3, "a silent radio is tried three times, then reported");
});

test("a missed write answer is retried with the same bytes, three silent tries stop", async () => {
  const logs = [];
  const ctx = vm.createContext({ Uint8Array, String, Promise, console, sleep: () => Promise.resolve(), log: s => logs.push(s), hex });
  vm.runInContext(backupHtml.slice(wpStart, wpEnd), ctx);
  const writes = [];
  let reads = 0;
  const data = new Uint8Array(4096).fill(0x5A);
  const link = { drop() {}, async write(b) { writes.push(Uint8Array.from(b)); }, async read() { reads++; return reads === 1 ? new Uint8Array(0) : Uint8Array.of(0x06); } };
  assert.equal(await ctx.writePage(link, 0x1000, data), true, "the second identical write is ACKed");
  assert.equal(writes.length, 2);
  assert.deepEqual(writes[0], writes[1], "the retry must send the same page, address and data");
  const deadWrites = [];
  const dead = { drop() {}, async write(b) { deadWrites.push(Uint8Array.from(b)); }, async read() { return new Uint8Array(0); } };
  assert.equal(await ctx.writePage(dead, 0x1000, data), false);
  assert.equal(deadWrites.length, 3, "three silent tries, then stop");
  assert.deepEqual(deadWrites[0], deadWrites[1]); assert.deepEqual(deadWrites[1], deadWrites[2]);
});

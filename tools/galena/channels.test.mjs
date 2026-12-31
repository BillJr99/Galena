// SPDX-License-Identifier: GPL-3.0-or-later
// The channel file page's unit tests. They run in Node with no packages and no browser.

import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { dirname, join } from "node:path";
import * as shared from "../../shared/channels/channels.mjs";

// The page carries the same logic through this module, so the test imports it directly.
const mod = await import("./channels.mjs");

test("the page exports the channel logic", () => {
  assert.equal(typeof mod.parseChannels, "function");
  assert.equal(typeof mod.serializeChannels, "function");
  assert.equal(typeof mod.checkChannels, "function");
  assert.equal(typeof mod.setDigitalGroup, "function");
});

test("setting a digital channel's group flag leaves every other field alone", () => {
  const make = () => ({
    id: "c1", name: "Parrot", rxHz: 446_006_250, txHz: 446_006_250, mode: "DMR",
    rxTone: null, txTone: null, power: "high", scan: true, squelch: 3,
    digital: { colorCode: 4, slot: 2, talkGroup: 9 }, extra: { chirpPower: "5.0W" },
  });
  for (const group of [true, 1, false, 0]) {
    const channel = make();
    channel.digital.group = group;
    assert.equal(mod.isDigitalGroup(channel), group === true || group === 1);
  }
  assert.equal(mod.isDigitalGroup({ digital: null }), false);
  const on = mod.setDigitalGroup(make(), true);
  assert.deepEqual(on.digital, { colorCode: 4, slot: 2, talkGroup: 9, group: true });
  assert.equal(on.name, "Parrot");
  assert.equal(on.mode, "DMR");
  assert.deepEqual(on.extra, { chirpPower: "5.0W" });

  const off = mod.setDigitalGroup(on, false);
  assert.deepEqual(off.digital, { colorCode: 4, slot: 2, talkGroup: 9, group: false });

  const plain = mod.setDigitalGroup({ ...make(), digital: null }, true);
  assert.deepEqual(plain.digital, { group: true });
});

test("a written file round-trips", () => {
  const file = {
    format: "radio-channels",
    version: 1,
    channels: [
      { id: "c1", name: "Repeater A", rxHz: 146940000, txHz: 146340000, mode: "NFM", rxTone: null, txTone: null, power: "high", scan: true, squelch: 1, digital: null, extra: null },
      { id: "c2", name: "Simplex", rxHz: 146520000, txHz: 146520000, mode: "FM", rxTone: null, txTone: null, power: "low", scan: false, squelch: 2, digital: null, extra: null },
    ],
    zones: [{ name: "Home", members: ["c1", "c2"] }],
  };
  const text = mod.serializeChannels(file);
  const back = mod.parseChannels(text);
  assert.deepEqual(back, file);
});

test("the page checks a file", () => {
  const problems = mod.checkChannels({
    format: "radio-channels",
    version: 1,
    channels: [
      { id: "c1", name: "Ok", rxHz: 146940000, txHz: 146340000, mode: "NFM", rxTone: null, txTone: null, power: "high", scan: true, squelch: 1, digital: null, extra: null },
      { id: "c1", name: "Dup", rxHz: 146940000, txHz: 146340000, mode: "NFM", rxTone: null, txTone: null, power: "high", scan: true, squelch: 1, digital: null, extra: null },
    ],
    zones: [{ name: "Home", members: ["c1"] }],
  });
  assert.equal(problems.length, 1);
  assert.equal(problems[0].channel, "c1");
});

test("a bad version and a bad mode are refused", () => {
  const base = { format: "radio-channels", version: 2, channels: [], zones: [] };
  assert.equal(mod.checkChannels(base).length, 1);
  const mode = { ...base, version: 1, channels: [
    { id: "c1", name: "Ok", rxHz: 146940000, txHz: 146340000, mode: "GMRS", rxTone: null, txTone: null, power: "high", scan: true, squelch: 1, digital: null, extra: null },
  ] };
  assert.equal(mod.checkChannels(mode).length, 1);
});

// ---- reviewed fixes (galena-web-reviews-1223, section 1) ----

test("a channel with a DCS tone checks without throwing", () => {
  // TONE was referenced but never defined here: checkChannels threw ReferenceError on any DCS row,
  // so the page's Save button could never pass and no channel with a DCS code could be opened.
  const file = {
    format: "radio-channels", version: 1, zones: [],
    channels: [{ id: "c1", name: "Made Up", rxHz: 146_520_000, txHz: null, mode: "FM", power: "low",
                 rxTone: { type: "dcs", code: "023" }, txTone: null }],
  };
  assert.doesNotThrow(() => mod.checkChannels(file), "checkChannels must not throw on a DCS tone");
  assert.deepEqual(mod.checkChannels(file), [], "a valid DCS channel has no problems");
});

test("the page's save/download path refuses to write an unchecked file", () => {
  const html = readFileSync(join(dirname(fileURLToPath(import.meta.url)), "..", "channels.html"), "utf8");
  assert.match(html, /\$\("save"\)\.onclick[\s\S]{0,400}?checkChannels\(current\)/,
               "the download button must run the check before writing");
  assert.match(html, /if \(problems\.length\)[\s\S]{0,300}?return/,
               "and it must return without writing when there are problems");
});

test("removing a channel drops it from every zone", () => {
  const html = readFileSync(join(dirname(fileURLToPath(import.meta.url)), "..", "channels.html"), "utf8");
  assert.match(html, /zones[\s\S]{0,200}?members[\s\S]{0,200}?filter/,
               "the Remove handler must also drop the id from its zones");
});

test("an older file read cannot replace a newer one", () => {
  const html = readFileSync(join(dirname(fileURLToPath(import.meta.url)), "..", "channels.html"), "utf8");
  assert.match(html, /loadGen|load_gen|loadGeneration/,
               "the file handler must number its reads, so a slower earlier one is ignored");
});

test("the gate does not depend on an image name for the browser step", () => {
  // claude's check for 8bc49c0 replaced the earlier version of this: Actions runs the page test, so the local
  // gate needs no default image and must say where the test runs.
  const gate = readFileSync(new URL("../../tools/ci/gate.sh", import.meta.url), "utf8");
  assert.match(gate, /runs in Actions/);
  assert.doesNotMatch(gate, /CHANNELS_CI_IMAGE:-mcr/,
                      "no default image: a misspelled or private name must not break every local gate");
});

test("the page's file uses the shared format name", () => {
  // One name: the page imports the shared module (H4), so a second name here would make the two unable to read
  // each other's files again.
  const html = readFileSync(join(dirname(fileURLToPath(import.meta.url)), "..", "channels.html"), "utf8");
  assert.doesNotMatch(html, /"galena-channels"/,
                      "the page must not carry its own format name; it reads the shared one");
});

// ---- shared-format checks that only make sense in this repository ----
// These lived in shared/channels/channels.test.mjs, which Lodestone copies byte for byte into
// third_party/radio-shared/. The files they read (tools/ci/*, .github/workflows/ci.yml,
// tools/galena/channels.mjs) exist only here, so the assertions moved to this Galena-only file: the shared
// test file stays runnable as a standalone copy, and a missing repository file fails the test instead of
// being skipped.

const channel = (over = {}) => ({
  id: "c1", name: "Made Up", rxHz: 146_940_000, txHz: 146_340_000, mode: "NFM",
  rxTone: null, txTone: null, power: "high", scan: true, squelch: 1, digital: null, extra: null, ...over,
});

const page = (channels) => ({ format: "radio-channels", version: 1, zones: [], channels });

test("L2 shared-tests.sh searches more than one directory level", () => {
  const sh = readFileSync(new URL("../../tools/ci/shared-tests.sh", import.meta.url), "utf8");
  assert.match(sh, /shopt -s globstar|find /,
               "**/*.test.mjs needs globstar, or a test nested deeper is never run");
});

test("L4 the browser page test runs in CI rather than being skipped silently", () => {
  const yml = readFileSync(new URL("../../.github/workflows/ci.yml", import.meta.url), "utf8");
  assert.match(yml, /channels\.page\.test\.mjs/,
               "the page's wiring test must be part of GitHub Actions");
  assert.doesNotMatch(yml, /channel page skipped/,
                      "CI must not carry the gate's local skip line as its route");
});

test("H4 the page's module uses the shared format name and re-exports the shared rules", () => {
  for (const name of ["checkChannels", "parseChannels", "serializeChannels"]) {
    assert.equal(typeof mod[name], "function", `${name} is re-exported from shared`);
  }
  const json = shared.serialize(page([channel()]));
  // one format name: the page reads what the shared writer writes, and the shared reader reads what the page writes
  const parsed = shared.parse(json);
  assert.equal(parsed.format, "radio-channels");
  assert.deepEqual(mod.parseChannels(json), parsed, "the page parses the shared writer's output");
  // and a CHIRP import goes through the same rules the shared module uses
  const chirp = shared.fromChirpCsv(shared.toChirpCsv(page([channel({ mode: "NXDN96" })])));
  assert.doesNotThrow(() => mod.checkChannels(chirp), "the page accepts a file the shared importer produced");
});

test("L5 the page gives a clear message for a null file or one with no channels", () => {
  assert.throws(() => mod.parseChannels("null"), /channels|channel file/,
                "JSON null must be explained, not opened as an empty page");
  assert.throws(() => mod.parseChannels(JSON.stringify({ format: "radio-channels", version: 1 })),
                /channels|channel file/,
                "a file with no channels list must say so");
});

test("L6 the gate leaves the browser step to Actions, and Actions runs it", () => {
  const gate = readFileSync(new URL("../../tools/ci/gate.sh", import.meta.url), "utf8");
  assert.match(gate, /runs in Actions/,
               "a host with no image should say the test runs in Actions rather than naming an unpullable default");
  assert.doesNotMatch(gate, /docker run/, "a local gate starts no container");
  const ci = readFileSync(new URL("../../.github/workflows/ci.yml", import.meta.url), "utf8");
  for (const name of ["channels", "offline-file"]) assert.ok(ci.includes(`node --test tools/galena/${name}.page.test.mjs`), name);
});

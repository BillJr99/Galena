// SPDX-License-Identifier: GPL-3.0-or-later
// The channel file page's unit tests. They run in Node with no packages and no browser.

import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { dirname, join } from "node:path";

// The page carries the same logic through this module, so the test imports it directly.
const mod = await import("./channels.mjs");

test("the page exports the channel logic", () => {
  assert.equal(typeof mod.parseChannels, "function");
  assert.equal(typeof mod.serializeChannels, "function");
  assert.equal(typeof mod.checkChannels, "function");
});

test("a written file round-trips", () => {
  const file = {
    format: "galena-channels",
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
    format: "galena-channels",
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
  const base = { format: "galena-channels", version: 2, channels: [], zones: [] };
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
    format: "galena-channels", version: 1, zones: [],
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

test("L5 the gate's browser image exists and a missing one fails rather than skips", () => {
  const gate = readFileSync(new URL("../../tools/ci/gate.sh", import.meta.url), "utf8");
  // the old default cannot be pulled from Docker Hub; Microsoft's Playwright image at the pinned version is.
  assert.match(gate, /mcr\.microsoft\.com\/playwright:v\$\{CHANNELS_PLAYWRIGHT_VERSION\}-noble/,
               "the gate must name an image that exists, at the test's own version");
  assert.doesNotMatch(gate, /firecrawl-playwright-service/, "the unpullable image must be gone");
  // a host with no browser fails unless it explicitly opts out with CHANNELS_CI_MISSING=warn
  assert.match(gate, /CHANNELS_CI_MISSING="\$\{CHANNELS_CI_MISSING:-fail\}"/);
  assert.match(gate, /exit 1/);
});

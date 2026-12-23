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

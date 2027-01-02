// SPDX-License-Identifier: GPL-3.0-or-later
// The shared GTV1 vectors (tools/galena/tests/gtv1-vectors.json) against the page's check. All
// values are made up; no real container is read.

import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { dirname, join } from "node:path";
import { validateGtv1, GTV1_SIZE } from "./gtv1.mjs";

const here = dirname(fileURLToPath(import.meta.url));
const doc = JSON.parse(readFileSync(join(here, "tests", "gtv1-vectors.json"), "utf8"));
const BASE = new Uint8Array(Buffer.from(doc.valid, "base64"));
// The same fixed LCG as tools/tetra/gen_gtv1_vectors.py makes the random cases.
const LCG = { s: 0xc0de1234 };
function lcgBytes(n) {
  const out = new Uint8Array(n);
  for (let i = 0; i < n; i++) {
    LCG.s = (Math.imul(LCG.s, 1664525) + 1013904223) >>> 0;
    out[i] = LCG.s >>> 24;
  }
  return out;
}

function apply(c) {
  if ("bytes" in c) return new Uint8Array(Buffer.from(c.bytes, "hex"));
  switch (c.op) {
    case "truncate": return BASE.slice(0, c.len);
    case "append": {
      const out = new Uint8Array(GTV1_SIZE + 1);
      out.set(BASE); out[GTV1_SIZE] = c.byte;
      return out;
    }
    case "erase": return new Uint8Array(GTV1_SIZE).fill(0xff);
    case "flip": {
      const out = new Uint8Array(BASE);
      out[c.at] ^= c.mask;
      return out;
    }
    case "set": {
      const out = new Uint8Array(BASE);
      out[c.at] = c.byte;
      return out;
    }
    case "erase-from": {
      const out = new Uint8Array(BASE);
      for (let i = c.at; i < out.length; i++) out[i] = 0xff;
      return out;
    }
    case "random": return lcgBytes(GTV1_SIZE);
    case "random-from": {
      const out = new Uint8Array(BASE);
      out.set(lcgBytes(out.length - c.at), c.at);
      return out;
    }
    default: return new Uint8Array(BASE);
  }
}

for (const c of doc.cases) {
  test(`GTV1 vector ${c.name}`, () => {
    const got = validateGtv1(apply(c));
    if (c.expect === "ok") assert.deepEqual(got, { ok: true });
    else assert.deepEqual(got, { ok: false, reason: c.expect });
  });
}

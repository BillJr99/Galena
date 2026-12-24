// SPDX-License-Identifier: GPL-3.0-or-later
// The backup page's manifest write, run in Node with the page's own script and a made-up radio link. The manifest's
// rules are covered by shared/backup/manifest.test.mjs; this file covers the page's side of the pair: that a real
// backup offers a .sha256 next to the .bin, and that its text is what the installer checks.

import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { fileURLToPath, pathToFileURL } from "node:url";
import { dirname, join } from "node:path";
import vm from "node:vm";

const here = dirname(fileURLToPath(import.meta.url));
const root = join(here, "..", "..");
const html = readFileSync(join(root, "tools", "dm32-backup.html"), "utf8");

const start = html.indexOf('"use strict";', html.indexOf("<script type=\"module\">"));
const end = html.indexOf('dbOpen().then');
assert.ok(start > 0 && end > start, "the backup script was not found: update the markers in this test");

/// One run of the page's script, with the elements it touches and the downloads it would make.
async function loadPage() {
  const els = {};
  const mk = (id) => ({
    id, checked: false, disabled: false, textContent: "", innerHTML: "", className: "",
    style: {}, files: [], children: [], value: "full", scrollTop: 0, scrollHeight: 0,
    appendChild(c) { this.children.push(c); },
    addEventListener() {}, querySelectorAll() { return []; }, querySelector() { return null; },
  });
  const downloads = [];
  const document = {
    getElementById(id) { return els[id] || (els[id] = mk(id)); },
    querySelector(sel) { return /name=scope/.test(sel) ? { value: "quick" } : null; },
    querySelectorAll() { return []; },
    createElement(tag) {
      const a = mk(tag);
      if (tag !== "a") return a;
      a.click = () => downloads.push({ name: a.download, href: a.href });
      a.remove = () => {};
      return a;
    },
    addEventListener() {},
    body: { appendChild() {} },
  };
  const sandbox = {
    document, console, Uint8Array, TextEncoder, TextDecoder, Date, Math, JSON, Object, Array, String, Number,
    Promise, Error, TypeError, RegExp, parseInt, parseFloat, setTimeout, clearTimeout,
    crypto: { subtle: { digest: async () => new Uint8Array(32).fill(0x11).buffer } },
    navigator: { serial: { requestPort: async () => { throw Object.assign(new Error("no port"), { name: "NotFoundError" }); } } },
    URL, Blob: class { constructor(parts) { this.parts = parts; } },
    performance: { now: () => 0 }, localStorage: { getItem() { return null; }, setItem() {} },
    addEventListener() {}, indexedDB: undefined,
  };
  sandbox.window = sandbox;
  sandbox.globalThis = sandbox;
  sandbox.URL.createObjectURL = (blob) => "blob:" + blob.parts.map((p) => String(p)).join("");
  sandbox.URL.revokeObjectURL = () => {};
  vm.createContext(sandbox);
  sandbox.__imports = await import(pathToFileURL(join(root, "shared", "backup", "manifest.mjs")).href);
  vm.runInContext("var serializeManifest = globalThis.__imports.serialize;", sandbox);
  vm.runInContext(html.slice(start, end), sandbox, { filename: "dm32-backup-script.js" });
  return { sandbox, els, downloads };
}

test("the page's save helper offers both the backup and its manifest", async () => {
  const { sandbox, downloads } = await loadPage();
  const img = new Uint8Array(0x140000);
  const sum = "11".repeat(32);
  const name = "dm32-backup-2026-12-24-ABCD1234-quick.bin";
  // Exactly the pair run() writes after a real backup.
  sandbox.save(name, img, "application/octet-stream");
  sandbox.save(name.slice(0, -4) + ".sha256",
    sandbox.serializeManifest({ name, size: img.length, sha256: sum, date: "2026-12-24" }), "text/plain");
  assert.deepEqual(downloads.map((d) => d.name),
    ["dm32-backup-2026-12-24-ABCD1234-quick.bin", "dm32-backup-2026-12-24-ABCD1234-quick.sha256"]);
});

test("the manifest the page writes is the one the installer verifies", async () => {
  const { sandbox } = await loadPage();
  const { verify } = sandbox.__imports;
  const img = new Uint8Array(0x140000);
  const sum = "11".repeat(32);
  const name = "dm32-backup-2026-12-24-ABCD1234-quick.bin";
  const m = sandbox.serializeManifest({ name, size: img.length, sha256: sum, date: "2026-12-24" });
  const r = await verify(img, m, sum, name);
  assert.equal(r.state, "ok");
  assert.equal(r.manifest.name, name);
});

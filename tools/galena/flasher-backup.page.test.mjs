// SPDX-License-Identifier: GPL-3.0-or-later
// The installer's backup gate, run in Node with a made-up serial port and files whose bytes the test controls.
// The manifest rules themselves are covered by shared/backup/manifest.test.mjs; this file covers the page wiring:
// what the install button does when the manifest verifies, when it doesn't, and when nothing is picked at all.

import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { fileURLToPath, pathToFileURL } from "node:url";
import { dirname, join } from "node:path";
import vm from "node:vm";

const here = dirname(fileURLToPath(import.meta.url));
const root = join(here, "..", "..");
const html = readFileSync(join(root, "tools", "flasher-template.html"), "utf8");


// The backup gate lives at the top of the installer script; the rest (the PC link, the settings editor) is not what
// this test drives, so the slice ends where that section begins.
const start = html.indexOf('"use strict";', html.indexOf("<script type=\"module\">"));
const end = html.indexOf('$("btnGo").onclick');
assert.ok(start > 0 && end > start, "the installer script was not found: update the markers in this test");

const SHA = "11".repeat(32);	// the stub digest below: 32 bytes of 0x11 as hex

/// One run of the page's script in a context with just enough DOM, returning the handles the tests need.
async function loadPage(files) {
  const els = {};
  const mk = (id) => ({
    id, checked: false, disabled: false, textContent: "", innerHTML: "", className: "",
    style: {}, files: [], children: [],
    appendChild(c) { this.children.push(c); },
    addEventListener() {}, querySelectorAll() { return []; }, querySelector() { return null; },
  });
  const document = {
    getElementById(id) { return els[id] || (els[id] = mk(id)); },
    querySelector(sel) { return /input\[name=what\]:checked/.exec(sel) ? { value: "wavex" } : null; },
    querySelectorAll() { return []; },
    createElement() { return mk("a"); },
    addEventListener() {},
    body: { appendChild() {} },
  };
  const sandbox = {
    document, console, Uint8Array, TextEncoder, TextDecoder, Date, Math, JSON, Object, Array, String, Number,
    Promise, Error, TypeError, RegExp, parseInt, parseFloat, setTimeout, clearTimeout,
    // The page's own sha256() reads this as hex, so every byte is 0x11 and the digest is SHA below. A test that
    // wants the hash still in flight sets sandbox.__digestGate first; the stub awaits it before answering.
    crypto: { subtle: { digest: async () => {
      if (sandbox.__digestGate) await sandbox.__digestGate;
      return new Uint8Array(32).fill(0x11).buffer; } } },
    navigator: { serial: {} }, URL, Blob: class { constructor(parts) { this.parts = parts; } },
    performance: { now: () => 0 },
    // The page asks for the cable on a broadcast channel; here it is one with nothing listening.
    BroadcastChannel: class { constructor() {} postMessage() {} addEventListener() {} close() {} },
    addEventListener() {}, localStorage: { getItem() { return null; }, setItem() {} },
  };
  sandbox.window = sandbox; sandbox.globalThis = sandbox;
  // The two file inputs read through these, so a test sets them without a browser.
  sandbox.__files = files;
  // The .bin's own name is settable: a browser saves a second download as "... (1).bin" and the page must still
  // accept the bytes (the manifest's name becomes a note), which only a different file name can exercise.
  const binName = files.binName || "dm32-backup-2026-12-24-ABCD1234-quick.bin";
  Object.defineProperty(document.getElementById("bkFile"), "files", { get: () => (files.bin ? [{ name: binName, arrayBuffer: async () => files.bin.buffer.slice(0) }] : []) });
  Object.defineProperty(document.getElementById("bkManifest"), "files", { get: () => (files.manifest != null ? [{ name: "dm32-backup-2026-12-24-ABCD1234-quick.sha256", text: async () => files.manifest }] : []) });
  // The template's build-time marks (the AMBE voice parts) are replaced by the builder; here they become their
  // no-voice stand-ins so the script parses as it does in a built page.
  const code = html.slice(start, end)
    // The mark is where the builder splices the AMBE voice branch; without it the wavex branch's brace would be
    // closed by the voice code, so here the file branch closes itself.
    .replace("__VOICE_SLOT__  else { if (!fileImg)", '}\n  else { if (!fileImg)')
    .replace("__VOICE_SLOT__", "}")
    .replace("__VOICE_CARVE__", "")
    .replace("__LAYOUT__", "({})");
  vm.createContext(sandbox);
  // The script imports these two from the shared module; the import is resolved here rather than by the browser.
  const manifestUrl = pathToFileURL(join(root, "shared", "backup", "manifest.mjs")).href;
  sandbox.__imports = await import(manifestUrl);
  // The page imports these two names; the shared module calls them parse and verify, so the globals are defined
  // before the script runs rather than through a destructuring assignment inside it.
  vm.runInContext(
    "var parseManifest = globalThis.__imports.parse, verifyManifest = globalThis.__imports.verify;",
    sandbox,
  );
  vm.runInContext(code, sandbox, { filename: "flasher-script.js" });
  // The page's $() made every element it touched, so those are the ones a test asserts on.
  sandbox.__els = els;
  return { sandbox, els };
}

test("the installer's backup gate loads and warns when no backup is picked", async () => {
  const { sandbox, els } = await loadPage({});
  els.agree.checked = true; els.betaOk.checked = true;
  sandbox.bkWarn();
  assert.equal(els.bkAskBox.style.display, "", "the plain warning shows under the buttons");
  assert.match(els.bkWarn.textContent, /No backup of this radio could be verified/, "and it says why in words");
  sandbox.goGate();
  assert.equal(els.btnGo.disabled, true, "no verified backup and no second answer: the button is shut");
  els.bkAsk.checked = true;
  sandbox.goGate();
  assert.equal(els.btnGo.disabled, false, "the second, separate confirmation opens it");
});
test("a manifest that matches the backup clears the warning and opens the button", async () => {
  const { sandbox, els } = await loadPage({
    bin: new Uint8Array(0x140000),
    manifest: "dm32-backup-manifest-1\ndm32-backup-2026-12-24-ABCD1234-quick.bin  1310720  " + SHA + "  2026-12-24\n",
  });
  els.agree.checked = true; els.betaOk.checked = true;
  await sandbox.bkRead();
  assert.match(els.bkSt.textContent, /sha256 checked against/, "the status names the check");
  assert.equal(els.bkWarn.style.display, "none", "no warning once the backup verifies");
  sandbox.goGate();
  assert.equal(els.btnGo.disabled, false, "a verified backup needs no second answer");
});

test("the button stays shut while a backup is still being hashed", async () => {
  const { sandbox, els } = await loadPage({
    bin: new Uint8Array(0x140000),
    manifest: "dm32-backup-manifest-1\ndm32-backup-2026-12-24-ABCD1234-quick.bin  1310720  " + SHA + "  2026-12-24\n",
  });
  els.agree.checked = true; els.betaOk.checked = true;
  // A hash that has not answered yet leaves bkState at "checking": the second box may be ticked, but the
  // button must stay shut until the check finishes.
  let releaseHash;
  sandbox.__digestGate = new Promise((r) => { releaseHash = r; });
  const reading = sandbox.bkRead();
  await new Promise((r) => setTimeout(r, 0));      // let bkRead reach its await
  els.bkAsk.checked = true;
  sandbox.goGate();
  assert.equal(els.btnGo.disabled, true, "during the hash the button stays shut even with the box ticked");
  releaseHash();
  await reading;
  sandbox.goGate();
  assert.equal(els.btnGo.disabled, false, "and opens once the backup verifies");
});

test("a backup whose bytes do not match the manifest stops the install", async () => {
  const { sandbox, els } = await loadPage({
    bin: new Uint8Array(0x140000),
    manifest: "dm32-backup-manifest-1\ndm32-backup-2026-12-24-ABCD1234-quick.bin  1310720  " + "b".repeat(64) + "  2026-12-24\n",
  });
  els.agree.checked = true; els.betaOk.checked = true;
  await sandbox.bkRead();
  assert.match(els.bkSt.textContent, /does not match/, "the status says the digest failed");
  sandbox.goGate();
  assert.equal(els.btnGo.disabled, true, "a failed check never opens the gate");
});

test("the wrong size stops the install", async () => {
  const size = await loadPage({
    bin: new Uint8Array(0x140000),
    manifest: "dm32-backup-manifest-1\ndm32-backup-2026-12-24-ABCD1234-quick.bin  16777216  " + SHA + "  2026-12-24\n",
  });
  await size.sandbox.bkRead();
  assert.match(size.els.bkSt.textContent, /manifest says/, "the size mismatch is said");
  size.sandbox.goGate();
  assert.equal(size.els.btnGo.disabled, true);
});

test("a browser's renamed copy of the backup still verifies, and says so", async () => {
  // The second download lands as "... (1).bin"; the bytes are the ones the manifest describes, so the gate opens
  // and the status names both files rather than refusing the backup.
  const { sandbox, els } = await loadPage({
    bin: new Uint8Array(0x140000),
    binName: "dm32-backup-2026-12-24-ABCD1234-quick (1).bin",
    manifest: "dm32-backup-manifest-1\ndm32-backup-2026-12-24-ABCD1234-quick.bin  1310720  " + SHA + "  2026-12-24\n",
  });
  els.agree.checked = true; els.betaOk.checked = true;
  await sandbox.bkRead();
  assert.match(els.bkSt.textContent, /sha256 checked against/, "the backup is accepted");
  assert.match(els.bkSt.textContent, /the manifest names dm32-backup-2026-12-24-ABCD1234-quick\.bin/, "and the rename is said");
  sandbox.goGate();
  assert.equal(els.btnGo.disabled, false, "a renamed copy of a good backup opens the gate");
});

// SPDX-License-Identifier: GPL-3.0-or-later
// The codec slot loader's page flow, run in Node with a made-up radio: the first slot read is the one
// backup, a write or a Remove never replaces it, a failed write keeps it, a second Remove writes the
// same original bytes, and a different radio is refused. No real codec is read or built.

import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { dirname, join } from "node:path";
import vm from "node:vm";

const here = dirname(fileURLToPath(import.meta.url));
const root = join(here, "..", "..");
const html = readFileSync(join(root, "tools", "flasher-template.html"), "utf8");
const mod = await import("./codec-module.mjs");

const start = html.indexOf("// ---- the codec slot loader ----");
const end = html.indexOf("</script>", start);
assert.ok(start > 0 && end > start, "the codec loader section was not found: update the markers in this test");
const code = html.slice(start, end);

/// A made-up module the page accepts: 136 bytes, a valid header and ten Thumb entry offsets.
function moduleBytes() {
  const b = new Uint8Array(136);
  const v = new DataView(b.buffer);
  v.setUint32(0, mod.CODEC_MAGIC, true); v.setUint16(4, mod.CODEC_VERSION, true); v.setUint16(6, 1, true);
  v.setUint32(8, mod.CODEC_TARGET, true);
  v.setUint32(12, mod.CODEC_WINDOW_ADDR, true); v.setUint32(16, mod.CODEC_SLOT_ADDR, true);
  v.setUint32(20, 136, true); v.setUint32(24, mod.CODEC_HEADER_LEN, true);
  v.setUint16(28, mod.CODEC_ENTRIES, true); v.setUint16(30, 0, true);
  v.setUint32(36, 136, true);
  for (let i = 0; i < 19; i++) b[72 + i] = "made-up test module".charCodeAt(i);
  for (let i = 0; i < mod.CODEC_ENTRIES; i++) v.setUint32(mod.CODEC_HEADER_LEN + i * 4, (mod.CODEC_HEADER_LEN + i * 4) | 1, true);
  v.setUint32(32, mod.moduleCrc(b, 136), true);
  return b;
}

/// One run of the page's codec section in a context with a fake cable and DOM.
async function loadPage({ radioId = 1, slot, failWrite = false } = {}) {
  const els = {};
  const mk = (id) => ({
    id, disabled: false, textContent: "", className: "", files: [], children: [],
    onclick: null, onchange: null, href: "", download: "", clicked: false,
    addEventListener(type, fn) { this["on" + type] = fn; },
    appendChild(c) { this.children.push(c); },
    click() { this.clicked = true; },
  });
  const document = {
    getElementById(id) { return els[id] || (els[id] = mk(id)); },
    createElement() { return mk("a"); },
    querySelector() { return { value: "nokeys" }; },
    addEventListener() {},
    body: { appendChild() {} },
  };
  const state = { radioId, slot: slot.slice(), failWrite, reads: 0, writes: [] };
  const sandbox = {
    document, console, Uint8Array, DataView, TextEncoder, TextDecoder, Date, Math, JSON, Object, Array,
    String, Number, Promise, Error, TypeError, RegExp, parseInt, parseFloat, setTimeout, clearTimeout,
    crypto: { subtle: { digest: async () => new Uint8Array(32).fill(0x22).buffer } },
    navigator: { serial: {} },
    URL: { createObjectURL: () => "blob:backup" },
    Blob: class { constructor(parts) { this.parts = parts; } },
    performance: { now: () => 0 },
    confirm: () => true,
    $(id) { return document.getElementById(id); },
    HOW: () => "nokeys",
    pickPort: async () => ({}),
    Link: class { async open() {} async close() {} write() {} },
    nkStream: () => ({}),
    sha256: async () => "ab".repeat(32),
    NoKeys: {
      NkError: class extends Error {},
      async readCodecSlot() { state.reads++; return { slot: state.slot.slice(0, mod.CODEC_SLOT_BYTES), radioId: state.radioId }; },
      async codecSlot(stream, slotData, expectedRadioId) {
        if (state.radioId !== expectedRadioId) throw new Error("this slot backup is from a different radio");
        if (state.failWrite) throw new Error("the cable was pulled");
        state.writes.push(slotData.slice());
        state.slot.set(slotData, 0);
        return { radioId: state.radioId, written: slotData.length / 4096 };
      },
    },
  };
  sandbox.window = sandbox; sandbox.globalThis = sandbox;
  sandbox.__imports = mod;
  vm.createContext(sandbox);
  vm.runInContext(
    "var validateCodecModule = globalThis.__imports.validateCodecModule, codecSlotBytes = globalThis.__imports.codecSlotBytes, moduleSha256 = globalThis.__imports.moduleSha256;",
    sandbox,
  );
  vm.runInContext(code, sandbox, { filename: "codec-loader-script.js" });
  const pick = async () => {
    els.codecFile.files = [{ name: "module.bin", arrayBuffer: async () => moduleBytes().buffer.slice(0) }];
    await els.codecFile.onchange({ target: els.codecFile });
  };
  return { els, state, pick, read: () => els.codecRead.onclick(), write: () => els.codecWrite.onclick(), remove: () => els.codecRemove.onclick() };
}

test("the first slot backup survives the write and two removes", async () => {
  const original = new Uint8Array(mod.CODEC_SLOT_SIZE);
  for (let i = 0; i < original.length; i++) original[i] = i % 251;
  const p = await loadPage({ slot: original });
  await p.pick();
  assert.equal(p.els.codecWrite.disabled, true, "a module alone is not enough: the slot backup is required");
  await p.read();
  assert.equal(p.els.codecSt.textContent, "Slot backed up. Now write the module.");
  assert.equal(p.els.codecWrite.disabled, false, "a picked module and a backup open the write");
  await p.write();
  assert.equal(p.state.writes.length, 1);
  assert.deepEqual(p.state.writes[0], mod.codecSlotBytes(moduleBytes(), 136), "the write is the module region image");
  assert.deepEqual(p.state.slot.subarray(mod.CODEC_SLOT_BYTES), original.subarray(mod.CODEC_SLOT_BYTES), "the last three sectors keep every byte");
  await p.remove();
  assert.equal(p.state.writes.length, 2);
  assert.deepEqual(p.state.writes[1], original.slice(0, mod.CODEC_SLOT_BYTES), "Remove writes the original codec region, not the module");
  await p.remove();
  assert.equal(p.state.writes.length, 3);
  assert.deepEqual(p.state.writes[2], original.slice(0, mod.CODEC_SLOT_BYTES), "a second Remove writes the same original bytes again");
  assert.deepEqual(p.state.slot.subarray(mod.CODEC_SLOT_BYTES), original.subarray(mod.CODEC_SLOT_BYTES), "Remove never touches the last three sectors");
  assert.equal(p.els.codecRemove.disabled, false, "Remove stays available");
});

test("reading the slot again keeps the first backup", async () => {
  const original = new Uint8Array(mod.CODEC_SLOT_SIZE);
  for (let i = 0; i < original.length; i++) original[i] = i % 251;
  const p = await loadPage({ slot: original });
  await p.pick();
  await p.read();
  await p.write();
  await p.read();
  assert.equal(p.els.codecSt.textContent, "Slot already backed up.");
  await p.remove();
  assert.deepEqual(p.state.writes[p.state.writes.length - 1], original.slice(0, mod.CODEC_SLOT_BYTES), "the original backup is still the one Remove writes");
});

test("a failed write keeps the original backup", async () => {
  const original = new Uint8Array(mod.CODEC_SLOT_SIZE);
  for (let i = 0; i < original.length; i++) original[i] = i % 251;
  const p = await loadPage({ slot: original, failWrite: true });
  await p.pick();
  await p.read();
  await p.write();
  assert.match(p.els.codecSt.textContent, /Could not write the slot/);
  assert.equal(p.state.writes.length, 0, "the failed write wrote nothing");
  p.state.failWrite = false;
  await p.remove();
  assert.deepEqual(p.state.writes[p.state.writes.length - 1], original.slice(0, mod.CODEC_SLOT_BYTES), "Remove still writes the original backup");
});

test("a different radio is refused", async () => {
  const original = new Uint8Array(mod.CODEC_SLOT_SIZE);
  for (let i = 0; i < original.length; i++) original[i] = i % 251;
  const p = await loadPage({ slot: original });
  await p.pick();
  await p.read();
  p.state.radioId = 2;
  await p.write();
  assert.match(p.els.codecSt.textContent, /Could not write the slot/);
  assert.equal(p.state.writes.length, 0, "nothing was written on the other radio");
  await p.remove();
  assert.equal(p.state.writes.length, 0, "Remove was refused too");
});

test("a radio with no calibration ID is refused", async () => {
  const p = await loadPage({ slot: new Uint8Array(mod.CODEC_SLOT_SIZE), radioId: 0 });
  await p.read();
  assert.equal(p.els.codecSt.textContent, "Could not read the slot.");
  assert.equal(p.els.codecRemove.disabled, true, "no backup without a radio ID");
});

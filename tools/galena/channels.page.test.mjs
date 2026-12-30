// SPDX-License-Identifier: GPL-3.0-or-later
// The page's own test. It runs the real HTML in a browser under Docker, opens a file, edits, adds, removes and
// saves, then reopens the saved copy. The Node-only test in channels.test.mjs covers the rules; this one covers the
// wiring, which a rules test cannot.

import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync, writeFileSync, mkdirSync, existsSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { dirname, join, extname, sep } from "node:path";
import { createServer } from "node:http";

const here = dirname(fileURLToPath(import.meta.url));
const pagePath = join(here, "..", "..", "tools", "channels.html");
const fixture = join(here, "fixtures");

// The CI image carries the browser driver in its own tree; the test takes its path from the environment so a local
// run can point at its own install.
const driver = process.env.CHANNELS_DRIVER || "/usr/src/app/node_modules/.pnpm/playwright@1.58.1/node_modules/playwright/index.js";
const { createRequire } = await import("node:module");
const chromium = createRequire(import.meta.url)(driver).chromium;

test("the page opens a file, edits, adds, removes, saves and reopens", async () => {
  const browser = await chromium.launch({ executablePath: process.env.CHROMIUM_PATH || "/usr/bin/chromium", args: ["--no-sandbox"] });
  // A file:// page cannot import a module (CORS), so the test serves the two files over a local HTTP server.
  const root = join(here, "..", "..");
  const MIME = { ".html": "text/html", ".mjs": "text/javascript", ".js": "text/javascript", ".json": "application/json" };
  const server = createServer((req, res) => {
    // The page is requested at /channels.html and imports ./galena/channels.mjs, which imports
    // ../../shared/channels/channels.mjs: all three are resolved relative to the page, so serve them by path
    // rather than from a two-file allowlist.
    // The page is served at /channels.html and imports ./galena/*.mjs, which resolve to /galena/..., while those
    // modules reach ../../shared/... and arrive as a repository-root path. Try the root first (shared/), then the
    // page's own directory (tools/), so both resolve.
    const url = req.url.split("?")[0];
    let rel = url === "/channels.html" ? "tools/channels.html" : url.replace(/^\/+/, "");
    let path = join(root, rel);
    if (!existsSync(path) && !url.endsWith(".html")) {
      rel = "tools/" + url.replace(/^\/+/, "");
      path = join(root, rel);
    }
    if (!path.startsWith(root + sep) || !existsSync(path)) {
      res.writeHead(404, { "content-type": "text/plain" });
      res.end("not found: " + rel);
      return;
    }
    res.writeHead(200, { "content-type": MIME[extname(path)] ?? "application/octet-stream" });
    res.end(readFileSync(path));
  });
  await new Promise(r => server.listen(0, "127.0.0.1", r));
  try {
    const url = `http://127.0.0.1:${server.address().port}/channels.html`;
    const page = await browser.newPage();
    await page.goto(url);
    mkdirSync(fixture, { recursive: true });

    // a file is opened through the input; the browser's picker is driven by setInputFiles
    const file = {
      format: "radio-channels",
      version: 1,
      channels: [
        { id: "c1", name: "Repeater A", rxHz: 146940000, txHz: 146340000, mode: "NFM", rxTone: null, txTone: null, power: "high", scan: true, squelch: 1, digital: null, extra: null },
        { id: "c2", name: "Simplex", rxHz: 146520000, txHz: 146520000, mode: "FM", rxTone: null, txTone: null, power: "low", scan: false, squelch: 2, digital: null, extra: null },
      ],
      zones: [{ name: "Home", members: ["c1", "c2"] }],
    };
    const inPath = join(fixture, "page-in.json");
    writeFileSync(inPath, JSON.stringify(file, null, 2));
    await page.locator("#file").setInputFiles(inPath);
    // setInputFiles resolves when the change event is dispatched, not when the handler's async read has finished.
    await page.waitForFunction(
      () => document.getElementById("st").textContent.startsWith("Opened page-in.json"),
      null, { timeout: 5000 });

    // the edit card is shown and both rows are listed
    assert.equal(await page.locator("#edit").isVisible(), true, "the edit card opens");
    assert.equal(await page.locator("#rows tr").count(), 2, "two rows");
    assert.equal(await page.locator("#st").textContent(), "Opened page-in.json: 2 channels.");

    const first = page.locator("#rows tr").first();
    const tx = first.locator('input[type="number"]').nth(1);
    const warning = first.getByText("Outside this radio’s transmit bands");
    assert.equal(await warning.isVisible(), false);
    await tx.fill("460000000");
    await tx.blur();
    assert.equal(await warning.isVisible(), true);
    assert.equal(await tx.inputValue(), "460000000");
    await tx.fill("");
    assert.equal(await warning.isVisible(), false);
    await tx.fill("146340000");
    await tx.blur();
    assert.equal(await warning.isVisible(), false);

    // edit the first name
    await page.locator("#rows tr").first().locator("input").first().fill("Repeater B");
    assert.match(await page.locator("#st2").textContent(), /Checked and ready: 2 channels/);

    await page.getByText("Move down").first().click();
    const [moved] = await Promise.all([page.waitForEvent("download"), page.locator("#save").click()]);
    const reordered = JSON.parse(readFileSync(await moved.path(), "utf8"));
    assert.deepEqual(reordered.channels.map(c => c.id), ["c2", "c1"]);
    assert.deepEqual(reordered.zones, file.zones);
    await page.locator("#undo").click();

    // add, then remove it
    await page.locator("#add").click();
    assert.equal(await page.locator("#rows tr").count(), 3, "three rows after add");
    await page.locator("#rows tr").last().getByText("Remove").click();
    assert.equal(await page.locator("#rows tr").count(), 2, "two rows after remove");

    // save, then reopen the saved copy
    const [download] = await Promise.all([page.waitForEvent("download"), page.locator("#save").click()]);
    const outPath = join(fixture, "page-out.json");
    await download.saveAs(outPath);
    const out = JSON.parse(readFileSync(outPath, "utf8"));
    assert.equal(out.channels[0].name, "Repeater B", "the edit is in the saved file");
    assert.equal(out.channels.length, 2, "the removed channel is not saved");
    assert.equal(out.zones[0].members.length, 2, "the zone survives");

    await page.locator("#file").setInputFiles(outPath);
    // The read is asynchronous: setInputFiles returns once the change event has been dispatched, not when the file
    // has been read and parsed, so wait for the handler's own message rather than sampling a moment too early.
    await page.waitForFunction(
      () => document.getElementById("st").textContent.startsWith("Opened page-out.json"),
      null, { timeout: 5000 });
    assert.equal(await page.locator("#st").textContent(), "Opened page-out.json: 2 channels.");
    assert.equal(await page.locator("#rows tr").count(), 2, "the saved file reopens");
    const yaml = member => Buffer.from("channels:\n  - fm: {id: test, name: Local, rxFrequency: 146.52 MHz, txFrequency: 146.52 MHz}\nzones:\n  - {name: Nearby, A: [" + member + "]}\n");
    const choose = async buffer => page.locator("#qdmr").setInputFiles({ name: "test.yaml", mimeType: "text/yaml", buffer });
    await choose(yaml("missing"));
    await page.getByText(/zone member missing/).waitFor();
    assert.ok(await page.locator("#apply").isDisabled());
    assert.equal(await page.locator("#rows tr").count(), 2);
    await choose(yaml("test"));
    await page.getByText(/channel.txFrequency/).waitFor();
    assert.equal(await page.locator("#rows tr").count(), 2);
    await page.locator("#apply").click();
    assert.equal(await page.locator("#rows tr").count(), 1);
    assert.equal(await page.locator("#rows input").nth(1).inputValue(), "146520000");
    assert.equal(await page.locator("#rows input").nth(2).inputValue(), "");
  } finally {
    await browser.close();
    server.close();
  }
});

// A made-up serial port that speaks the page's PC link. It holds an erased channel area, answers 'I', 'L' and 'h',
// stores what 'H' writes, and can refuse one sector so a write stops part way. The page is the real one; only the
// cable is invented. The CRC is the same zip CRC the shared module computes, so the radio's own checksums agree.
const FAKE_RADIO = `
(() => {
  const SECTOR = 4096, BACKUP_SECTORS = 43;
  const T = (() => { const t = new Uint32Array(16); for (let n = 0; n < 16; n++) { let c = n; for (let k = 0; k < 4; k++) c = (c & 1) ? (0xEDB88320 ^ (c >>> 1)) : (c >>> 1); t[n] = c >>> 0; } return t; })();
  const crc32 = (bytes) => { let c = 0xFFFFFFFF; for (let i = 0; i < bytes.length; i++) { c ^= bytes[i]; c = (c >>> 4) ^ T[c & 15]; c = (c >>> 4) ^ T[c & 15]; } return (~c) >>> 0; };
  const area = new Uint8Array(SECTOR * BACKUP_SECTORS).fill(0xFF);
  const state = { area, writes: [], hCalls: 0, refusals: new Set(), how: null, err: null,
    mutate(s, off, b) { area[s * SECTOR + off] = b; },
    digest() { let h = 0; for (let i = 0; i < area.length; i++) h = (h * 31 + area[i]) >>> 0; return h; } };
  // Published first: a failure while installing the port must not hide the radio from the test's diagnostics.
  window.__fake = state;
  let queue = [], waiters = [];
  const push = (bytes) => { for (const b of bytes) queue.push(b); for (const r of waiters.splice(0)) r(); };
  const frame = (cmd, payload) => {
    const f = new Uint8Array(6 + payload.length);
    f[0] = 0xAB; f[1] = 0xCD; f[2] = cmd; f[3] = payload.length & 255; f[4] = payload.length >> 8; f.set(payload, 5);
    let s = 0; for (let i = 2; i < 5 + payload.length; i++) s += f[i]; f[5 + payload.length] = s & 255;
    return f;
  };
  const port = {
    async open() {},
    readable: { getReader() { return {
      async read() { while (!queue.length) await new Promise((r) => waiters.push(r)); const v = new Uint8Array(queue); queue = []; return { value: v, done: false }; },
      releaseLock() {}, async cancel() {},
    }; } },
    writable: { getWriter() { return {
      async write(f) {
        const p = f.slice(5, 5 + (f[3] | f[4] << 8)), cmd = String.fromCharCode(f[2]);
        if (cmd === "I") push(frame(0xC9, new TextEncoder().encode("FAKE RADIO")));
        else if (cmd === "L") { const s = p[0] | p[1] << 8, part = p[2]; push(frame(0xCC, area.slice(s * SECTOR + part * 1024, s * SECTOR + (part + 1) * 1024))); }
        else if (cmd === "h") {
          state.hCalls++;
          const out = new Uint8Array(2 + 4 * 48); out[0] = 0; out[1] = 48;
          for (let s = 0; s < 48; s++) { const c = crc32(area.slice(s * SECTOR, (s + 1) * SECTOR)); out[2 + 4 * s] = c & 255; out[3 + 4 * s] = c >> 8 & 255; out[4 + 4 * s] = c >> 16 & 255; out[5 + 4 * s] = c >>> 24; }
          push(frame(0xE8, out));
        } else if (cmd === "H") {
          const s = p[0] | p[1] << 8, part = p[2];
          if (state.refusals.has(s)) { state.writes.push({ s, refused: true }); push(frame(0xC8, new Uint8Array([0]))); }
          else { area.set(p.slice(3, 3 + 1024), s * SECTOR + part * 1024); state.writes.push({ s, refused: false }); push(frame(0xC8, new Uint8Array([1]))); }
        } else push(frame(f[2] | 0x80, new Uint8Array([0])));
      }, releaseLock() {}, async close() {},
    }; } },
  };
  Object.defineProperty(navigator, "serial", { value: { async requestPort() { return port; } }, configurable: true });
})();
`;

// The same number the fake radio's digest() makes, over a backup file in Node.
function digestOf(bytes) {
  let h = 0;
  for (const b of bytes) h = (h * 31 + b) >>> 0;
  return h;
}

// Serve the repository root the way the test above does, so the page's module imports resolve.
async function serveRoot() {
  const root = join(here, "..", "..");
  const MIME = { ".html": "text/html", ".mjs": "text/javascript", ".js": "text/javascript", ".json": "application/json" };
  const server = createServer((req, res) => {
    const url = req.url.split("?")[0];
    let rel = url === "/channels.html" ? "tools/channels.html" : url.replace(/^\/+/, "");
    let path = join(root, rel);
    if (!existsSync(path) && !url.endsWith(".html")) {
      rel = "tools/" + url.replace(/^\/+/, "");
      path = join(root, rel);
    }
    if (!path.startsWith(root + sep) || !existsSync(path)) {
      res.writeHead(404, { "content-type": "text/plain" });
      res.end("not found: " + rel);
      return;
    }
    res.writeHead(200, { "content-type": MIME[extname(path)] ?? "application/octet-stream" });
    res.end(readFileSync(path));
  });
  await new Promise((r) => server.listen(0, "127.0.0.1", r));
  return { server, url: `http://127.0.0.1:${server.address().port}/channels.html` };
}

const PAGE_FILE = {
  format: "radio-channels",
  version: 1,
  channels: [
    { id: "c1", name: "Repeater A", rxHz: 146940000, txHz: 146340000, mode: "NFM", rxTone: null, txTone: null, power: "high", scan: true, squelch: 1, digital: null, extra: null },
    { id: "c2", name: "Simplex", rxHz: 146520000, txHz: 146520000, mode: "FM", rxTone: null, txTone: null, power: "low", scan: false, squelch: 2, digital: null, extra: null },
  ],
  zones: [{ name: "Home", members: ["c1", "c2"] }],
};

async function openPageWithFakeRadio(page, fixture) {
  mkdirSync(fixture, { recursive: true });
  const inPath = join(fixture, "radio-page-in.json");
  writeFileSync(inPath, JSON.stringify(PAGE_FILE, null, 2));
  await page.locator("#file").setInputFiles(inPath);
  await page.waitForFunction(
    () => document.getElementById("st").textContent.startsWith("Opened radio-page-in.json"),
    null, { timeout: 5000 });
  await page.locator("#connect").click();
  await page.waitForFunction(
    () => document.getElementById("st3").textContent.startsWith("Connected"), null, { timeout: 5000 });
}

test("a channel edited on the radio after the plan is seen, and nothing is written until a new tap", async () => {
  const browser = await chromium.launch({ executablePath: process.env.CHROMIUM_PATH || "/usr/bin/chromium", args: ["--no-sandbox"] });
  const { server, url } = await serveRoot();
  try {
    const page = await browser.newPage();
    await page.addInitScript(FAKE_RADIO);
    await page.goto(url);
    await openPageWithFakeRadio(page, fixture);

    // The page starts the backup download and sets the status on the next line, so the download event can arrive
    // after the text does: wait for the event itself, not for the text.
    const downloadPromise = page.waitForEvent("download", { timeout: 10000 });
    await page.locator("#plan").click();
    await page.waitForFunction(
      () => document.getElementById("st3").textContent.includes("sector(s) differ"), null, { timeout: 15000 });
    const download = await downloadPromise;
    assert.ok(download, "the backup download started by itself with the plan");
    assert.equal(await page.locator("#write").isDisabled(), false, "Write waits for the backup, then opens");

    // A record edited on the radio after the plan: the header is untouched, so only a whole-area check sees it.
    const before = await page.evaluate(() => window.__fake.writes.length);
    await page.evaluate(() => window.__fake.mutate(3, 20, 0x00));
    await page.locator("#write").click();
    await page.waitForFunction(
      () => /radio changed since the plan/.test(document.getElementById("st3").textContent),
      null, { timeout: 5000 });
    assert.equal(await page.evaluate(() => window.__fake.writes.length), before,
      "nothing was written from the stale plan");
    assert.ok(await page.evaluate(() => window.__fake.hCalls) >= 1, "the radio's checksums were asked for");

    await page.locator("#write").click();
    await page.waitForFunction(
      () => /Written:/.test(document.getElementById("st3").textContent), null, { timeout: 15000 });
    assert.ok(await page.evaluate(() => window.__fake.writes.length) > before, "a new tap wrote");
  } finally {
    await browser.close();
    server.close();
  }
});

test("a backup chosen through the page is checked and put back after a write stopped", async () => {
  const browser = await chromium.launch({ executablePath: process.env.CHROMIUM_PATH || "/usr/bin/chromium", args: ["--no-sandbox"] });
  const { server, url } = await serveRoot();
  try {
    const page = await browser.newPage();
    await page.addInitScript(FAKE_RADIO);
    page.on("dialog", (d) => d.accept());
    await page.goto(url);
    await openPageWithFakeRadio(page, fixture);

    // Refuse the member sector, so the write stops after the record sector has landed.
    await page.evaluate(() => window.__fake.refusals.add(1));
    const downloadPromise = page.waitForEvent("download", { timeout: 10000 });
    await page.locator("#plan").click();
    await page.waitForFunction(
      () => document.getElementById("st3").textContent.includes("sector(s) differ"), null, { timeout: 15000 });
    const download = await downloadPromise;
    assert.ok(download, "the backup download started by itself with the plan");
    const backupPath = join(fixture, "radio-page-backup.bin");
    await download.saveAs(backupPath);

    await page.locator("#write").click();
    await page.waitForFunction(
      () => /refused the write at sector 1/.test(document.getElementById("st3").textContent),
      null, { timeout: 15000 });

    await page.locator("#restoreFile").setInputFiles(backupPath);
    await page.waitForFunction(
      () => /Backup chosen/.test(document.getElementById("st3").textContent), null, { timeout: 5000 });
    // The write stopped because the radio refused sector 1 once; clear that refusal so the restore can put the
    // whole backup back, which is what a user does once the radio will take writes again.
    await page.evaluate(() => window.__fake.refusals.clear());
    await page.locator("#restore").click();
    await page.waitForFunction(
      () => /Backup put back/.test(document.getElementById("st3").textContent), null, { timeout: 15000 });
    assert.equal(await page.evaluate(() => window.__fake.digest()), digestOf(readFileSync(backupPath)),
      "the radio holds byte for byte what the backup held");

    // A blob that is not a backup is refused, and the button stays shut.
    const junkPath = join(fixture, "not-a-backup.bin");
    writeFileSync(junkPath, Buffer.alloc(10));
    await page.locator("#restoreFile").setInputFiles(junkPath);
    await page.waitForFunction(
      () => /not a Galena channel backup|backup is 10 bytes/.test(document.getElementById("st3").textContent),
      null, { timeout: 5000 });
    assert.equal(await page.locator("#restore").isDisabled(), true);
  } finally {
    await browser.close();
    server.close();
  }
});

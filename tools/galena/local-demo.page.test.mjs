// SPDX-License-Identifier: GPL-3.0-or-later
// The try page's own test: the real HTML in a browser with the real wasm, served over HTTP the way the
// README says to run it. It changes a setting, clicks Reset to factory, Download and Load, and checks the
// kept image. The Node-only test in flash-image.test.mjs covers the format; this one covers the wiring.

import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync, writeFileSync, existsSync, mkdtempSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { dirname, join, extname, sep } from "node:path";
import { createServer } from "node:http";
import { tmpdir } from "node:os";

const here = dirname(fileURLToPath(import.meta.url));
const root = join(here, "..", "..");
const { FLASH_CHANNEL_LEN } = await import("./flash-image.mjs");

// The CI image carries the browser driver in its own tree; the test takes its path from the environment.
const driver = process.env.CHANNELS_DRIVER || "/usr/src/app/node_modules/.pnpm/playwright@1.58.1/node_modules/playwright/index.js";
const { createRequire } = await import("node:module");
const chromium = createRequire(import.meta.url)(driver).chromium;

const MIME = { ".html": "text/html", ".mjs": "text/javascript", ".js": "text/javascript", ".wasm": "application/wasm", ".json": "application/json" };
const FLASH_KEY = "galena.flash.v1";

// Serve the repository root: the page fetches ../build/wavex-dm32.wasm and (after the flash image move)
// imports ../../tools/galena/flash-image.mjs, so both must resolve.
async function serveRoot() {
  const server = createServer((req, res) => {
    const url = req.url.split("?")[0];
    const path = join(root, url.replace(/^\/+/, ""));
    if (!path.startsWith(root + sep) || !existsSync(path)) {
      res.writeHead(404, { "content-type": "text/plain" });
      res.end("not found: " + url);
      return;
    }
    res.writeHead(200, { "content-type": MIME[extname(path)] ?? "application/octet-stream" });
    res.end(readFileSync(path));
  });
  await new Promise(r => server.listen(0, "127.0.0.1", r));
  return { server, url: `http://127.0.0.1:${server.address().port}/local-demo/index.html` };
}

async function openPage(browser, url) {
  const page = await browser.newPage();
  await page.goto(url);
  await page.waitForFunction(
    () => document.getElementById("status").textContent.includes("Local firmware running"),
    null, { timeout: 20000 });
  return page;
}

// The live radio's settings block, as the page would save it: a changed row shows up here.
const settingsOf = (page) => page.evaluate((channelLen) => {
  radio.flash_save();
  const size = radio.flash_size();
  const bytes = new Uint8Array(radio.memory.buffer, radio.flash_buf(), size);
  return Array.from(bytes.slice(8, size - channelLen));
}, FLASH_CHANNEL_LEN);

const keptBytes = (page) => page.evaluate((key) => {
  const raw = localStorage.getItem(key);
  return raw ? Array.from(Uint8Array.from(atob(raw), c => c.charCodeAt(0))) : null;
}, FLASH_KEY);

test("Reset to factory returns the settings to factory and erases the kept image", async () => {
  const browser = await chromium.launch({ executablePath: process.env.CHROMIUM_PATH || "/usr/bin/chromium", args: ["--no-sandbox"] });
  const { server, url } = await serveRoot();
  try {
    const page = await openPage(browser, url);
    const baseline = await settingsOf(page);

    // Change a Settings row the way the page's own setting control does, then save: the image carries it.
    await page.evaluate(() => radio.setting(2, 1));
    assert.notDeepEqual(await settingsOf(page), baseline, "the changed row did not reach the image");

    await page.locator("#flash-reset").click();
    await page.waitForFunction(() => localStorage.getItem("galena.flash.v1") === null, null, { timeout: 5000 });
    assert.deepEqual(await settingsOf(page), baseline, "Reset left the changed settings in place");
  } finally {
    await browser.close();
    server.close();
  }
});

test("Download image writes a GXF1 image and Load stages it back", async () => {
  const browser = await chromium.launch({ executablePath: process.env.CHROMIUM_PATH || "/usr/bin/chromium", args: ["--no-sandbox"] });
  const { server, url } = await serveRoot();
  const dir = mkdtempSync(join(tmpdir(), "galena-local-demo-"));
  try {
    const page = await openPage(browser, url);
    const live = await settingsOf(page);

    const [download] = await Promise.all([page.waitForEvent("download"), page.locator("#flash-download").click()]);
    const good = join(dir, "galena-flash.bin");
    await download.saveAs(good);
    const bytes = readFileSync(good);
    assert.equal(String.fromCharCode(...bytes.slice(0, 4)), "GXF1", "the download is not a GXF1 image");
    assert.equal(bytes.length, 8 + live.length + FLASH_CHANNEL_LEN, "the download has the wrong length");
    assert.deepEqual(Array.from(bytes.slice(8, 8 + live.length)), live, "the download is not the live settings");

    // Load it through the page's own Load button: the page keeps the staged image, and the radio holds it.
    const [chooser] = await Promise.all([page.waitForEvent("filechooser"), page.locator("#flash-load").click()]);
    await chooser.setFiles(good);
    await page.waitForFunction(() => localStorage.getItem("galena.flash.v1") !== null, null, { timeout: 5000 });
    assert.deepEqual(await keptBytes(page), Array.from(bytes), "the loaded image was not kept");

    // A settings block with one flipped byte has a header the image checks accept: the wasm refuses it and
    // the page changes nothing.
    const corrupt = Buffer.from(bytes);
    corrupt[8 + 8] ^= 0xff;
    const bad = join(dir, "galena-flash-corrupt.bin");
    writeFileSync(bad, corrupt);
    const [badChooser] = await Promise.all([page.waitForEvent("filechooser"), page.locator("#flash-load").click()]);
    await badChooser.setFiles(bad);
    await page.waitForFunction(() => !document.getElementById("message").hidden, null, { timeout: 5000 });
    assert.match(await page.locator("#message").textContent(), /not a Galena flash image/);
    assert.deepEqual(await keptBytes(page), Array.from(bytes), "a refused image was kept");
  } finally {
    await browser.close();
    server.close();
  }
});

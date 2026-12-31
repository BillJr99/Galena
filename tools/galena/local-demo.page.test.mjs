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

// src/settings.h: in saved_t (2120 bytes) last_lat is at 1848, last_lon at 1852, the GPS date
// (ui.c x[43..44], year/month/day) at 1904 and the check word at 2116. A factory reset clears the
// position and the date; the page stores its GPS fix again on the next animation frame, so a
// factory comparison must ignore those fields and the check word, which depends on them.
const POS_LAT = 1848;
const POS_LON = 1852;
const GPS_DATE = 1904;
const CHECK = 2116;
const NO_POSITION = [255, 255, 255, 127];
const FACTORY_IGNORED = [[POS_LAT, POS_LAT + 8], [GPS_DATE, GPS_DATE + 2], [CHECK, CHECK + 4]];
const factoryExceptGps = (bytes) => bytes.filter(
  (_, i) => !FACTORY_IGNORED.some(([a, b]) => i >= a && i < b));

// The page stores its fix on a later frame; wait until both the position and the GPS date are
// set, so a settings block read after this is stable.
const waitForFix = (page) => page.waitForFunction(({ lat, lon, date, noPosition }) => {
  radio.flash_save();
  const size = radio.flash_size();
  const bytes = new Uint8Array(radio.memory.buffer, radio.flash_buf(), size);
  const position = Array.from(bytes.slice(8 + lat, 8 + lon + 4));
  const storedDate = Array.from(bytes.slice(8 + date, 8 + date + 2));
  return !position.every((b, j) => b === noPosition[j]) && storedDate[0] !== 0;
}, { lat: POS_LAT, lon: POS_LON, date: GPS_DATE, noPosition: NO_POSITION }, { timeout: 20000, polling: 100 });

// Wait until the whole settings block matches the baseline again.
const waitForBaseline = (page, baseline) => page.waitForFunction(([base, channelLen]) => {
  radio.flash_save();
  const size = radio.flash_size();
  const bytes = new Uint8Array(radio.memory.buffer, radio.flash_buf(), size);
  const settings = bytes.slice(8, size - channelLen);
  return base.length === settings.length && base.every((b, i) => settings[i] === b);
}, [baseline, FLASH_CHANNEL_LEN], { timeout: 20000, polling: 100 });

const keptBytes = (page) => page.evaluate((key) => {
  const raw = localStorage.getItem(key);
  return raw ? Array.from(Uint8Array.from(atob(raw), c => c.charCodeAt(0))) : null;
}, FLASH_KEY);

test("Reset to factory returns the settings to factory and erases the kept image", async () => {
  const browser = await chromium.launch({ executablePath: process.env.CHROMIUM_PATH || "/usr/bin/chromium", args: ["--no-sandbox"] });
  const { server, url } = await serveRoot();
  try {
    const page = await openPage(browser, url);
    await waitForFix(page);
    const baseline = await settingsOf(page);

    // Change a Settings row the way the page's own setting control does, then save: the image carries it.
    await page.evaluate(() => radio.setting(2, 1));
    assert.notDeepEqual(await settingsOf(page), baseline, "the changed row did not reach the image");

    // Click and read in one task. The page stores its GPS fix on the next animation frame, so
    // this is the factory state with no position yet; no frame can run between the two calls.
    const after = await page.evaluate((channelLen) => {
      document.getElementById("flash-reset").click();
      radio.flash_save();
      const size = radio.flash_size();
      const bytes = new Uint8Array(radio.memory.buffer, radio.flash_buf(), size);
      return Array.from(bytes.slice(8, size - channelLen));
    }, FLASH_CHANNEL_LEN);
    assert.deepEqual(after.slice(POS_LAT, POS_LAT + 4), NO_POSITION, "Reset kept the old latitude");
    assert.deepEqual(after.slice(POS_LON, POS_LON + 4), NO_POSITION, "Reset kept the old longitude");
    assert.deepEqual(after.slice(GPS_DATE, GPS_DATE + 2), [0, 0], "Reset kept the old GPS date");
    assert.deepEqual(factoryExceptGps(after), factoryExceptGps(baseline),
      "Reset left the changed settings in place");

    // The page stores its fix again on a later frame; then the whole block matches the baseline.
    await waitForBaseline(page, baseline);
    assert.deepEqual(await settingsOf(page), baseline, "the page did not store its fix again");
  } finally {
    await browser.close();
    server.close();
  }
});

test("Reset clears the position even when the GPS step is delayed", async () => {
  const browser = await chromium.launch({ executablePath: process.env.CHROMIUM_PATH || "/usr/bin/chromium", args: ["--no-sandbox"] });
  const { server, url } = await serveRoot();
  try {
    const page = await browser.newPage();
    // Delay the draw loop, which is the step that stores the GPS fix after a reset.
    await page.addInitScript(() => {
      const original = window.requestAnimationFrame.bind(window);
      window.requestAnimationFrame = (callback) => setTimeout(() => callback(performance.now()), 500);
    });
    await page.goto(url);
    await page.waitForFunction(
      () => document.getElementById("status").textContent.includes("Local firmware running"),
      null, { timeout: 20000 });
    await waitForFix(page);
    const baseline = await settingsOf(page);
    await page.evaluate(() => radio.setting(2, 1));

    const after = await page.evaluate((channelLen) => {
      document.getElementById("flash-reset").click();
      radio.flash_save();
      const size = radio.flash_size();
      const bytes = new Uint8Array(radio.memory.buffer, radio.flash_buf(), size);
      return Array.from(bytes.slice(8, size - channelLen));
    }, FLASH_CHANNEL_LEN);
    assert.deepEqual(after.slice(POS_LAT, POS_LAT + 4), NO_POSITION, "Reset kept the old latitude");
    assert.deepEqual(after.slice(POS_LON, POS_LON + 4), NO_POSITION, "Reset kept the old longitude");
    assert.deepEqual(after.slice(GPS_DATE, GPS_DATE + 2), [0, 0], "Reset kept the old GPS date");
    assert.deepEqual(factoryExceptGps(after), factoryExceptGps(baseline),
      "Reset left the changed settings in place");

    await waitForBaseline(page, baseline);
    assert.deepEqual(await settingsOf(page), baseline, "the delayed fix was not stored again");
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
    await waitForFix(page);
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

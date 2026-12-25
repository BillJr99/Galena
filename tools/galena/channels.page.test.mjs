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

    // edit the first name
    await page.locator("#rows tr").first().locator("input").first().fill("Repeater B");
    assert.match(await page.locator("#st2").textContent(), /Checked and ready: 2 channels/);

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
  } finally {
    await browser.close();
    server.close();
  }
});

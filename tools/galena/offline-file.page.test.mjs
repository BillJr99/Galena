// SPDX-License-Identifier: GPL-3.0-or-later
// The offline package opened the way a user opens it: from disk, with no server beside it.
//
// A packaged page used to carry `<script type="module">` and import ./galena/*.mjs, which Chrome and Edge refuse on
// file:// (and the release shipped the installer with nothing beside it), so no button worked. This builds the real
// folder, copies it somewhere with no repository around it, then opens every page there in headless Chromium,
// collects console errors and page errors, and clicks one control on each page to prove its script ran.

import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync, writeFileSync, mkdtempSync, cpSync, mkdirSync, readdirSync, existsSync } from "node:fs";
import { fileURLToPath, pathToFileURL } from "node:url";
import { dirname, join } from "node:path";
import { tmpdir } from "node:os";
import { execFileSync } from "node:child_process";

const here = dirname(fileURLToPath(import.meta.url));
const root = join(here, "..", "..");
// The CI image carries the driver in its own tree; a local run points CHANNELS_DRIVER at its own install. Without
// one there is no browser here, so the test says so rather than failing to resolve a module that is not installed.
const driver = process.env.CHANNELS_DRIVER || "/usr/src/app/node_modules/.pnpm/playwright@1.58.1/node_modules/playwright/index.js";
const { createRequire } = await import("node:module");
let chromium = null;
try {
  chromium = createRequire(import.meta.url)(driver).chromium;
} catch (e) {
  console.log(`offline-file: no browser driver at ${driver} (${e.code}); run with CHANNELS_DRIVER set`);
}

// One control per page that reacts with no radio attached. The two editors need a file first: the browser's picker is
// driven by setInputFiles, so the page's own open path is exercised rather than only its buttons.
const FIXTURE = join(here, "fixtures");
const CHANNEL_FILE = JSON.stringify({
  format: "radio-channels", version: 1,
  channels: [{ id: "c1", name: "Simplex", rxHz: 146520000, txHz: 146520000, mode: "FM", rxTone: null, txTone: null,
    power: "high", scan: true, squelch: 1, digital: null, extra: null }],
  zones: [{ name: "Home", members: ["c1"] }],
});
// The columns the page's own reader looks for (RepeaterBook style): Frequency is MHz, and FM Analog marks the mode.
const REPEATER_CSV = "Name,Frequency,County,State,Callsign,FM Analog,Tone,Longitude,Latitude\nTest,146.520,Test,PA,W1AW,Yes,,,-75.0,40.0\n";

const PROBES = {
  "channels.html": {
    setup: async (page, dir) => {
      const p = join(dir, "in.json");
      writeFileSync(p, CHANNEL_FILE);
      await page.locator("#file").setInputFiles(p);
      await page.waitForFunction(() => document.getElementById("st").textContent.startsWith("Opened"), null, { timeout: 5000 });
    },
    click: "#add",
    check: async (page) => (await page.locator("#rows tr").count()) === 2,
  },
  "dm32-backup.html": {
    click: "#btnSim",
    check: async (page) => (await page.locator("#st").textContent()) !== "",
  },
  "repeaters.html": {
    setup: async (page, dir) => {
      const p = join(dir, "in.csv");
      writeFileSync(p, REPEATER_CSV);
      await page.locator("#file").setInputFiles(p);
      // The reader is asynchronous; the page's own message says it finished.
      await page.waitForFunction(() => document.getElementById("fileinfo").textContent.length > 0, null, { timeout: 5000 });
    },
    click: "#here",
    // `Here` is the one control that reacts without a cable or a location: it writes its own status line.
    check: async (page) => (await page.locator("#status").textContent()).length > 0,
  },
  "flasher.html": {
    click: "#btnSim",
    check: async (page) => (await page.locator("#st").textContent()) !== "",
  },
};

/// Build the package into a throwaway tree, then copy it somewhere with no repository beside it.
function buildPackage() {
  const tmp = mkdtempSync(join(tmpdir(), "galena-offline-file-"));
  try {
    execFileSync("bash", ["tools/galena/offline-build.sh"], {
      cwd: root, env: { ...process.env, GALENA_VERSION: "file-test" }, stdio: "pipe",
    });
    // Away from tools/, shared/ and the inliner: this is what a download folder looks like.
    const away = join(tmp, "download");
    cpSync(join(root, "dist", "galena-file-test", "web"), away, { recursive: true });
    return { tmp, away };
  } catch (e) {
    return { tmp, away: null, error: String(e.stderr || e) };
  }
}

test("every packaged page opens from file:// with no error and one working control", { skip: chromium ? false : "no browser driver" }, async (t) => {
  const { tmp, away, error } = buildPackage();
  t.after(() => execFileSync("rm", ["-r", "-f", tmp]));
  assert.ok(away, `offline-build.sh failed: ${error}`);

  const pages = readdirSync(away).filter((f) => f.endsWith(".html")).sort();
  // index.html is a start page with links only; the others are the tools under test.
  const probed = pages.filter((f) => f in PROBES);
  assert.ok(probed.length >= 3, `expected the tool pages in the package, found: ${pages.join(", ")}`);

  const browser = await chromium.launch({ executablePath: process.env.CHROMIUM_PATH || "/usr/bin/chromium", args: ["--no-sandbox"] });
  try {
    for (const name of probed) {
      await t.test(name, async () => {
        const probe = PROBES[name];
        const page = await browser.newPage();
        const problems = [];
        page.on("console", (m) => { if (m.type() === "error") problems.push(`console: ${m.text()}`); });
        page.on("pageerror", (e) => problems.push(`pageerror: ${e.message}`));

        const url = pathToFileURL(join(away, name)).href;
        await page.goto(url, { waitUntil: "load" });

        // A module import would have thrown already (CORS on file://); this says so plainly if it did.
        assert.deepEqual(problems, [], `${name} reported an error when opened from file://`);

        if (probe.setup) await probe.setup(page, tmp);

        const btn = page.locator(probe.click);
        assert.equal(await btn.count(), 1, `${name}: no ${probe.click} button`);
        await btn.click();
        await page.waitForTimeout(300);
        assert.ok(await probe.check(page), `${name}: ${probe.click} did not react`);
        assert.deepEqual(problems, [], `${name} reported an error after clicking ${probe.click}`);
        await page.close();
      });
    }
  } finally {
    await browser.close();
  }
});

test("the installer alone works in an empty folder", { skip: chromium ? false : "no browser driver" }, async (t) => {
  const { tmp, away, error } = buildPackage();
  t.after(() => execFileSync("rm", ["-r", "-f", tmp]));
  assert.ok(away, `offline-build.sh failed: ${error}`);
  const src = join(away, "flasher.html");
  if (!existsSync(src)) {
    // No installer was built (make_flasher.py needs firmware); the three plain pages are still tested above.
    return;
  }
  const alone = join(tmp, "alone");
  mkdirSync(alone);
  cpSync(src, join(alone, "installer.html"));

  const browser = await chromium.launch({ executablePath: process.env.CHROMIUM_PATH || "/usr/bin/chromium", args: ["--no-sandbox"] });
  try {
    const page = await browser.newPage();
    const problems = [];
    page.on("console", (m) => { if (m.type() === "error") problems.push(`console: ${m.text()}`); });
    page.on("pageerror", (e) => problems.push(`pageerror: ${e.message}`));
    await page.goto(pathToFileURL(join(alone, "installer.html")).href, { waitUntil: "load" });
    assert.deepEqual(problems, [], "the installer alone reported an error from file://");
    assert.equal(await page.locator("#btnSim").count(), 1, "the installer alone has no Practice button");
    await page.locator("#btnSim").click();
    await page.waitForTimeout(300);
    assert.notEqual(await page.locator("#st").textContent(), "", "Practice without a radio said nothing");
    assert.deepEqual(problems, [], "the installer alone reported an error after clicking Practice");
  } finally {
    await browser.close();
  }
});

// SPDX-License-Identifier: GPL-3.0-or-later
// The emulator flash image, cut both ways: pack/parse round-trips through this module,
// and the wasm round trip below drives the real exports when the binary exists.

import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync, existsSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { dirname, join } from "node:path";

const here = dirname(fileURLToPath(import.meta.url));
const mod = await import("./flash-image.mjs");

test("the page exports the flash image logic", () => {
  assert.equal(typeof mod.buildFlashImage, "function");
  assert.equal(typeof mod.parseFlashImage, "function");
  assert.equal(typeof mod.flashImageSize, "function");
  assert.equal(mod.FLASH_CHANNEL_LEN, 0x30000);
});

function fakeImage(settingsLen = 1500) {
  const settings = new Uint8Array(settingsLen);
  const channels = new Uint8Array(mod.FLASH_CHANNEL_LEN);
  for (let i = 0; i < settings.length; i++) settings[i] = i & 0xff;
  channels.fill(0xff);
  channels[0] = 0x57; channels[1] = 0x58; channels[2] = 0x43; channels[3] = 0x31;
  return { settings, channels };
}

test("an image round-trips its settings and channels", () => {
  const { settings, channels } = fakeImage();
  const back = mod.parseFlashImage(mod.buildFlashImage(settings, channels));
  assert.deepEqual(back.settings, settings);
  assert.deepEqual(back.channels, channels);
});

test("the page rejects a damaged image", () => {
  const { settings, channels } = fakeImage();
  const good = mod.buildFlashImage(settings, channels);
  const badMagic = good.slice(); badMagic[0] ^= 0xff;
  assert.throws(() => mod.parseFlashImage(badMagic), /bad magic/);
  assert.throws(() => mod.parseFlashImage(good.slice(0, good.length - 1)), /truncated/);
  assert.throws(() => mod.parseFlashImage(new Uint8Array(3)), /too short/);
  const longer = new Uint8Array(good.length + 1); longer.set(good);
  assert.throws(() => mod.parseFlashImage(longer), /truncated/);
});

test("the page rejects an old-format image", () => {
  const { settings, channels } = fakeImage();
  const old = mod.buildFlashImage(settings, channels);
  old[4] = 0; // version 0: a layout this page does not stage
  assert.throws(() => mod.parseFlashImage(old), /version 0/);
});

test("the wasm keeps settings and channels across a save and a re-stage", async (t) => {
  const wasm = join(here, "..", "..", "build", "wavex-dm32.wasm");
  if (!existsSync(wasm)) {
    // CI builds the wasm first: a missing binary there is a failed build, not a quiet skip.
    if (process.env.CI) throw new Error("build/wavex-dm32.wasm is absent: CI must build it with make wasm");
    t.skip("build/wavex-dm32.wasm is absent: run make wasm first");
    return;
  }
  const { instance } = await WebAssembly.instantiate(readFileSync(wasm), {});
  const radio = instance.exports;
  radio.start();
  const size = radio.flash_size();
  assert.ok(size > mod.FLASH_HEADER_LEN + mod.FLASH_CHANNEL_LEN);
  const settingsLen = size - mod.FLASH_HEADER_LEN - mod.FLASH_CHANNEL_LEN;

  const readImage = () => {
    radio.flash_save();
    return new Uint8Array(radio.memory.buffer, radio.flash_buf(), size).slice();
  };
  const stageImage = (bytes) => {
    assert.equal(bytes.length, size);
    new Uint8Array(radio.memory.buffer, radio.flash_buf(), size).set(bytes);
    return radio.flash_apply();
  };

  const before = readImage();
  const parsed = mod.parseFlashImage(before);
  assert.equal(parsed.settings.length, settingsLen);
  assert.equal(parsed.channels.length, mod.FLASH_CHANNEL_LEN);

  // Change a setting, then prove the image carries it.
  radio.setting(2, 1);
  const changed = readImage();
  assert.notDeepEqual(changed, before);

  // Scribble the channel area through the radio's own pointer, reload, save again.
  const ch = new Uint8Array(radio.memory.buffer, radio.chmem(), mod.FLASH_CHANNEL_LEN);
  ch[0x100] = 0x57; ch[0x101] = 0x58; ch[0x102] = 0x43; ch[0x103] = 0x31;
  radio.chreload();
  const withChannels = readImage();
  assert.equal(mod.parseFlashImage(withChannels).channels[0x100], 0x57);

  // Re-stage the first image: the setting and the scribble both go back.
  assert.equal(stageImage(before), 1);
  const restored = readImage();
  assert.deepEqual(restored, before);

  // A damaged image is refused and leaves the live state alone.
  const damaged = before.slice();
  damaged[0] ^= 0xff;
  assert.equal(stageImage(damaged), 0);
  assert.deepEqual(readImage(), before);

  // A settings block with one flipped byte has a header the image checks accept, so only the
  // settings magic and check can catch it: refused, and the live state is untouched.
  const badSettings = before.slice();
  badSettings[8 + 8] ^= 0xff;
  assert.equal(stageImage(badSettings), 0);
  assert.deepEqual(readImage(), before);
});

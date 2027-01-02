// SPDX-License-Identifier: GPL-3.0-or-later
// The codec module file the loader reads, with a made-up module: the page's checks match the
// firmware's, and the slot image is the module plus 0xFF. No real codec is read or built.

import test from "node:test";
import assert from "node:assert/strict";

const mod = await import("./codec-module.mjs");

const MODLEN = 136;
// offMode: 0 good (odd, past the header), 1 even, 2 inside the header, 3 at the end
function build({ magic = mod.CODEC_MAGIC, version = mod.CODEC_VERSION, flags = 1, reserved = 0, length = MODLEN,
                 entryTable = mod.CODEC_HEADER_LEN, offMode = 0, crc = null } = {}) {
  const b = new Uint8Array(MODLEN);
  const v = new DataView(b.buffer);
  v.setUint32(0, magic, true);
  v.setUint16(4, version, true);
  v.setUint16(6, flags, true);
  v.setUint32(8, mod.CODEC_TARGET, true);
  v.setUint32(12, mod.CODEC_WINDOW_ADDR, true);
  v.setUint32(16, mod.CODEC_SLOT_ADDR, true);
  v.setUint32(20, length, true);
  v.setUint32(24, entryTable, true);
  v.setUint16(28, mod.CODEC_ENTRIES, true);
  v.setUint16(30, reserved, true);
  v.setUint32(36, length, true);
  for (let i = 0; i < 19; i++) b[72 + i] = "made-up test module".charCodeAt(i);
  if (entryTable <= MODLEN - mod.CODEC_ENTRIES * 4) {
    for (let i = 0; i < mod.CODEC_ENTRIES; i++) {
      let off;
      if (offMode === 1) off = mod.CODEC_HEADER_LEN + i * 4;
      else if (offMode === 2) off = 4 + i;
      else if (offMode === 3) off = length;
      else off = (mod.CODEC_HEADER_LEN + i * 4) | 1;
      v.setUint32(entryTable + i * 4, off, true);
    }
  }
  v.setUint32(32, crc === null ? mod.moduleCrc(b, length) : crc, true);
  return b;
}

test("a made-up module is accepted, named and sized", () => {
  const b = build();
  const r = mod.validateCodecModule(b);
  assert.equal(r.ok, true);
  assert.equal(r.length, MODLEN);
  assert.equal(r.name, "made-up test module");
  assert.equal(mod.validateCodecModule(b.subarray(0, 95)).ok, false);
});

test("the codec region image is the module then 0xFF, whole sectors", () => {
  const b = build();
  const slot = mod.codecSlotBytes(b, MODLEN);
  assert.equal(slot.length, mod.CODEC_SLOT_BYTES);
  assert.deepEqual(slot.subarray(0, MODLEN), b);
  assert.ok(slot.subarray(MODLEN).every(x => x === 0xff));
  assert.equal(mod.CODEC_SLOT_BYTES % 4096, 0);
});

test("the SHA-256 is over the stored bytes with its own field zero", async () => {
  const b = build();
  const sha = await mod.moduleSha256(b, MODLEN);
  assert.match(sha, /^[0-9a-f]{64}$/);
  const flipped = b.slice(); flipped[100] ^= 1;
  assert.notEqual(await mod.moduleSha256(flipped, MODLEN), sha);
});

test("the refusals name the field", () => {
  const cases = [
    [{ magic: 0x12345678 }, "magic"],
    [{ version: mod.CODEC_VERSION + 1 }, "version"],
    [{ flags: 0 }, "flags"],
    [{ reserved: 7 }, "flags"],
    [{ length: MODLEN + 1 }, "length"],
    [{ entryTable: 0xFFFFFFE0 }, "table-end"],
    [{ entryTable: mod.CODEC_HEADER_LEN + 2 }, "table"],
    [{ offMode: 1 }, "entry"],
    [{ offMode: 2 }, "entry"],
    [{ offMode: 3 }, "entry"],
    [{ crc: 1 }, "crc"],
  ];
  for (const [over, reason] of cases) {
    const r = mod.validateCodecModule(build(over));
    assert.equal(r.ok, false, JSON.stringify(over));
    assert.equal(r.reason, reason, JSON.stringify(over));
  }
});

test("the radio ID is the CRC-32 of the calibration working image", () => {
  const page = new Uint8Array(4096);
  page[0] = 1;
  assert.equal(mod.codecRadioId(page), 0, "no page marker: no radio ID");
  page[mod.CODEC_CAL_PAGE_OFFSET] = mod.CODEC_CAL_PAGE_ID;
  const im = new Uint8Array(mod.CODEC_CAL_WORKING_LEN);
  im.set(page.subarray(0, 0x108), 0);
  im.set(page.subarray(0x200, 0x215), 0x108);
  im.set(page.subarray(0x300, 0x350), 0x11D);
  const id = mod.codecRadioId(page);
  assert.equal(id, mod.crc32(im));
  const outside = page.slice(); outside[0x400] ^= 1;
  assert.equal(mod.codecRadioId(outside), id, "a byte outside the working image doesn't change the ID");
  const inside = page.slice(); inside[0x200] ^= 1;
  assert.notEqual(mod.codecRadioId(inside), id, "a byte inside the working image changes the ID");
});

test("the header layout matches the firmware's packed struct", () => {
  assert.equal(mod.CODEC_HEADER_LEN, 96);
  assert.equal(mod.CODEC_SLOT_SIZE, 0x18000);
  assert.equal(mod.CODEC_SLOT_LIMIT, 0x030FD000);
  assert.equal(mod.CODEC_SLOT_BYTES, 0x15000);
  assert.equal(mod.CODEC_SLOT_SECTORS, 21);
  assert.equal(mod.CODEC_WINDOW_SIZE, 83456);
  assert.equal(mod.CODEC_ENTRIES, 10);
});

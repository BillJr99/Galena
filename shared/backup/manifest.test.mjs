// SPDX-License-Identifier: GPL-3.0-or-later
// The backup manifest's unit tests. They run in Node with no packages and no browser: node --test finds them through
// tools/ci/shared-tests.sh.

import test from "node:test";
import assert from "node:assert/strict";

const { FORMAT, VERSION, BACKUP_SIZES, serialize, parse, verify } = await import("./manifest.mjs");

const SHA = "a".repeat(64);
const QUICK = 0x140000;

function manifest(over = {}) {
  return { format: FORMAT, version: VERSION, name: "dm32-backup-2026-12-24-ABCD1234-quick.bin",
    size: QUICK, sha256: SHA, date: "2026-12-24", ...over };
}

test("the format is named and versioned", () => {
  assert.equal(FORMAT, "dm32-backup-manifest");
  assert.equal(VERSION, 1);
  // The two sizes dm32-backup.html writes: calibration and channels, whole chip.
  assert.deepEqual(BACKUP_SIZES, [0x140000, 0x1000000]);
});

test("a written manifest reads back the same", () => {
  const text = serialize(manifest());
  const back = parse(text);
  assert.deepEqual(back, manifest());
  assert.match(text.split("\n")[0], /^dm32-backup-manifest-1$/);
});

test("a manifest survives a name with two spaces in it", () => {
  const m = manifest({ name: "dm32-backup-2026-12-24-full.bin" });
  assert.equal(parse(serialize(m)).name, m.name);
});

test("anything that isn't one of our manifests reads as null", () => {
  const good = serialize(manifest());
  assert.equal(parse(""), null);
  assert.equal(parse(null), null);
  assert.equal(parse(good.replace("dm32-backup-manifest-1", "dm32-backup-manifest-2")), null, "another version");
  assert.equal(parse(good.replace(FORMAT, "radio-channels")), null, "another format");
  assert.equal(parse(good + "extra\n"), null, "an extra line");
  assert.equal(parse(good.replace("  ", " ")), null, "one space where two belong");
  assert.equal(parse(serialize(manifest({ name: "other.bin" }))), null, "not the backup page's name");
  assert.equal(parse(serialize(manifest({ name: "dm32-backup-2026-12-24-PRACTICE.bin" }))), null, "no full or quick tag");
  assert.equal(parse(serialize(manifest({ sha256: "A".repeat(64) }))), null, "upper case digest");
  assert.equal(parse(serialize(manifest({ sha256: "a".repeat(63) }))), null, "short digest");
  assert.equal(parse(serialize(manifest({ size: "1.25" }))), null, "a size that isn't a whole number");
  assert.equal(parse(serialize(manifest({ date: "24-12-2026" }))), null, "a date that isn't ISO");
});

test("a backup that matches its manifest verifies ok", () => {
  const m = manifest();
  const r = verify(new Uint8Array(QUICK), serialize(m), SHA);
  assert.equal(r.state, "ok");
  assert.equal(r.manifest.size, QUICK);
});

test("a missing manifest says missing, not ok", () => {
  assert.equal(verify(new Uint8Array(QUICK), null, SHA).state, "missing");
  assert.equal(verify(new Uint8Array(QUICK), "", SHA).state, "missing");
});

test("a manifest that isn't ours says bad-manifest", () => {
  assert.equal(verify(new Uint8Array(QUICK), "not a manifest\n", SHA).state, "bad-manifest");
  assert.equal(verify(new Uint8Array(QUICK), serialize(manifest({ name: "other.bin" })), SHA).state, "bad-manifest");
});

test("a backup of the other size says size", () => {
  const m = manifest();
  assert.equal(verify(new Uint8Array(QUICK - 1), serialize(m), SHA).state, "size");
  assert.equal(verify(new Uint8Array(0x1000000), serialize(m), SHA).state, "size");
});

test("bytes that don't hash to the digest say digest", () => {
  const m = manifest();
  assert.equal(verify(new Uint8Array(QUICK), serialize(m), "b".repeat(64)).state, "digest");
});

test("a backup saved under another name still verifies, and the rename is reported", () => {
  // A browser saves a second copy as "name (1).bin". The size and digest are the same bytes, so the backup is
  // accepted; the name difference is a note (`renamed`), never a refusal.
  const m = manifest({ name: "dm32-backup-2026-12-24-ABCD1234-quick.bin" });
  const r = verify(new Uint8Array(QUICK), serialize(m), SHA, "dm32-backup-2026-12-24-ABCD1234-quick (1).bin");
  assert.equal(r.state, "ok");
  assert.equal(r.renamed, true);
  const same = verify(new Uint8Array(QUICK), serialize(m), SHA, m.name);
  assert.equal(same.state, "ok");
  assert.equal(same.renamed, false);
  // With no name to compare (the caller only has the bytes) there is nothing to report either way.
  assert.equal(verify(new Uint8Array(QUICK), serialize(m), SHA).renamed, false);
});

// SPDX-License-Identifier: GPL-3.0-or-later
// MDC header extension in the flasher page, run in Node with stubs. The page builds a 4 KB header with
// "WXID" plus an MDC1 extension at offset 16 (u8 count, then u16 LE unit + 7 NUL-padded label bytes each)
// and sends it last over the existing ID database write, so the radio never uses a half-written list.
// Synthetic DOM only: no radio, no uploads, no files.
import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { dirname, join } from "node:path";

const here = dirname(fileURLToPath(import.meta.url));
const html = readFileSync(join(here, "..", "flasher-template.html"), "utf8");

// The page's own helpers, sliced out: mdcCollect reads stub inputs, mdcWriteHeader fills a header.
const begin = html.indexOf("function mdcCollect");
const end = html.indexOf('$("idWrite").onclick', begin);
assert.ok(begin > 0 && end > begin, "the MDC block was not found: update the slice");
const factory = new Function("sandbox", "const { $, document } = sandbox;\n" + html.slice(begin, end) + "\nreturn { mdcCollect, mdcWriteHeader, mdcHasRows };");

function page(values) {
  const els = {};
  for (const [k, v] of Object.entries(values)) els[k] = { value: v };
  const get = id => els[id] || (els[id] = { value: "" });
  return factory({ $: get, document: { getElementById: get } });
}

test("valid rows sort and encode exactly", () => {
  const fns = page({ mdc_u0: "0010", mdc_n0: "AB", mdc_u1: "0001", mdc_n1: "C" });
  const rows = fns.mdcCollect();
  assert.deepEqual(rows.map(r => r.unit), [1, 16]);
  const h = fns.mdcWriteHeader(new Uint8Array(4096).fill(0xFF), rows);
  assert.deepEqual([...h.slice(16, 21)], [0x4D, 0x44, 0x43, 0x31, 2]);
  assert.deepEqual([...h.slice(21, 30)], [1, 0, 67, 0, 0, 0, 0, 0, 0]);
  assert.deepEqual([...h.slice(30, 39)], [16, 0, 65, 66, 0, 0, 0, 0, 0]);
});

test("duplicates are refused", () => {
  const fns = page({ mdc_u0: "0005", mdc_n0: "A", mdc_u1: "0005", mdc_n1: "B" });
  assert.throws(() => fns.mdcCollect(), /listed twice/);
});

test("unit zero and non-hex are refused", () => {
  assert.throws(() => page({ mdc_u0: "0000", mdc_n0: "A" }).mdcCollect(), /out of range/);
  assert.throws(() => page({ mdc_u0: "G00", mdc_n0: "A" }).mdcCollect(), /not hex/);
  assert.throws(() => page({ mdc_u0: "10000", mdc_n0: "A" }).mdcCollect(), /not hex/);
});

test("bad labels are refused and empty rows skipped", () => {
  assert.throws(() => page({ mdc_u0: "0001", mdc_n0: "ABCDEFGH" }).mdcCollect(), /1 to 7/);
  assert.throws(() => page({ mdc_u0: "0001", mdc_n0: "A\x01B" }).mdcCollect(), /printable/);
  assert.throws(() => page({ mdc_u0: "0001", mdc_n0: "   " }).mdcCollect(), /besides spaces/);
  assert.throws(() => page({ mdc_u0: "0001", mdc_n0: "" }).mdcCollect(), /1 to 7/);
  assert.deepEqual(page({}).mdcCollect(), []);
});

test("no rows keeps the legacy 0xFF extension area", () => {
  const fns = page({});
  const h = fns.mdcWriteHeader(new Uint8Array(4096).fill(0xFF), []);
  assert.ok(h.slice(16, 64).every(b => b === 0xFF), "bytes 16..63 stay erased");
});

test("lowercase hex and max unit work", () => {
  assert.deepEqual(page({ mdc_u0: "ff", mdc_n0: "Z" }).mdcCollect().map(r => r.unit), [255]);
  assert.deepEqual(page({ mdc_u0: "FFFF", mdc_n0: "TOP" }).mdcCollect().map(r => r.unit), [65535]);
});

test("MDC-only replacement requires confirmation and a successful erase", async () => {
  const cells = {};
  const get = id => cells[id] ??= { value: "" };
  const calls = [];
  let accepted = false, erased = false;
  const run = new Function("$", "document", "guard", "pcCmd", "pcSt", "idRecs", "pc", "confirm",
    html.slice(begin, html.indexOf('$("idClear").onclick', end)));
  run(get, { getElementById: get }, fn => fn(), async (command, payload) => {
    calls.push(command);
    if (command === "K") return [Number(erased)];
    if (payload[2] === 0) {
      assert.deepEqual(payload.slice(7, 11), [0, 0, 0, 0]);
      assert.deepEqual(payload.slice(19, 24), [77, 68, 67, 49, 1]);
    }
    return [1];
  }, () => {}, null, true, () => accepted);
  get("mdc_u0").value = "1234";
  get("mdc_n0").value = "LOCAL";
  await get("idWrite").onclick();
  assert.deepEqual(calls, []);
  accepted = true;
  await assert.rejects(get("idWrite").onclick(), /Upload stopped/);
  assert.deepEqual(calls, ["K"]);
  erased = true;
  await get("idWrite").onclick();
  assert.deepEqual(calls, ["K", "K", "D", "D", "D", "D"]);
});

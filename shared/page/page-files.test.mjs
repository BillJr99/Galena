// SPDX-License-Identifier: MIT
import test from "node:test";
import assert from "node:assert/strict";
import { readdirSync, readFileSync, statSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { dirname, join } from "node:path";

const here = dirname(fileURLToPath(import.meta.url));

function walk(dir) {
  const out = [];
  for (const name of readdirSync(dir)) {
    const full = join(dir, name);
    if (statSync(full).isDirectory()) out.push(...walk(full));
    else out.push(full);
  }
  return out;
}

test("no file in this folder names a network address", () => {
  const files = walk(here);
  assert.ok(files.length > 1, "expected the page files to be present");
  for (const file of files) {
    const text = readFileSync(file, "utf8");
    assert.equal(
      /https?:\/\//i.test(text),
      false,
      file + " names a network address",
    );
  }
});

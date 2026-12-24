// SPDX-License-Identifier: MIT
// A read that times out must stop: the reader is cancelled and no new read starts
// until that cancel settles. A backup that fails must not leave the write locked,
// and the shell's own Back up button must go through the same path as Connect.
import { test } from "node:test";
import assert from "node:assert/strict";
import { SerialLink, FakeLink } from "./link.mjs";
import { Session } from "./session.mjs";
import { makeDescription } from "./backup.mjs";

function linkWithReader(readImpl) {
  const link = new SerialLink({});
  link.reader = { read: readImpl, cancel: () => {}, releaseLock: () => {} };
  link.writer = { write: () => {}, releaseLock: () => {} };
  return link;
}

const bytes = (n, fill) => new Uint8Array(n).fill(fill || 0);

test("a timed-out read cancels the reader and waits for the cancel to settle", async () => {
  let cancels = 0;
  let reads = 0;
  const link = new SerialLink({});
  link.reader = {
    read: () => {
      reads++;
      if (reads === 1) return Promise.resolve({ done: false, value: bytes(2) });
      // The second read never answers, so the deadline has to end the call.
      return new Promise(() => {});
    },
    cancel: () => { cancels++; return Promise.resolve(); },
    releaseLock: () => {},
  };
  link.writer = { write: () => {}, releaseLock: () => {} };
  await assert.rejects(link.read(8, 20), /time/i);
  assert.equal(cancels, 1, "the reader is cancelled");
  assert.equal(reads, 2, "the next read is the one that hangs, not a third read");
});

test("a failed second backup leaves the write locked", async () => {
  const link = new FakeLink();
  let calls = 0;
  const adapter = {
    async identify() { return { radio: "unit-radio-a", firmware: "1.0" }; },
    async backup(l, progress) {
      calls++;
      const first = await l.read(16, 2000);
      const second = await l.read(16, 2000);
      if (calls > 1 && first[0] !== second[0]) {
        throw new Error("two reads of the first block differed");
      }
      const parts = { "block0.bin": bytes(64, 7) };
      return { description: makeDescription("unit-radio-a", "1.0", parts), parts };
    },
    async write(l, data, progress) { await l.write(data); },
    async verify() { return true; },
    practiceLink() { return new FakeLink(); },
  };
  const session = new Session(adapter, link);
  await session.identify();
  const saved = await session.backup();
  assert.equal(await session.check(saved.description, saved.parts), true);
  assert.equal(session.readyToWrite, true);

  // A second backup that fails must leave the write locked, not leave the old
  // readyToWrite standing.
  let n = 0;
  link.onRead = (len) => bytes(len, ++n % 2 ? 0 : 1);
  await assert.rejects(session.backup(), /differed/);
  assert.equal(session.readyToWrite, false, "a failed backup locks the write again");
});

test("the shell's Back up button goes through the same path as Connect", async () => {
  const { readFileSync } = await import("node:fs");
  const shell = readFileSync(new URL("./shell.mjs", import.meta.url), "utf8");
  assert.match(shell, /el\.backup\.addEventListener\("click",\s*\(\)\s*=>\s*start\(/,
    "the Back up button must call start(), the same path Connect uses");
});

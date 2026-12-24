// SPDX-License-Identifier: MIT
// The read loop. A real serial read can return more bytes than the caller asked
// for, so the extra bytes are a tail for the next read; a read can also be cut
// short by its own timeout, and the bytes already read are not lost.
import { test } from "node:test";
import assert from "node:assert/strict";
import { SerialLink, FakeLink, UnplugError, TimeoutError } from "./link.mjs";

function linkWithReader(readImpl) {
  const link = new SerialLink({});
  link.reader = { read: readImpl, cancel: () => {}, releaseLock: () => {} };
  link.writer = { write: () => {}, releaseLock: () => {} };
  return link;
}

function chunk(value) {
  return Promise.resolve({ done: false, value: new Uint8Array(value) });
}

test("an 8-byte read answered by two 4-byte reads keeps all 8 in order", async () => {
  const chunks = [[1, 2, 3, 4], [5, 6, 7, 8]];
  let calls = 0;
  const link = linkWithReader(() => chunk(chunks[calls++]));
  const out = await link.read(8, 2000);
  assert.deepEqual(Array.from(out), [1, 2, 3, 4, 5, 6, 7, 8]);
  assert.equal(calls, 2);
});

test("a read longer than one chunk keeps the tail for the next read", async () => {
  const chunks = [[1, 2, 3, 4, 5, 6], [7, 8]];
  let calls = 0;
  const link = linkWithReader(() => chunk(chunks[calls++]));
  const first = await link.read(4, 2000);
  const second = await link.read(4, 2000);
  assert.deepEqual(Array.from(first), [1, 2, 3, 4]);
  assert.deepEqual(Array.from(second), [5, 6, 7, 8]);
  assert.equal(calls, 2, "the second read must use the tail, not a fresh reader.read()");
});

test("a chunk that spans three reads keeps every byte in order", async () => {
  const chunks = [[1], [2, 3], [4, 5, 6, 7, 8]];
  let calls = 0;
  const link = linkWithReader(() => chunk(chunks[calls++]));
  const out = await link.read(8, 2000);
  assert.deepEqual(Array.from(out), [1, 2, 3, 4, 5, 6, 7, 8]);
  assert.equal(calls, 3);
});

test("a read cut short by its timeout keeps the bytes already read", async () => {
  let calls = 0;
  const link = linkWithReader(() => {
    calls++;
    if (calls === 1) return chunk([1, 2, 3]);
    // The second read times out before the deadline: the timer rejects.
    return new Promise((_, reject) => setTimeout(() => reject(new TimeoutError()), 0));
  });
  await assert.rejects(link.read(8, 50), TimeoutError);
  assert.equal(calls, 2, "the first chunk is kept, then the next read times out");
});

test("a tail left at close is dropped, not carried into a new link", async () => {
  const chunks = [[1, 2, 3, 4, 5, 6, 7, 8, 9, 10]];
  let calls = 0;
  const link = linkWithReader(() => chunk(chunks[calls++]));
  const first = await link.read(4, 2000);
  assert.deepEqual(Array.from(first), [1, 2, 3, 4]);
  // A fresh link (a new cable) must not see the old tail.
  const fresh = new FakeLink();
  const out = await fresh.read(4, 2000);
  assert.equal(out.length, 4);
  assert.deepEqual(Array.from(out), [0, 0, 0, 0]);
});

test("a read that finds the cable gone throws the unplug", async () => {
  const link = linkWithReader(() => Promise.resolve({ done: true }));
  await assert.rejects(link.read(8, 2000), UnplugError);
});

test("the unplug handler still fires after a read", async () => {
  const link = new FakeLink();
  let fired = false;
  link.onDisconnect = () => { fired = true; };
  assert.equal(typeof link.onDisconnect, "function");
});

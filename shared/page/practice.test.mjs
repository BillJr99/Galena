// SPDX-License-Identifier: MIT
import test from "node:test";
import assert from "node:assert/strict";
import { Session } from "./session.mjs";
import { PracticeAdapter } from "./shell.mjs";

// The shell's own practice radio: no cable, and it still runs every step.
test("the practice adapter identifies, backs up, checks, writes and verifies", async () => {
  const adapter = new PracticeAdapter();
  const session = new Session(adapter, adapter.practiceLink());
  const identity = await session.identify();
  assert.equal(identity.radio, "practice-radio");

  const saved = await session.backup();
  assert.equal(saved.description.radio, "practice-radio");
  assert.equal(saved.description.format, "radio-backup");
  assert.equal(saved.description.version, 1);

  assert.equal(await session.check(saved.description, saved.parts), true);
  assert.equal(session.readyToWrite, true);

  const data = saved.parts["block0.bin"];
  const result = await session.write(data);
  assert.equal(result.ok, true);
  assert.equal(result.stage, "verify");
});

// The page must refuse to write when the practice radio is re-identified
// after the backup: a new identification is not covered by the old backup.
test("re-identifying the practice radio locks the write again", async () => {
  const adapter = new PracticeAdapter();
  const session = new Session(adapter, adapter.practiceLink());
  await session.identify();
  const saved = await session.backup();
  await session.check(saved.description, saved.parts);
  const data = saved.parts["block0.bin"];
  await session.identify();
  assert.equal(session.readyToWrite, false);
  await assert.rejects(session.write(data), /backup/i);
});

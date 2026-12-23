// SPDX-License-Identifier: MIT
import test from 'node:test';
import assert from 'node:assert/strict';
import { Session } from './session.mjs';
import { FakeLink, UnplugError, CableError } from './link.mjs';
import { makeDescription } from './backup.mjs';

const RADIO_A = 'unit-radio-a';
const RADIO_B = 'unit-radio-b';

const bytes = (n, fill) => new Uint8Array(n).fill(fill || 0);
const same = (a, b) => a.length === b.length && a.every((v, i) => v === b[i]);

// A controllable adapter. The session owns the step order and the write lock;
// the adapter owns the radio protocol, including reading the first block twice.
function fakeAdapter(opts = {}) {
  const calls = [];
  return {
    calls,
    async identify(link) {
      calls.push('identify');
      if (opts.unplugIdentify) throw new UnplugError('the cable was unplugged');
      return opts.identity || { radio: RADIO_A, firmware: '1.0' };
    },
    async backup(link, progress) {
      calls.push('backup');
      const first = await link.read(16, 2000);
      const second = await link.read(16, 2000);
      if (!same(first, second)) {
        throw new CableError('two reads of the first block differed; the USB cable may be corrupting data');
      }
      const parts = { 'block0.bin': opts.part || bytes(64, 7) };
      const description = makeDescription(opts.backupRadio || RADIO_A, '1.0', parts);
      return { description, parts };
    },
    async write(link, data, progress) {
      calls.push('write');
      if (opts.unplugWrite) throw new UnplugError('the cable was unplugged');
      await link.write(data);
    },
    async verify(link, data, progress) {
      calls.push('verify');
      return opts.verifyResult === undefined ? true : opts.verifyResult;
    },
    practiceLink() {
      return new FakeLink();
    },
  };
}

function linkWith(opts = {}) {
  const link = new FakeLink();
  if (opts.differingFirstBlock) {
    let n = 0;
    link.onRead = (len) => bytes(len, ++n);
  }
  if (opts.unplugBackup) link.onRead = () => { throw new UnplugError('the cable was unplugged'); };
  return link;
}

async function readySession(opts = {}) {
  const link = linkWith(opts);
  const adapter = fakeAdapter(opts);
  const session = new Session(adapter, link);
  await session.identify();
  await session.backup();
  await session.check(session.backup.description, session.backup.parts);
  return { session, link, adapter };
}

test('write before any backup is refused', async () => {
  const session = new Session(fakeAdapter(), new FakeLink());
  await assert.rejects(session.write(bytes(8)), /identify/i);
});

test('write after a failed backup check is refused', async () => {
  const { session } = await readySession();
  const bad = { 'block0.bin': bytes(64, 9) };
  assert.equal(await session.check(session.backup.description, bad), false);
  await assert.rejects(session.write(bytes(8)), /backup/i);
});

test('write to a different radio is refused', async () => {
  const { session } = await readySession();
  await session.identify.call(Object.assign(session, {}));
  const other = new Session(fakeAdapter({ identity: { radio: RADIO_B, firmware: '1.0' }, backupRadio: RADIO_B }), new FakeLink());
  await other.identify();
  await other.backup();
  await other.check(other.backup.description, other.backup.parts);
  await assert.rejects(session.write(bytes(8)), /backup/i);
  assert.equal(other.readyToWrite, true);
});

test('a backup made for another radio does not unlock this one', async () => {
  const { session } = await readySession();
  const foreign = makeDescription(RADIO_B, '1.0', { 'block0.bin': bytes(64, 7) });
  assert.equal(await session.check(foreign, { 'block0.bin': bytes(64, 7) }), false);
  await assert.rejects(session.write(bytes(8)), /backup/i);
});

test('unplug during backup ends with a clear message', async () => {
  const session = new Session(fakeAdapter(), linkWith({ unplugBackup: true }));
  await session.identify();
  await assert.rejects(session.backup(), /unplug/i);
});

test('unplug during write is reported as a write failure', async () => {
  const { session } = await readySession({ unplugWrite: true });
  const result = await session.write(bytes(8));
  assert.equal(result.ok, false);
  assert.equal(result.stage, 'write');
  assert.match(result.error, /unplug/i);
});

test('two reads that differ stop the backup with cable advice', async () => {
  const session = new Session(fakeAdapter(), linkWith({ differingFirstBlock: true }));
  await session.identify();
  await assert.rejects(session.backup(), /cable/i);
});

test('a verify mismatch is a failure, never a finish', async () => {
  const { session, adapter } = await readySession({ verifyResult: false });
  const result = await session.write(bytes(8));
  assert.equal(result.ok, false);
  assert.equal(result.stage, 'verify');
  assert.match(result.error, /does not match/i);
  assert.deepEqual(adapter.calls, ['identify', 'backup', 'write', 'verify']);
});

test('the practice link goes through identify, backup, check, write and verify', async () => {
  const link = new FakeLink();
  let n = 0;
  link.onRead = (len) => bytes(len, 0x5a);
  link.onWrite = () => {};
  const adapter = {
    calls: [],
    practiceLink() { return link; },
    async identify(l) { this.calls.push('identify'); await l.read(8, 2000); return { radio: 'practice-radio', firmware: '1.0' }; },
    async backup(l) {
      this.calls.push('backup');
      const first = await l.read(16, 2000);
      const second = await l.read(16, 2000);
      if (!same(first, second)) throw new CableError('two reads differed');
      const parts = { 'block0.bin': bytes(64, 0x5a) };
      return { description: makeDescription('practice-radio', '1.0', parts), parts };
    },
    async write(l, data) { this.calls.push('write'); await l.write(data); },
    async verify(l, data) {
      this.calls.push('verify');
      const got = await l.read(data.length, 2000);
      return same(got, data);
    },
  };
  const session = new Session(adapter, adapter.practiceLink());
  await session.identify();
  await session.backup();
  assert.equal(await session.check(session.backup.description, session.backup.parts), true);
  const result = await session.write(bytes(64, 0x5a));
  assert.equal(result.ok, true);
  assert.deepEqual(adapter.calls, ['identify', 'backup', 'write', 'verify']);
  assert.equal(n, 0);
});

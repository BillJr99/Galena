// SPDX-License-Identifier: MIT
// The step order and the write lock. The shell drives these steps; it does
// not decide when a write is allowed.

import { checkDescription } from "./backup.mjs";

export class Session {
  constructor(adapter, link) {
    this.adapter = adapter;
    this.link = link;
    this.radio = null;
    this.firmware = null;
    this.saved = null;
    this.readyToWrite = false;
    // The page sets this to a function that takes a fraction from 0 to 1.
    this.progress = () => {};
  }

  // Identifying again locks the write again: a fresh identification is not
  // covered by a backup taken before it.
  async identify() {
    const identity = await this.adapter.identify(this.link);
    this.radio = identity ? identity.radio : null;
    this.firmware = identity ? identity.firmware : null;
    this.saved = null;
    this.readyToWrite = false;
    return identity;
  }

  async backup() {
    // Lock the write before the read, so a backup that fails cannot leave the
    // previous backup's unlock standing.
    this.readyToWrite = false;
    const result = await this.adapter.backup(this.link, this.progress);
    this.saved = { description: result.description, parts: result.parts };
    return this.saved;
  }

  // A failed check locks the write again, so a later write cannot slip past
  // a backup that did not match.
  async check(description, parts) {
    const ok = checkDescription(description, parts, this.radio);
    this.readyToWrite = ok;
    return ok;
  }

  async write(data) {
    if (!this.radio) throw new Error("identify the radio before writing");
    if (!this.readyToWrite) throw new Error("check a backup of this radio before writing");

    try {
      await this.adapter.write(this.link, data, this.progress);
    } catch (err) {
      return { ok: false, stage: "write", error: message(err) };
    }

    let ok = false;
    try {
      ok = await this.adapter.verify(this.link, data, this.progress);
    } catch (err) {
      return { ok: false, stage: "verify", error: message(err) };
    }
    if (!ok) {
      return { ok: false, stage: "verify", error: "the radio does not match the written data" };
    }
    return { ok: true, stage: "verify" };
  }
}

function message(err) {
  return err && err.message ? err.message : String(err);
}

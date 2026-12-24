// SPDX-License-Identifier: MIT
// The shared page shell. It knows the steps, not any one radio.

import { Session } from "./session.mjs";
import { SerialLink, FakeLink, CableError } from "./link.mjs";
import { makeDescription } from "./backup.mjs";

const $ = (id) => document.getElementById(id);

function sameBytes(a, b) {
  if (!(a instanceof Uint8Array) || !(b instanceof Uint8Array)) return false;
  if (a.length !== b.length) return false;
  for (let i = 0; i < a.length; i++) if (a[i] !== b[i]) return false;
  return true;
}

// A practice radio: deterministic bytes, and it keeps what was written so
// verify has something real to compare.
class PracticeLink extends FakeLink {
  constructor() {
    super();
    this.memory = new Uint8Array(256);
    for (let i = 0; i < this.memory.length; i++) this.memory[i] = (i * 7 + 3) & 0xff;
    this.offset = 0;
    this.lastWritten = null;
    this.onRead = (len) => {
      const out = new Uint8Array(len);
      for (let i = 0; i < len; i++) out[i] = this.memory[i % this.memory.length];
      return out;
    };
    this.onWrite = (data) => {
      this.lastWritten = data;
    };
  }
}

// The adapter used when this page is opened on its own. A real build passes
// its own adapter to boot().
export class PracticeAdapter {
  constructor() {
    this.radio = "practice-radio";
    this.firmware = "1.0";
  }

  practiceLink() {
    return new PracticeLink();
  }

  async identify(link) {
    await link.read(8, 2000);
    return { radio: this.radio, firmware: this.firmware };
  }

  async backup(link, progress) {
    const first = await link.read(16, 2000);
    const second = await link.read(16, 2000);
    if (!sameBytes(first, second)) {
      throw new CableError("two reads of the first block differed; the USB cable may be corrupting data");
    }
    const parts = { "block0.bin": first };
    progress(1);
    return { description: makeDescription(this.radio, this.firmware, parts), parts };
  }

  async write(link, data, progress) {
    await link.write(data);
    progress(1);
  }

  async verify(link, data) {
    return !!link.lastWritten && sameBytes(link.lastWritten, data);
  }
}

export function boot(adapter) {
  const el = {
    connect: $("connect"),
    practice: $("practice"),
    backup: $("backup"),
    save: $("save"),
    write: $("write"),
    file: $("file"),
    bar: $("bar"),
    fill: $("fill"),
    meta: $("meta"),
    status: $("status"),
    writeStatus: $("write-status"),
    log: $("log"),
    factRadio: $("fact-radio"),
    factFirmware: $("fact-firmware"),
    factBackup: $("fact-backup"),
    support: $("support"),
  };

  let session = null;
  let link = null;
  let busy = false;

  const log = (text) => {
    const line = new Date().toISOString().slice(11, 23) + "  " + text;
    el.log.textContent += line + "\n";
    el.log.scrollTop = el.log.scrollHeight;
  };

  const status = (text, kind) => {
    el.status.textContent = text;
    el.status.className = "status" + (kind ? " " + kind : "");
  };

  const setProgress = (fraction) => {
    const pct = Math.max(0, Math.min(1, fraction)) * 100;
    el.fill.style.width = pct.toFixed(1) + "%";
    el.bar.setAttribute("aria-valuenow", String(Math.round(pct)));
  };

  const setFacts = (radio, firmware, backup) => {
    el.factRadio.textContent = radio || "--";
    el.factFirmware.textContent = firmware || "--";
    el.factBackup.textContent = backup || "--";
  };

  const refreshButtons = () => {
    const connected = !!session && !!session.radio;
    el.connect.disabled = busy;
    el.practice.disabled = busy;
    el.backup.disabled = !connected || busy;
    el.save.disabled = !session || !session.saved || busy;
    el.write.disabled = !session || !session.readyToWrite || busy;
  };

  async function start(practice) {
    if (busy) return;
    busy = true;
    refreshButtons();
    setProgress(0);
    el.writeStatus.textContent = "";
    el.writeStatus.className = "status";
    try {
      if (practice) {
        link = adapter.practiceLink();
        log("practice radio, no cable");
      } else {
        link = await SerialLink.open();
        log("port open at 115200 baud");
      }
      session = new Session(adapter, link);
      session.progress = setProgress;
      const identity = await session.identify();
      setFacts(identity.radio, identity.firmware, "--");
      log("identified " + identity.radio + " firmware " + identity.firmware);
      status("Connected to " + identity.radio + ".", "ok");

      const saved = await session.backup();
      setProgress(0);
      const ok = await session.check(saved.description, saved.parts);
      if (!ok) throw new Error("the backup check failed");
      setFacts(identity.radio, identity.firmware, "checked");
      log("backup checked: " + saved.description.parts.length + " part(s)");
      status("Backup checked. Writing is now allowed.", "ok");
    } catch (err) {
      const text = err && err.message ? err.message : String(err);
      log("error: " + text);
      status("Stopped: " + text, "bad");
      try {
        if (link) await link.close();
      } catch (closeErr) {}
      link = null;
      session = null;
      setFacts("--", "--", "--");
    } finally {
      busy = false;
      refreshButtons();
    }
  }

  async function saveBackup() {
    if (!session || !session.saved) return;
    const description = session.saved.description;
    const payload = {
      format: description.format,
      version: description.version,
      radio: description.radio,
      firmware: description.firmware,
      savedAt: description.savedAt,
      parts: description.parts.map((part) => ({
        name: part.name,
        bytes: part.bytes,
        sha256: part.sha256,
        data: base64(session.saved.parts[part.name]),
      })),
    };
    const name = "radio-backup-" + (session.radio || "radio") + "-" + description.savedAt.slice(0, 10) + ".json";
    download(name, new TextEncoder().encode(JSON.stringify(payload, null, 2)), "application/json");
    log("saved " + name);
  }

  async function writeToRadio() {
    if (!session || !session.readyToWrite) return;
    const file = el.file.files[0];
    if (!file) {
      el.writeStatus.textContent = "Choose a file first.";
      el.writeStatus.className = "status bad";
      return;
    }
    const data = new Uint8Array(await file.arrayBuffer());
    el.write.disabled = true;
    el.writeStatus.textContent = "Writing...";
    el.writeStatus.className = "status";
    try {
      const result = await session.write(data);
      if (result.ok) {
        el.writeStatus.textContent = "Written and verified.";
        el.writeStatus.className = "status ok";
        log("write verified (" + data.length + " bytes)");
      } else {
        el.writeStatus.textContent = "Failed at " + result.stage + ": " + result.error;
        el.writeStatus.className = "status bad";
        log("write failed at " + result.stage + ": " + result.error);
      }
    } catch (err) {
      const text = err && err.message ? err.message : String(err);
      el.writeStatus.textContent = "Failed: " + text;
      el.writeStatus.className = "status bad";
      log("write refused: " + text);
    } finally {
      refreshButtons();
    }
  }

  el.connect.addEventListener("click", () => start(false));
  el.practice.addEventListener("click", () => start(true));
  // The button takes the same path as Connect, so a backup always identifies the
  // radio and checks the result, never a read on its own.
  el.backup.addEventListener("click", () => start(false));
  el.save.addEventListener("click", saveBackup);
  el.write.addEventListener("click", writeToRadio);
  refreshButtons();
  return { start, saveBackup, writeToRadio };
}

function base64(bytes) {
  let binary = "";
  for (let i = 0; i < bytes.length; i++) binary += String.fromCharCode(bytes[i]);
  return btoa(binary);
}

function download(name, data, type) {
  const url = URL.createObjectURL(new Blob([data], { type }));
  const anchor = document.createElement("a");
  anchor.href = url;
  anchor.download = name;
  document.body.appendChild(anchor);
  anchor.click();
  anchor.remove();
  setTimeout(() => URL.revokeObjectURL(url), 5000);
}

if (typeof document !== "undefined" && document.getElementById("connect")) {
  boot(new PracticeAdapter());
}

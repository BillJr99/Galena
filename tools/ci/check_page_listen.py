#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check that the Listen control of tools/wavex_page.html binds its response to the session that asked.

`listen()` starts a fetch and Stop closes the AudioContext but cannot cancel an in-flight fetch: the response handler
assigns the global reader and starts pulling, so bytes from a stream the user stopped are scheduled into whichever
AudioContext is current then (including a new session).

This does not parse the source for key words: it runs the page's own `listen`/`pull` in Node with a fake AudioContext
and a fetch whose response lands after a Stop, and requires that no reader is installed and nothing is played.

needs node (`apt-get install nodejs`); prints SKIP and exits 0 when node is absent.
"""
import argparse
import os
import shutil
import subprocess
import sys
import tempfile

PAGE = "tools/wavex_page.html"

HARNESS = r"""
// Runs the page's own listen/pull/play with stubs. Prints one line: installed=<0|1> played=<n>
const fs = require('fs');
const html = fs.readFileSync(process.argv[2], 'utf8');
const start = html.indexOf('var ac=null,gain=null,rd=null');
const end = html.indexOf('// ---- POCSAG');
if (start < 0 || end < start) { console.log('the Listen block was not found: update the markers in this check'); process.exit(1); }
const block = html.slice(start, end);

const listeners = [];
function makeEl() {
  return { innerHTML: '', className: '', textContent: '', style: {}, children: [],
           appendChild(c) { this.children.push(c); }, addEventListener() {} };
}
const els = {};
const document = { getElementById(id) { return els[id] || (els[id] = makeEl()); },
                   querySelectorAll() { return []; } };

let scheduled = 0;
class FakeParam { constructor() { this.value = 0; } }
class FakeNode {
  constructor() { this.gain = new FakeParam(); this.buffer = null; }
  connect() {} start(t) { scheduled++; }
}
class FakeAudioContext {
  constructor() { this.currentTime = 0; this.destination = {}; }
  createGain() { return new FakeNode(); }
  createBuffer(ch, n) { return { getChannelData() { return new Float32Array(n); } }; }
  createBufferSource() { return new FakeNode(); }
  close() {}
}

// The first /api/audio response resolves immediately (the session we stop); the second arrives late.
let calls = 0;
function fetch(url) {
  calls++;
  return new Promise((resolve, reject) => {
    if (calls === 1) {
      resolve({ body: { getReader: () => ({ read: () => Promise.resolve({ done: true }) }) } });
    } else {
      setTimeout(() => resolve({ body: { getReader: () => ({ read: () => Promise.resolve({ done: true }) }) } }), 30);
    }
  });
}

const $ = (id) => document.getElementById(id);
const setVol = () => {};
const badge = () => {};
const sandbox = { document, window: {}, Uint8Array, DataView, setTimeout, clearTimeout, Date, console,
                  fetch, performance: { now: () => 0 }, $, setVol, badge };
sandbox.window.AudioContext = FakeAudioContext;
sandbox.window.webkitAudioContext = FakeAudioContext;

const factory = new Function('document', 'window', 'Uint8Array', 'DataView', 'setTimeout', 'Date',
                             'fetch', 'performance', '$', 'setVol', 'badge',
                             `${block}; return { listen, pull, play, state: () => ({ rd, ac, session: typeof listen_session === 'undefined' ? -1 : listen_session }) };`);
const api = factory(sandbox.document, sandbox.window, sandbox.Uint8Array, sandbox.DataView,
                    sandbox.setTimeout, sandbox.Date, sandbox.fetch, sandbox.performance,
                    sandbox.$, sandbox.setVol, sandbox.badge);

api.listen();
api.listen();            // the user stops and starts again: the first session's late response must be dropped
setTimeout(() => {
  const s = api.state();
  console.log(`installed=${s.rd ? 1 : 0} played=${scheduled}`);
}, 150);
"""


def _run(page_text: str, root: str) -> tuple[int, str]:
    with tempfile.TemporaryDirectory() as td:
        hp = os.path.join(td, "h.js")
        with open(hp, "w", encoding="utf-8") as f:
            f.write(HARNESS)
        cp = os.path.join(td, "wavex_page.html")
        with open(cp, "w", encoding="utf-8") as f:
            f.write(page_text)
        try:
            r = subprocess.run(["node", hp, cp], capture_output=True, text=True, timeout=30)
        except FileNotFoundError:
            return None, ""
        return r.returncode, r.stdout + r.stderr


def check(page_text: str, root: str) -> list[str]:
    node = shutil.which("node")
    if not node:
        print(f"SKIP: node is not installed; {PAGE}'s Listen control was not executed")
        return []
    rc, out = _run(page_text, root)
    if rc != 0:
        return [f"{PAGE}: running its Listen control failed ({out.strip()})"]
    line = next((l for l in out.splitlines() if l.startswith("installed=")), None)
    if line is None:
        return [f"{PAGE}: running its Listen control printed no result ({out.strip()})"]
    installed = int(line.split()[0].split("=")[1])
    played = int(line.split()[1].split("=")[1])
    errors = []
    if installed:
        errors.append(f"{PAGE}: a /api/audio response from a stopped session still installs its reader")
    if played:
        errors.append(f"{PAGE}: audio from a stopped session was scheduled into the current one")
    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", default=".", help="repository root")
    args = parser.parse_args()
    path = os.path.join(args.root, PAGE)
    try:
        page = open(path, encoding="utf-8").read()
    except OSError as e:
        print(f"FAIL: {path}: could not be read ({type(e).__name__})", file=sys.stderr)
        return 1
    errors = check(page, args.root)
    for e in errors:
        print(f"FAIL: {e}", file=sys.stderr)
    if errors:
        return 1
    print(f"OK: {PAGE}'s Listen control drops a response from a stopped session")
    return 0


if __name__ == "__main__":
    sys.exit(main())

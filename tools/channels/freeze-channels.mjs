// SPDX-License-Identifier: MIT
// Freeze the shared channel rules into test vectors the Android companion reads, so the phone's copy of the rules
// is checked against the one implementation rather than trusted. Each case names its inputs and its answer, and
// this script computes the answer from shared/channels/channels.mjs. Run with --check in CI: a difference between
// the module and the frozen file fails, which means one side changed and the other must catch up.
//
//   node tools/channels/freeze-channels.mjs           write the vectors
//   node tools/channels/freeze-channels.mjs --check   fail when they differ
import { readFileSync, writeFileSync } from "node:fs";
import {
  FORMAT, VERSION, MODES, POWER, LIMITS, US_2M_70CM, hertz, tenths, check, parse, serialize,
  txAllowed, lockTx, fromChirpCsv, toChirpCsv,
} from "../../shared/channels/channels.mjs";

const outPath = new URL("../../companion/app/src/test/resources/channels/vectors.json", import.meta.url);
const fixture = readFileSync(new URL("../../shared/channels/fixtures/chirp.csv", import.meta.url), "utf8");

const cases = [];

/// One named case: `args` are the call's arguments, and the answer is the value it returns or the message it throws.
function answered(name, kind, args, run) {
  let out;
  try {
    out = { ok: run(...args.map((a) => (typeof a === "string" && a.startsWith("\u0000json:")) ? JSON.parse(a.slice(6)) : a)) };
  } catch (e) {
    out = { err: String(e.message) };
  }
  cases.push({ name, kind, args, ...out });
}

/// A file or other structured argument travels as JSON text, so a string that is itself JSON is never mistaken for
/// one. Only values that must be objects or arrays need the marker.
const j = (v) => "\u0000json:" + JSON.stringify(v);

const chan = (over) => ({
  id: "c1", name: "Made Up A", rxHz: 146940000, txHz: 146340000, mode: "NFM",
  rxTone: null, txTone: null, power: "high", scan: true, squelch: 1, digital: null, extra: null, ...over,
});
const file = (over) => ({ format: FORMAT, version: VERSION, zones: [], channels: [chan()], ...over });

// ---- whole hertz and tenths, without floating point ----------------------
for (const [name, text] of [
  ["whole", "146"],
  ["six-decimals", "146.520000"],
  ["short-decimals", "146.52"],
  ["zero", "0"],
  ["leading-zeros", "000146.520000"],
  ["seventh-digit-significant", "146.1234567"],
  ["seventh-digit-zero", "146.1234560"],
  ["text", "abc"],
  ["empty", ""],
  ["negative", "-5"],
]) answered(`hertz-${name}`, "hertz", [text], hertz);

for (const [name, text] of [
  ["one-decimal", "123.0"],
  ["half", "88.5"],
  ["whole", "123"],
  ["hundredth-significant", "123.05"],
  ["hundredth-zero", "123.00"],
  ["empty", ""],
  ["zero", "0"],
]) answered(`tenths-${name}`, "tenths", [text], tenths);

// ---- reading and writing the shared file ---------------------------------
const good = file({ zones: [{ name: "Home", members: ["c1"] }] });
answered("parse-good", "parse", [j(good)], (f) => serialize(parse(serialize(f))));
answered("parse-not-json", "parse", ["not json"], (t) => serialize(parse(t)));
answered("parse-null", "parse", ["null"], (t) => serialize(parse(t)));
answered("parse-no-channels", "parse", [JSON.stringify({ format: FORMAT, version: VERSION })], (t) => serialize(parse(t)));
answered("parse-bad-format", "parse", [j(file({ format: "other" }))], (f) => serialize(parse(serialize(f))));
answered("parse-bad-version", "parse", [j(file({ version: 2 }))], (f) => serialize(parse(serialize(f))));
answered("parse-duplicate-id", "parse", [j(file({ channels: [chan(), chan()] }))], (f) => serialize(parse(serialize(f))));
answered("parse-missing-name", "parse", [j(file({ channels: [chan({ name: "" })] }))], (f) => serialize(parse(serialize(f))));
answered("parse-float-hz", "parse", [j(file({ channels: [chan({ rxHz: 146.5 })] }))], (f) => serialize(parse(serialize(f))));
answered("parse-unknown-zone-member", "parse", [j(file({ zones: [{ name: "Z", members: ["nope"] }] }))], (f) => serialize(parse(serialize(f))));
answered("parse-bad-tone", "parse", [j(file({ channels: [chan({ rxTone: { type: "dcs", code: "999" } })] }))], (f) => serialize(parse(serialize(f))));
answered("parse-digital-group", "parse", [j(file({ zones: [{ name: "Home", members: ["c1"] }], channels: [chan({ mode: "DMR", digital: { colorCode: 1, slot: 1, talkGroup: 1, group: true } })] }))], (f) => serialize(parse(serialize(f))));
answered("parse-dpmr", "parse", [j(file({ channels: [chan({ mode: "dPMR", txHz: null })] }))], (f) => serialize(parse(serialize(f))));
answered("check-dpmr-missing-tx", "check", [j(file({ channels: [chan({ mode: "dPMR", txHz: undefined })] })), j(LIMITS)], (f, l) => check(f, l));
answered("check-dpmr-tx", "check", [j(file({ channels: [chan({ mode: "dPMR" })] })), j(LIMITS)], (f, l) => check(f, l));

// ---- check ---------------------------------------------------------------
{
  const bad = file({
    channels: [chan(), chan({ id: "c2", name: "", rxHz: 0, mode: "XX", power: "max", scan: "yes" })],
    zones: [{ name: "Z", members: ["c1", "gone"] }],
  });
  answered("check-problems", "check", [j(bad), j(LIMITS)], (f, l) => check(f, l));
}
{
  const f = file({ channels: [chan({ name: "A very long channel name" }), chan({ id: "c2", mode: "P25" })] });
  answered("check-limits", "check", [j(f), j({ maxName: 10, maxChannels: 1, maxZones: 0, modes: ["FM"], bands: [] })], (x, l) => check(x, l));
}
// A fixed-width name field holds bytes, not characters: this name is 14 characters and 16 UTF-8 bytes.
{
  const bytes = { maxName: 20, maxNameBytes: 14, maxChannels: 2000, maxZones: 256, modes: null, bands: [] };
  answered("check-name-bytes-over", "check", [j(file({ channels: [chan({ name: "Café Zürich 12" })] })), j(bytes)], (x, l) => check(x, l));
  answered("check-name-bytes-edge", "check", [j(file({ channels: [chan({ name: "Café Zürich1" })] })), j(bytes)], (x, l) => check(x, l));
}

for (const field of ["channels", "zones"]) {
  answered(`check-malformed-${field}`, "check", [j(file({ [field]: "nope" })), j(LIMITS)], (f, l) => check(f, l));
}

// ---- transmit bands ------------------------------------------------------
for (const [name, hz, bands] of [
  ["inside-2m", 146520000, US_2M_70CM],
  ["edge-144", 144000000, US_2M_70CM],
  ["edge-148", 148000000, US_2M_70CM],
  ["inside-70cm", 430000000, US_2M_70CM],
  ["edge-420", 420000000, US_2M_70CM],
  ["edge-450", 450000000, US_2M_70CM],
  ["outside", 150000000, US_2M_70CM],
  ["empty-bands", 146520000, []],
]) answered(`tx-${name}`, "txAllowed", [hz, j(bands)], (h, b) => txAllowed(h, b));

{
  const f = file({ channels: [chan({ id: "in", txHz: 146340000 }), chan({ id: "out", txHz: 150000000 }), chan({ id: "rx", txHz: null })] });
  answered("lockTx", "lockTx", [j(f), j(US_2M_70CM)], (x, b) => {
    const before = serialize(x);
    const messages = lockTx(x, b);
    return { messages, after: JSON.parse(serialize(x)), before: JSON.parse(before) };
  });
}

// ---- CHIRP CSV in --------------------------------------------------------
// Rows are built by column name under CHIRP's own header, so a case cannot drift out of step with the columns.
const CHIRP = ["Location", "Name", "Frequency", "Duplex", "Offset", "Tone", "rToneFreq", "cToneFreq",
  "DtcsCode", "DtcsPolarity", "RxDtcsCode", "CrossMode", "Mode", "TStep", "Skip", "Power",
  "Comment", "URCALL", "RPT1CALL", "RPT2CALL", "DVCODE"];
const cell = (v) => (/[",\n]/.test(v) ? `"${v.replace(/"/g, '""')}"` : v);
const csv = (rows) => [CHIRP.join(","), ...rows.map((r) => CHIRP.map((c) => cell(r[c] ?? "")).join(","))].join("\r\n");
const row = (o) => csv([o]);
const at = (o) => ({ Location: "1", Frequency: "146.520000", Mode: "FM", Power: "50W", ...o });

answered("chirp-simplex", "chirpFrom", [row(at({ Name: "Simplex" }))], fromChirpCsv);
answered("chirp-plus", "chirpFrom", [row(at({ Name: "Plus", Duplex: "+", Offset: "0.600000" }))], fromChirpCsv);
answered("chirp-minus", "chirpFrom", [row(at({ Name: "Minus", Frequency: "147.000000", Duplex: "-", Offset: "0.600000" }))], fromChirpCsv);
answered("chirp-split", "chirpFrom", [row(at({ Name: "Split", Duplex: "split", Offset: "445.000000" }))], fromChirpCsv);
answered("chirp-off", "chirpFrom", [row(at({ Name: "Off", Duplex: "off" }))], fromChirpCsv);
answered("chirp-tone", "chirpFrom", [row(at({ Name: "Tone", Tone: "Tone", rToneFreq: "123.0" }))], fromChirpCsv);
answered("chirp-tsql", "chirpFrom", [row(at({ Name: "Tsql", Tone: "TSQL", cToneFreq: "123.0" }))], fromChirpCsv);
answered("chirp-dtcs", "chirpFrom", [row(at({ Name: "Dtcs", Tone: "DTCS", DtcsCode: "047", DtcsPolarity: "NN" }))], fromChirpCsv);
answered("chirp-cross-tones", "chirpFrom", [row(at({ Name: "Cross", Tone: "Cross", CrossMode: "Tone->Tone", rToneFreq: "123.0", cToneFreq: "100.0" }))], fromChirpCsv);
answered("chirp-cross-dtcs", "chirpFrom", [row(at({ Name: "CrossD", Tone: "Cross", CrossMode: "DTCS->DTCS", DtcsCode: "047", RxDtcsCode: "023", DtcsPolarity: "NN" }))], fromChirpCsv);
answered("chirp-cross-mode", "chirpFrom", [row(at({ Name: "CrossM", Tone: "Cross", CrossMode: "Tone->", rToneFreq: "123.0" }))], fromChirpCsv);
answered("chirp-nxdn4800", "chirpFrom", [row(at({ Name: "Nxdn", Mode: "NXDN4800" }))], fromChirpCsv);
answered("chirp-quoted-comma", "chirpFrom", [row(at({ Name: "Name, with comma" }))], fromChirpCsv);
answered("chirp-bom-crlf", "chirpFrom", ["﻿" + row(at({ Name: "Bom" }))], fromChirpCsv);
answered("chirp-fixture", "chirpFrom", [fixture], fromChirpCsv);
answered("chirp-bad-duplex", "chirpFrom", [row(at({ Name: "Bad", Duplex: "??" }))], fromChirpCsv);
answered("chirp-split-blank-offset", "chirpFrom", [row(at({ Name: "Bad", Duplex: "split", Offset: "" }))], fromChirpCsv);
answered("chirp-dn-refused", "chirpFrom", [row(at({ Name: "Dn", Mode: "DN" }))], fromChirpCsv);
answered("chirp-bad-mode", "chirpFrom", [row(at({ Name: "Bad", Mode: "ZZ" }))], fromChirpCsv);
answered("chirp-bad-skip", "chirpFrom", [row(at({ Name: "Bad", Skip: "X" }))], fromChirpCsv);
answered("chirp-bad-crossmode", "chirpFrom", [row(at({ Name: "Bad", Tone: "Cross", CrossMode: "Sideways", rToneFreq: "123.0" }))], fromChirpCsv);
answered("chirp-bad-frequency", "chirpFrom", [row(at({ Name: "Bad", Frequency: "abc" }))], fromChirpCsv);

// ---- CHIRP CSV out -------------------------------------------------------
answered("chirp-write-simplex", "chirpTo", [j(file({ channels: [chan()] }))], toChirpCsv);
answered("chirp-write-receive-only", "chirpTo", [j(file({ channels: [chan({ txHz: null })] }))], toChirpCsv);
answered("chirp-write-split", "chirpTo", [j(file({ channels: [chan({ txHz: 445000000 })] }))], toChirpCsv);
answered("chirp-write-tsql", "chirpTo", [j(file({ channels: [chan({ rxTone: { type: "ctcss", tenthsHz: 1230 }, txTone: { type: "ctcss", tenthsHz: 1230 } })] }))], toChirpCsv);
answered("chirp-write-cross", "chirpTo", [j(file({ channels: [chan({ rxTone: { type: "ctcss", tenthsHz: 1000 }, txTone: { type: "ctcss", tenthsHz: 1230 } })] }))], toChirpCsv);
answered("chirp-write-dtcs", "chirpTo", [j(file({ channels: [chan({ rxTone: { type: "dcs", code: "023", inverted: true }, txTone: { type: "dcs", code: "047", inverted: false } })] }))], toChirpCsv);
answered("chirp-write-nxdn", "chirpTo", [j(file({ channels: [chan({ mode: "NXDN48" }), chan({ id: "c2", mode: "NXDN96" })] }))], toChirpCsv);
answered("chirp-write-chirppower", "chirpTo", [j(file({ channels: [chan({ power: "radio", extra: { chirpPower: "5.0W" } })] }))], toChirpCsv);

const text = JSON.stringify({ format: "galena-channel-vectors", version: 1, cases }, null, 2) + "\n";

/// Names the drifted cases rather than dumping node's whole-file diff, so one changed case is findable
/// in a file of over a thousand lines.
function describeDrift(have, want) {
  let mine;
  try { mine = JSON.parse(have); } catch { mine = null; }
  if (!mine || !Array.isArray(mine.cases)) {
    return "channel vectors file is not a case list; run: node tools/channels/freeze-channels.mjs";
  }
  const wanted = JSON.parse(want).cases;
  const haveByName = new Map(mine.cases.map((c) => [c.name, c]));
  const wantNames = new Set(wanted.map((c) => c.name));
  const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);
  const changed = [], missing = [], extra = [];
  for (const c of wanted) {
    if (!haveByName.has(c.name)) missing.push(c.name);
    else if (!same(haveByName.get(c.name), c)) changed.push(c.name);
  }
  for (const c of mine.cases) if (!wantNames.has(c.name)) extra.push(c.name);
  const counts = [
    changed.length && `${changed.length} changed`,
    missing.length && `${missing.length} missing`,
    extra.length && `${extra.length} extra`,
  ].filter(Boolean).join(", ") || "same cases";
  const detail = [...changed, ...missing, ...extra].slice(0, 5).join(", ") || "formatting only";
  return `channel vectors differ from shared/channels/channels.mjs (${counts}): ${detail};` +
    " run: node tools/channels/freeze-channels.mjs";
}

if (process.argv.includes("--check")) {
  const have = readFileSync(outPath, "utf8");
  if (have !== text) {
    console.error(describeDrift(have, text));
    process.exit(1);
  }
  console.log(`[freeze-channels] ${cases.length} vectors match`);
} else {
  writeFileSync(outPath, text);
  console.log(`[freeze-channels] wrote ${cases.length} vectors to ${outPath.pathname}`);
}

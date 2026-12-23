// SPDX-License-Identifier: MIT
// The shared channel file's tests. Plain Node, no packages, no network, no page.
// Every channel name here is invented.

import test from "node:test";
import assert from "node:assert/strict";
import {
  parse,
  serialize,
  check,
  fromChirpCsv,
  toChirpCsv,
  txAllowed,
  lockTx,
  US_2M_70CM,
  MODES,
  LIMITS,
} from "./channels.mjs";

const CH = (over = {}) => ({
  id: "c1",
  name: "Made Up",
  rxHz: 146_940_000,
  txHz: 146_340_000,
  mode: "NFM",
  rxTone: null,
  txTone: null,
  power: "high",
  scan: true,
  squelch: 1,
  digital: null,
  extra: null,
  ...over,
});

const file = (channels, zones = []) => ({
  format: "radio-channels",
  version: 1,
  zones,
  channels,
});

const GALENA = { maxName: 32, maxChannels: 512, maxZones: 64, modes: null, bands: US_2M_70CM };

test("parse then serialize gives the same data", () => {
  const f = file(
    [
      CH(),
      CH({ id: "c2", name: "Comma, Name", rxHz: 146_520_000, txHz: null, mode: "FM", extra: { galena: { note: "kept" } } }),
    ],
    [{ name: "Home", members: ["c1", "c2"] }]
  );
  const text = serialize(f);
  assert.deepEqual(parse(text), f);
});

test("extra is kept exactly as read", () => {
  const f = file([CH({ extra: { galena: { note: "a" }, lodestone: { chip: 1 } } })]);
  const back = parse(serialize(f));
  assert.deepEqual(back.channels[0].extra, { galena: { note: "a" }, lodestone: { chip: 1 } });
});

test("an unknown version is an error naming the file", () => {
  assert.throws(() => parse(serialize({ ...file([]), version: 2 })), /version/);
  assert.throws(() => parse("{ not json"), /JSON|parse/);
});

test("a duplicate id is an error with the channel named", () => {
  const problems = check(file([CH(), CH({ name: "Second" })]), GALENA);
  assert.equal(problems.length, 1);
  assert.equal(problems[0].channel, "c1");
  assert.equal(problems[0].field, "id");
});

test("a zone member that does not exist is an error", () => {
  const problems = check(file([CH()], [{ name: "Home", members: ["c1", "nope"] }]), GALENA);
  assert.equal(problems.length, 1);
  assert.equal(problems[0].field, "member");
  assert.match(problems[0].message, /nope/);
});

test("a frequency that is not a whole hertz is an error", () => {
  assert.equal(check(file([CH({ rxHz: 146_940_000.5 })]), GALENA)[0].field, "rxHz");
  assert.equal(check(file([CH({ txHz: 146_340_000.5 })]), GALENA)[0].field, "txHz");
  assert.equal(check(file([CH({ txHz: null })]), GALENA).length, 0, "null is receive only");
});

test("the limits a radio supplies are enforced", () => {
  const short = { ...GALENA, maxName: 4 };
  assert.equal(check(file([CH({ name: "Too Long" })]), short)[0].field, "name");
  const narrow = { ...GALENA, modes: ["FM"] };
  assert.equal(check(file([CH({ mode: "DMR" })]), narrow)[0].field, "mode");
  const few = { ...GALENA, maxChannels: 1 };
  assert.equal(check(file([CH(), CH({ id: "c2" })]), few)[0].field, "channels");
});

test("the band edges are included and one hertz outside is refused", () => {
  for (const hz of [144_000_000, 148_000_000, 420_000_000, 450_000_000]) {
    assert.equal(txAllowed(hz, US_2M_70CM), true, `${hz} allowed`);
  }
  for (const hz of [143_999_999, 148_000_001, 419_999_999, 450_000_001]) {
    assert.equal(txAllowed(hz, US_2M_70CM), false, `${hz} refused`);
  }
  assert.equal(txAllowed(146_520_000, []), false, "an empty band list allows nothing");
  assert.equal(txAllowed(146_520_000, null), false, "a missing band list allows nothing");
});

test("lockTx nulls every other channel and reports each", () => {
  const f = file([CH(), CH({ id: "c2", txHz: 460_000_000 })], [{ name: "Home", members: ["c1", "c2"] }]);
  const messages = lockTx(f, [{ lowHz: 144_000_000, highHz: 148_000_000 }]);
  assert.equal(messages.length, 1);
  assert.equal(messages[0].channel, "c2");
  assert.equal(f.channels[1].txHz, null, "the out-of-band channel is receive only");
  assert.equal(f.channels[0].txHz, 146_340_000, "the in-band channel keeps its transmit");
});

test("CHIRP CSV out and in agree", () => {
  const f = file([
    CH({ name: "Made Up", rxHz: 145_612_500, txHz: 145_012_500, mode: "NFM", txTone: { type: "ctcss", tenthsHz: 1230 } }),
    CH({ id: "c2", name: "Second", rxHz: 438_200_000, txHz: 430_600_000, mode: "FM", rxTone: { type: "ctcss", tenthsHz: 885 }, txTone: { type: "ctcss", tenthsHz: 885 } }),
    CH({ id: "c3", name: "Third", rxHz: 145_712_500, txHz: 145_112_500, mode: "FM", txTone: { type: "dcs", code: "047", inverted: false }, rxTone: { type: "dcs", code: "047", inverted: true } }),
  ]);
  const csv = toChirpCsv(f);
  const back = fromChirpCsv(csv);
  assert.deepEqual(back.channels, f.channels);
});

test("CSV reads quoted commas, Windows line ends and a byte order mark", () => {
  const csv =
    "\uFEFFLocation,Name,Frequency,Duplex,Offset,Tone,rToneFreq,cToneFreq,DtcsCode,DtcsPolarity,Mode\r\n" +
    '0,"Made, Up",146.940000,-,0.600000,Tone,100.0,88.5,023,NN,FM\r\n';
  const f = fromChirpCsv(csv);
  assert.equal(f.channels[0].name, "Made, Up");
  assert.equal(f.channels[0].rxHz, 146_940_000);
});

test("CSV reads Duplex off, split, + and -", () => {
  const head = "Location,Name,Frequency,Duplex,Offset,Tone,rToneFreq,cToneFreq,DtcsCode,DtcsPolarity,Mode\r\n";
  const rows = [
    ["0", "Off", "146.520000", "off", "0.000000", "", "88.5", "88.5", "023", "NN", "FM"],
    ["1", "Minus", "146.940000", "-", "0.600000", "", "88.5", "88.5", "023", "NN", "FM"],
    ["2", "Plus", "145.250000", "+", "0.600000", "", "88.5", "88.5", "023", "NN", "FM"],
    ["3", "Split", "146.520000", "", "5.000000", "", "88.5", "88.5", "023", "NN", "FM"],
  ];
  const f = fromChirpCsv(head + rows.map((r) => r.join(",")).join("\r\n"));
  assert.equal(f.channels[0].txHz, 146_520_000, "Duplex off: transmit on the receive");
  assert.equal(f.channels[1].txHz, 146_340_000, "-: receive minus the offset");
  assert.equal(f.channels[2].txHz, 145_850_000, "+: receive plus the offset");
  assert.equal(f.channels[3].txHz, 151_520_000, "blank: the Offset is the transmit");
});

test("CSV reads Tone, TSQL and DTCS", () => {
  const head = "Location,Name,Frequency,Duplex,Offset,Tone,rToneFreq,cToneFreq,DtcsCode,DtcsPolarity,Mode\r\n";
  const rows = [
    ["0", "Tone", "146.940000", "-", "0.600000", "Tone", "123.0", "88.5", "023", "NN", "FM"],
    ["1", "TSQL", "438.200000", "-", "7.600000", "TSQL", "77.0", "88.5", "023", "NN", "FM"],
    ["2", "DTCS", "145.712500", "-", "0.600000", "DTCS", "88.5", "88.5", "047", "NR", "FM"],
  ];
  const f = fromChirpCsv(head + rows.map((r) => r.join(",")).join("\r\n"));
  assert.deepEqual(f.channels[0].txTone, { type: "ctcss", tenthsHz: 1230 });
  assert.deepEqual(f.channels[1].txTone, { type: "ctcss", tenthsHz: 770 });
  assert.deepEqual(f.channels[1].rxTone, { type: "ctcss", tenthsHz: 770 }, "TSQL tones both ways");
  assert.deepEqual(f.channels[2].txTone, { type: "dcs", code: "047", inverted: false });
  assert.deepEqual(f.channels[2].rxTone, { type: "dcs", code: "047", inverted: true }, "NR inverts the receive");
});

test("CSV modes map to the file's modes", () => {
  const head = "Location,Name,Frequency,Duplex,Offset,Tone,rToneFreq,cToneFreq,DtcsCode,DtcsPolarity,Mode\r\n";
  const rows = ["0", "FM", "146.520000", "", "0.000000", "", "88.5", "88.5", "023", "NN", "FM"];
  assert.equal(fromChirpCsv(head + rows.join(",")).channels[0].mode, "FM");
  for (const [chirp, want] of [["NFM", "NFM"], ["AM", "AM"], ["USB", "USB"], ["LSB", "LSB"], ["CW", "CW"], ["DMR", "DMR"], ["P25", "P25"], ["YSF", "YSF"], ["M17", "M17"], ["DSTAR", "DSTAR"], ["DN", "DMR"]]) {
    const row = ["0", "X", "146.520000", "", "0.000000", "", "88.5", "88.5", "023", "NN", chirp];
    assert.equal(fromChirpCsv(head + row.join(",")).channels[0].mode, want, chirp);
  }
});

test("a frequency string becomes whole hertz, not a float", () => {
  const head = "Location,Name,Frequency,Duplex,Offset,Tone,rToneFreq,cToneFreq,DtcsCode,DtcsPolarity,Mode\r\n";
  const row = ["0", "X", "146.520000", "-", "0.600000", "", "88.5", "88.5", "023", "NN", "FM"];
  const f = fromChirpCsv(head + row.join(","));
  assert.equal(f.channels[0].rxHz, 146_520_000);
  assert.equal(f.channels[0].txHz, 145_920_000);
  assert.ok(Number.isInteger(f.channels[0].rxHz));
});

test("the fixture file reads and checks", async () => {
  const { readFileSync } = await import("node:fs");
  const csv = readFileSync(new URL("./fixtures/chirp.csv", import.meta.url), "utf8");
  const f = fromChirpCsv(csv);
  assert.equal(f.channels.length, 5);
  assert.equal(check(f, { ...GALENA, modes: null }).length, 0);
  assert.equal(f.channels[4].txHz, 149_200_000, "the split row's transmit is the receive plus the offset");
});

test("the default limits are exported", () => {
  assert.equal(LIMITS.format, "radio-channels");
  assert.equal(LIMITS.version, 1);
  assert.ok(LIMITS.modes.includes("M17"));
  assert.deepEqual(LIMITS.modes, MODES);
});

// SPDX-License-Identifier: GPL-3.0-or-later
// Receive-only imports must reject unresolved tags on required values.

import test from "node:test";
import assert from "node:assert/strict";
import { parse, resolve, YamlError, Tag } from "./qdmr-yaml.mjs";
import { previewQdmr } from "./qdmr.mjs";

const doc = (s) => parse(s);
const qdmr = (channels, zones) => "channels:\n" + channels + (zones === undefined ? "" : "\nzones:\n" + zones) + "\n";

// ---- valid input ----

test("block maps, nested lists and a block scalar parse", () => {
  const v = doc("channels:\n  - fm:\n      id: a\n      name: Local\n      rxFrequency: 146.52 MHz\nzones:\n  - name: Nearby\n    A:\n      - a\n");
  assert.equal(v.channels.length, 1);
  assert.equal(v.channels[0].fm.id, "a");
  assert.equal(v.channels[0].fm.name, "Local");
  assert.equal(v.channels[0].fm.rxFrequency, "146.52 MHz");
  assert.equal(v.zones.length, 1);
  assert.equal(v.zones[0].name, "Nearby");
  assert.deepEqual(v.zones[0].A, ["a"]);
  assert.equal(Object.getPrototypeOf(v), null, "block maps are null-prototype");
  assert.equal(Object.getPrototypeOf(v.channels[0].fm), null, "nested block maps are null-prototype");
});

test("flow maps and flow lists parse", () => {
  const v = doc("{channels: [{fm: {id: a, name: Local, rxFrequency: 146.52 MHz}}], zones: [{name: Nearby, A: [a]}]}");
  assert.equal(v.channels[0].fm.id, "a");
  assert.equal(v.zones[0].name, "Nearby");
  assert.deepEqual(v.zones[0].A, ["a"]);
});

test("quoted scalars, comments and document markers parse", () => {
  const v = doc("---\n# a comment\na: \"x: y\"   # trailing\nb: 'it''s'\nc: plain#hash\nd: 'has # hash'\n...\n");
  assert.equal(v.a, "x: y");
  assert.equal(v.b, "it's");
  assert.equal(v.c, "plain#hash");
  assert.equal(v.d, "has # hash");
});

test("literal and folded block scalars keep their text", () => {
  const lit = doc("a: |\n  one\n  two\n");
  assert.equal(lit.a, "one\ntwo\n");
  const folded = doc("a: >\n  one\n  two\n");
  assert.equal(folded.a, "one two\n");
  const strip = doc("a: |-\n  one\n  two\n");
  assert.equal(strip.a, "one\ntwo");
});

// Chomping: `+` keeps every trailing line break the block carried, `-` drops them all, and the default
// (clip) keeps exactly one. A block that stops at the next key still carries its last line's break.
test("keep chomping holds every trailing line break", () => {
  assert.equal(doc("a: |+\n  one\n\n").a, "one\n\n");
  assert.equal(doc("a: |+\n  one\n\nb: 2\n").a, "one\n\n");
  assert.equal(doc("a: >+\n  one\n  two\n\n").a, "one two\n\n");
  assert.equal(doc("a: |\n  one\n\nb: 2\n").a, "one\n");
  assert.equal(doc("a: |-\n  one\n\nb: 2\n").a, "one");
  assert.equal(doc("a: |+\nb: 2\n").a, "");
});

// A folded blank line is one line break, not a break for the blank line and another for the line after it.
test("a folded blank line is one break", () => {
  assert.equal(doc("a: >\n  one\n\n  two\n").a, "one\ntwo\n");
  assert.equal(doc("a: >\n  one\n\n\n  two\n").a, "one\n\ntwo\n");
  assert.equal(doc("a: >\n\n  one\n").a, "\none\n");
});

test("a local tag parses to a Tag", () => {
  const v = doc("a: !default \"Local\"\n");
  assert.ok(v.a instanceof Tag);
  assert.equal(v.a.tag, "!default");
  assert.equal(v.a.value, "Local");
});

test("CRLF, a BOM and an empty document", () => {
  const crlf = doc("\ufeffa: 1\r\nb: 2\r\n");
  assert.equal(crlf.a, 1);
  assert.equal(crlf.b, 2);
  assert.equal(doc(""), null);
  assert.equal(doc("# only a comment\n"), null);
  assert.equal(doc("---\n"), null);
});

test("plain scalars resolve to null, booleans, numbers and strings", () => {
  assert.equal(resolve(""), null);
  assert.equal(resolve("~"), null);
  assert.equal(resolve("null"), null);
  assert.equal(resolve("true"), true);
  assert.equal(resolve("False"), false);
  assert.equal(resolve("123"), 123);
  assert.equal(resolve("-5"), -5);
  assert.equal(resolve("0x1A"), 26);
  assert.equal(resolve("1.5"), 1.5);
  assert.equal(resolve("1e3"), 1000);
  assert.equal(resolve("abc"), "abc");
});

test("a nested list item map and a nested sequence parse", () => {
  const v = doc("a:\n  - b:\n      c: 1\n  - d: 2\n");
  assert.equal(v.a[0].b.c, 1);
  assert.equal(v.a[1].d, 2);
  const nested = doc("a:\n  - - x\n    - y\n");
  assert.deepEqual(nested.a[0], ["x", "y"]);
});

// ---- malformed input ----

test("a duplicate block key is refused", () => {
  assert.throws(() => doc("a: 1\na: 2\n"), YamlError);
});

test("a duplicate flow key is refused", () => {
  assert.throws(() => doc("{a: 1, a: 2}"), YamlError);
});

test("a tab in indentation is refused", () => {
  assert.throws(() => doc("\ta: 1\n"), YamlError);
});

test("an unclosed quote is refused", () => {
  assert.throws(() => doc("a: \"x\n"), YamlError);
});

test("a bad escape is refused", () => {
  assert.throws(() => doc("a: \"\\q\"\n"), YamlError);
});

test("bad indentation is refused", () => {
  assert.throws(() => doc("a:\n  b: 1\n c: 2\n"), YamlError);
});

test("trailing text after the document is refused", () => {
  assert.throws(() => doc("a\nb\n"), YamlError);
});

// ---- unsupported input ----

test("anchors and aliases are refused", () => {
  assert.throws(() => doc("a: &x 1\n"), /anchors and aliases/);
  assert.throws(() => doc("a: *x\n"), /anchors and aliases/);
});

test("complex keys are refused", () => {
  assert.throws(() => doc("? a\n"), /complex keys/);
});

test("more than one document is refused", () => {
  assert.throws(() => doc("---\na: 1\n---\nb: 2\n"), /more than one document/);
});

test("errors carry a line number", () => {
  try { doc("a: 1\na: 2\n"); assert.fail("expected a duplicate key"); }
  catch (e) { assert.ok(e instanceof YamlError); assert.equal(e.line, 2); }
});

// ---- the import ----

test("a valid block-style qdmr file imports receive-only channels and zones", () => {
  const { file, problems, omitted } = previewQdmr(qdmr(
    "  - fm:\n      id: a\n      name: Local\n      rxFrequency: 146.52 MHz\n" +
    "  - dmr:\n      id: b\n      name: Repeater\n      rxFrequency: 446.000 MHz\n",
    "  - name: Nearby\n    A:\n      - a\n      - b\n"));
  assert.deepEqual(problems, []);
  assert.deepEqual(omitted, []);
  assert.equal(file.channels.length, 2);
  assert.equal(file.channels[0].id, "a");
  assert.equal(file.channels[0].name, "Local");
  assert.equal(file.channels[0].rxHz, 146520000);
  assert.equal(file.channels[0].txHz, null, "transmit is left out");
  assert.equal(file.channels[0].mode, "FM");
  assert.equal(file.channels[1].mode, "DMR");
  assert.equal(file.channels[0].power, "radio");
  assert.equal(file.zones.length, 1);
  assert.deepEqual(file.zones[0].members, ["a", "b"]);
});

test("a zone with both A and B becomes two zones, and only A keeps the plain name", () => {
  const both = previewQdmr(qdmr("  - fm: {id: a, name: A, rxFrequency: 146.52 MHz}\n",
    "  - name: Both\n    A: [a]\n    B: [a]\n"));
  assert.deepEqual(both.file.zones.map(z => z.name), ["Both A", "Both B"]);
  const onlyA = previewQdmr(qdmr("  - fm: {id: a, name: A, rxFrequency: 146.52 MHz}\n",
    "  - name: One\n    A: [a]\n"));
  assert.deepEqual(onlyA.file.zones.map(z => z.name), ["One"]);
});

test("a missing zone member blocks the import", () => {
  const { problems } = previewQdmr(qdmr("  - fm: {id: a, name: A, rxFrequency: 146.52 MHz}\n",
    "  - name: Bad\n    A: [missing]\n"));
  assert.ok(problems.some(p => p.field === "member" && /missing/.test(p.message)), JSON.stringify(problems));
});

test("a missing id or name is a problem", () => {
  const noName = previewQdmr(qdmr("  - fm: {id: a, rxFrequency: 146.52 MHz}\n"));
  assert.ok(noName.problems.some(p => p.field === "name"), JSON.stringify(noName.problems));
  const noId = previewQdmr(qdmr("  - fm: {name: A, rxFrequency: 146.52 MHz}\n"));
  assert.ok(noId.problems.some(p => p.field === "id"), JSON.stringify(noId.problems));
});

test("omitted channel fields are reported", () => {
  const { omitted } = previewQdmr(qdmr(
    "  - fm: {id: a, name: A, rxFrequency: 146.52 MHz, txFrequency: 146.52 MHz, tone: 123.0}\n"));
  assert.ok(omitted.includes("channel.txFrequency"), omitted.join(","));
  assert.ok(omitted.includes("channel.tone"), omitted.join(","));
});

test("an invalid or missing receive frequency is refused", () => {
  assert.throws(() => previewQdmr(qdmr("  - fm: {id: a, name: A, rxFrequency: abc}\n")), /receive frequency/);
  assert.throws(() => previewQdmr(qdmr("  - fm: {id: a, name: A}\n")), /receive frequency/);
});

test("an unsupported channel type is refused", () => {
  assert.throws(() => previewQdmr(qdmr("  - satellite: {id: a, name: A, rxFrequency: 146.52 MHz}\n")),
    /Unsupported qdmr channel type/);
});

test("an empty channel list is refused", () => {
  assert.throws(() => previewQdmr("channels: []\n"), /No qdmr channels/);
});

test("a non-list zones value is refused", () => {
  assert.throws(() => previewQdmr(qdmr("  - fm: {id: a, name: A, rxFrequency: 146.52 MHz}\n", "  3\n")),
    /Invalid zones/);
});

test("a bare frequency number is MHz and a frequency is rounded to the 10 Hz step", () => {
  const bare = previewQdmr(qdmr("  - fm: {id: a, name: A, rxFrequency: 146.52}\n"));
  assert.equal(bare.file.channels[0].rxHz, 146520000);
  const rounded = previewQdmr(qdmr("  - fm: {id: a, name: A, rxFrequency: 146.520505 MHz}\n"));
  assert.equal(rounded.file.channels[0].rxHz, 146520510, "10 Hz step");
});

test("a tagged field is not unwrapped and blocks the import", () => {
  const { problems } = previewQdmr(qdmr(
    "  - fm: {id: a, name: !default \"A\", rxFrequency: 146.52 MHz}\n"));
  assert.ok(problems.some(p => p.field === "name"), JSON.stringify(problems));
});

test("a tagged channel row is refused as an unsupported type", () => {
  assert.throws(() => previewQdmr(qdmr("  - !default {id: a, name: A, rxFrequency: 146.52 MHz}\n")),
    /Unsupported qdmr channel type/);
});

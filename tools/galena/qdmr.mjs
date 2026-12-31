// SPDX-License-Identifier: GPL-3.0-or-later
// Frequency conversion adapted from Capsule+ Flasher, static/js/codeplug/qdmr.js.
// Copyright (c) 2026 The RadioFoundry Authors. MIT, see LICENSES/Capsule-Plus-MIT.txt.
import { parse } from "./qdmr-yaml.mjs";
import { FORMAT, VERSION, check } from "../../shared/channels/channels.mjs";

function frequency(value) {
  if (!["string", "number"].includes(typeof value)) return null;
  const m = /^\s*([0-9]*\.?[0-9]+)\s*(GHz|MHz|kHz|Hz)?\s*$/i.exec(String(value));
  if (!m) return null;
  const scale = { ghz: 1e9, mhz: 1e6, khz: 1e3, hz: 1 }[(m[2] || "MHz").toLowerCase()];
  const hz = Math.round(Number(m[1]) * scale / 10) * 10;
  return hz > 0 && hz < 1e10 ? hz : null;
}

// Build an independent candidate. A missing zone member must never disappear silently.
export function previewQdmr(text) {
  const doc = parse(text);
  if (!Array.isArray(doc?.channels) || !doc.channels.length) throw Error("No qdmr channels.");
  const file = { format: FORMAT, version: VERSION, channels: [], zones: [] };
  const omitted = new Set();
  function fields(record, kept, prefix) {
    for (const key of Object.keys(record)) if (!kept.includes(key)) omitted.add(prefix + key);
  }
  fields(doc, ["channels", "zones"], "");
  for (const row of doc.channels) {
    const keys = Object.keys(row ?? {});
    const type = keys[0];
    if (keys.length !== 1 || !["fm", "analog", "dmr", "digital"].includes(type)) throw Error("Unsupported qdmr channel type.");
    const c = row[type];
    fields(c, ["id", "name", "rxFrequency"], "channel.");
    const rxHz = frequency(c.rxFrequency);
    if (!rxHz) throw Error("Invalid receive frequency.");
    file.channels.push({ id: c.id, name: c.name, rxHz, txHz: null, mode: ["fm", "analog"].includes(type) ? "FM" : "DMR",
      power: "radio", rxTone: null, txTone: null });
  }
  if (doc.zones !== undefined && !Array.isArray(doc.zones)) throw Error("Invalid zones.");
  for (const z of doc.zones ?? []) {
    fields(z, ["id", "name", "A", "B"], "zone.");
    if (typeof z.name !== "string" || !z.name) throw Error("Missing zone name.");
    for (const side of ["A", "B"]) {
      if (!(side in z)) continue;
      if (!Array.isArray(z[side])) throw Error("Invalid zone members.");
      if (z[side].length) file.zones.push({ name: z.name + (z.B?.length ? " " + side : ""), members: z[side] });
    }
  }
  const problems = check(file);
  return { file, problems, omitted: [...omitted] };
}

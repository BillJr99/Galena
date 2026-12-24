// SPDX-License-Identifier: GPL-3.0-or-later
// The channel file rules, shared by the page and its Node tests.

export const MODES = ["FM", "NFM", "AM", "WFM", "USB", "LSB", "CW", "DMR", "P25", "NXDN48", "NXDN96", "YSF", "M17", "DSTAR"];
export const POWER = ["radio", "low", "mid", "high"];

/// A DCS code is three octal digits (a leading zero matters), as CHIRP writes it.
const TONE = /^[0-7]{3}$/;

export function checkChannels(file) {
  const problems = [];
  if (!file || typeof file !== "object") return [{ channel: "-", field: "file", message: "not a channel file" }];
  if (file.format !== "galena-channels") problems.push({ channel: "-", field: "format", message: "format must be galena-channels" });
  if (file.version !== 1) problems.push({ channel: "-", field: "version", message: "version must be 1" });
  const seen = new Set();
  for (const c of file.channels || []) {
    const at = c && c.id ? String(c.id) : "-";
    if (!c || typeof c !== "object") { problems.push({ channel: at, field: "channel", message: "not an object" }); continue; }
    if (typeof c.id !== "string" || !c.id) problems.push({ channel: at, field: "id", message: "id is required" });
    else if (seen.has(c.id)) problems.push({ channel: at, field: "id", message: "duplicate id " + c.id });
    else seen.add(c.id);
    if (typeof c.name !== "string" || !c.name) problems.push({ channel: at, field: "name", message: "name is required" });
    if (typeof c.rxHz !== "number" || !Number.isInteger(c.rxHz) || c.rxHz <= 0) problems.push({ channel: at, field: "rxHz", message: "rxHz must be whole hertz" });
    if (c.txHz !== null && (typeof c.txHz !== "number" || !Number.isInteger(c.txHz) || c.txHz <= 0)) problems.push({ channel: at, field: "txHz", message: "txHz must be whole hertz or null" });
    if (!MODES.includes(c.mode)) problems.push({ channel: at, field: "mode", message: "mode " + c.mode + " is not one of " + MODES.join(", ") });
    if (!POWER.includes(c.power)) problems.push({ channel: at, field: "power", message: "power must be radio, low, mid or high" });
    for (const key of ["rxTone", "txTone"]) {
      const t = c[key];
      if (t === null) continue;
      if (typeof t !== "object" || (t.type !== "ctcss" && t.type !== "dcs")) problems.push({ channel: at, field: key, message: key + " must be null or a ctcss or dcs object" });
      else if (t.type === "ctcss" && (typeof t.tenthsHz !== "number" || !Number.isInteger(t.tenthsHz))) problems.push({ channel: at, field: key, message: key + " tenthsHz must be a whole number" });
      else if (t.type === "dcs" && (typeof t.code !== "string" || !TONE.test(t.code))) problems.push({ channel: at, field: key, message: key + " code must be three octal digits" });
    }
  }
  for (const z of file.zones || []) {
    const name = z && z.name ? String(z.name) : "-";
    for (const m of z.members || []) if (!seen.has(m)) problems.push({ channel: name, field: "member", message: "zone member " + m + " is not a channel" });
  }
  return problems;
}

export function serializeChannels(file) {
  return JSON.stringify(file, null, 2) + "\n";
}

export function parseChannels(text) {
  const file = JSON.parse(text);
  const problems = checkChannels(file);
  if (problems.length) throw new Error(problems.map(p => p.channel + "." + p.field + ": " + p.message).join("\n"));
  return file;
}


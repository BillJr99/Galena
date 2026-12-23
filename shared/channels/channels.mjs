// SPDX-License-Identifier: MIT
// The shared channel file: one written format with a checked reader and writer, that a page or a tool for either
// radio reads the same way. Plain JavaScript, no packages, no network, no page, so Node can test it.
//
// The file is one self-describing object:
//   {"format":"radio-channels","version":1,
//    "zones":[{"name":..., "members":[channel ids]}],
//    "channels":[{"id","name","rxHz","txHz","mode","rxTone","txTone","power","scan","squelch","digital","extra"}]}
//
// rxHz and txHz are whole hertz; txHz null is receive only. A tone is null or {"type":"ctcss","tenthsHz"} or
// {"type":"dcs","code","inverted"}, the DCS code kept as three octal digits so a leading zero survives. `extra`
// is kept exactly as read, so each radio's own fields travel through.
//
// Nothing here rounds, shortens or drops a value silently: an unknown version, a duplicate id, a zone member that
// does not exist, or a frequency that is not a whole hertz is an error with the channel named.

export const FORMAT = "radio-channels";
export const VERSION = 1;

export const MODES = ["FM", "NFM", "AM", "WFM", "USB", "LSB", "CW", "DMR", "P25", "NXDN48", "NXDN96", "YSF", "M17", "DSTAR"];
export const POWER = ["radio", "low", "mid", "high"];

/// The default limits. A radio supplies its own: name length, channel and zone counts, the modes it has and the
/// bands it may transmit on. `modes: null` means every mode; `bands: []` allows nothing.
export const LIMITS = {
  format: FORMAT,
  version: VERSION,
  maxName: 20,
  maxChannels: 2000,
  maxZones: 256,
  modes: MODES,
  bands: [],
};

/// The United States 2 m and 70 cm edges, included. An empty or missing list allows nothing.
export const US_2M_70CM = [
  { lowHz: 144_000_000, highHz: 148_000_000 },
  { lowHz: 420_000_000, highHz: 450_000_000 },
];

const TONE_TYPES = ["ctcss", "dcs"];
const DCS = /^[0-7]{3}$/;

const isObj = (v) => v !== null && typeof v === "object";
const isHz = (v) => typeof v === "number" && Number.isInteger(v) && v > 0;

/// Whole hertz from a decimal string, without floating point: "146.520000" is 146520000, never 146519999.9999.
export function hertz(text) {
  if (typeof text === "number" && Number.isInteger(text)) return text;
  const s = String(text ?? "").trim();
  if (!/^\d+(\.\d+)?$/.test(s)) return null;
  const [whole, frac = ""] = s.split(".");
  const digits = (whole + frac).replace(/^0+(?=\d)/, "");
  if (digits.length === 0) return 0;
  const scaled = BigInt(digits) * 10n ** BigInt(Math.max(0, 6 - frac.length));
  return Number(scaled);
}

/// Tenths of Hz from CHIRP's tone column, a decimal like "123.0" or "88.5". Whole numbers, not floats: 123.0 is
/// 1230, never 1229.9999.
export function tenths(text) {
  const s = String(text ?? "").trim();
  if (!/^\d+(\.\d+)?$/.test(s)) return null;
  const [whole, frac = ""] = s.split(".");
  const digits = (whole + frac).replace(/^0+(?=\d)/, "");
  if (digits.length === 0) return 0;
  return Number(BigInt(digits) * 10n ** BigInt(Math.max(0, 1 - frac.length)));
}

function tone(v) {
  if (v === null) return null;
  if (!isObj(v)) return { bad: "a tone must be null or an object" };
  if (!TONE_TYPES.includes(v.type)) return { bad: "a tone type must be ctcss or dcs" };
  if (v.type === "ctcss") {
    if (!Number.isInteger(v.tenthsHz)) return { bad: "ctcss tenthsHz must be a whole number" };
    return { type: "ctcss", tenthsHz: v.tenthsHz };
  }
  if (typeof v.code !== "string" || !DCS.test(v.code)) return { bad: "dcs code must be three octal digits" };
  return { type: "dcs", code: v.code, inverted: v.inverted === true };
}

function checkTone(c, problems) {
  for (const key of ["rxTone", "txTone"]) {
    const t = c[key];
    if (t === null) continue;
    if (!isObj(t)) {
      problems.push({ channel: c.id ?? "-", field: key, message: `${key} must be null or an object` });
      continue;
    }
    if (!TONE_TYPES.includes(t.type)) {
      problems.push({ channel: c.id ?? "-", field: key, message: `${key} type must be ctcss or dcs` });
      continue;
    }
    if (t.type === "ctcss" && !Number.isInteger(t.tenthsHz)) {
      problems.push({ channel: c.id ?? "-", field: key, message: `${key} tenthsHz must be a whole number` });
    }
    if (t.type === "dcs" && (typeof t.code !== "string" || !DCS.test(t.code))) {
      problems.push({ channel: c.id ?? "-", field: key, message: `${key} code must be three octal digits` });
    }
  }
}

/// The problems in `file`, each `{channel, field, message}`. `limits` is a radio's own; the missing fields fall
/// back to [`LIMITS`].
export function check(file, limits = LIMITS) {
  const L = { ...LIMITS, ...(limits || {}) };
  const problems = [];
  if (!isObj(file)) return [{ channel: "-", field: "file", message: "not a channel file" }];
  if (file.format !== L.format) problems.push({ channel: "-", field: "format", message: `format must be ${L.format}` });
  if (file.version !== L.version) problems.push({ channel: "-", field: "version", message: `version must be ${L.version}` });
  const channels = Array.isArray(file.channels) ? file.channels : [];
  if (channels.length > L.maxChannels) problems.push({ channel: "-", field: "channels", message: `${channels.length} channels, the limit is ${L.maxChannels}` });
  const ids = new Set();
  for (const c of channels) {
    const at = isObj(c) && c.id ? String(c.id) : "-";
    if (!isObj(c)) {
      problems.push({ channel: at, field: "channel", message: "not an object" });
      continue;
    }
    if (typeof c.id !== "string" || !c.id) problems.push({ channel: at, field: "id", message: "id is required" });
    else if (ids.has(c.id)) problems.push({ channel: at, field: "id", message: `duplicate id ${c.id}` });
    else ids.add(c.id);
    if (typeof c.name !== "string" || !c.name) problems.push({ channel: at, field: "name", message: "name is required" });
    else if (L.maxName && c.name.length > L.maxName) problems.push({ channel: at, field: "name", message: `name is ${c.name.length} characters, the limit is ${L.maxName}` });
    if (!isHz(c.rxHz)) problems.push({ channel: at, field: "rxHz", message: "rxHz must be whole hertz" });
    if (c.txHz !== null && !isHz(c.txHz)) problems.push({ channel: at, field: "txHz", message: "txHz must be whole hertz or null" });
    if (!MODES.includes(c.mode) || (L.modes && !L.modes.includes(c.mode))) problems.push({ channel: at, field: "mode", message: `mode ${c.mode} is not allowed` });
    if (!POWER.includes(c.power)) problems.push({ channel: at, field: "power", message: `power ${c.power} must be radio, low, mid or high` });
    checkTone(c, problems);
    if (c.scan !== undefined && typeof c.scan !== "boolean") problems.push({ channel: at, field: "scan", message: "scan must be true or false" });
    if (c.squelch !== undefined && !Number.isInteger(c.squelch)) problems.push({ channel: at, field: "squelch", message: "squelch must be a whole number" });
  }
  const zones = Array.isArray(file.zones) ? file.zones : [];
  if (zones.length > L.maxZones) problems.push({ channel: "-", field: "zones", message: `${zones.length} zones, the limit is ${L.maxZones}` });
  for (const z of zones) {
    const at = isObj(z) && z.name ? String(z.name) : "-";
    if (!isObj(z)) {
      problems.push({ channel: at, field: "zone", message: "not an object" });
      continue;
    }
    if (typeof z.name !== "string" || !z.name) problems.push({ channel: at, field: "name", message: "zone name is required" });
    for (const m of Array.isArray(z.members) ? z.members : []) {
      if (!ids.has(m)) problems.push({ channel: at, field: "member", message: `zone member ${m} is not a channel` });
    }
  }
  return problems;
}

/// Reads a channel file and refuses a bad one: the problems, if any, go in the thrown message with the channel and
/// field named.
export function parse(text) {
  let file;
  try {
    file = JSON.parse(text);
  } catch (e) {
    throw new Error(`not JSON: ${e.message}`);
  }
  const problems = check(file);
  if (problems.length) throw new Error(problems.map((p) => `${p.channel}.${p.field}: ${p.message}`).join("\n"));
  return file;
}

/// Writes a channel file: two spaces, a trailing newline, and `extra` untouched.
export function serialize(file) {
  return JSON.stringify(file, null, 2) + "\n";
}

/// Whether `hz` is inside any band. The edges are included; an empty or missing list allows nothing.
export function txAllowed(hz, bands) {
  if (!Array.isArray(bands)) return false;
  return bands.some((b) => isObj(b) && hz >= b.lowHz && hz <= b.highHz);
}

/// Sets `txHz` to null on every channel outside `bands` and returns one message for each. The file is changed.
export function lockTx(file, bands) {
  const messages = [];
  for (const c of file.channels || []) {
    if (c.txHz === null) continue;
    if (txAllowed(c.txHz, bands)) continue;
    messages.push({ channel: c.id, field: "txHz", message: `${c.txHz} is outside the allowed bands; transmit off` });
    c.txHz = null;
  }
  return messages;
}

// ---------------------------------------------------------------------------
// CHIRP CSV
// ---------------------------------------------------------------------------

const CHIRP_COLUMNS = [
  "Location", "Name", "Frequency", "Duplex", "Offset", "Tone", "rToneFreq", "cToneFreq",
  "DtcsCode", "DtcsPolarity", "RxDtcsCode", "CrossMode", "Mode", "TStep", "Skip", "Power",
  "Comment", "URCALL", "RPT1CALL", "RPT2CALL", "DVCODE",
];

/// CHIRP's Mode column to the file's mode. `DN` is CHIRP's DMR.
const CHIRP_MODE = {
  FM: "FM", NFM: "NFM", AM: "AM", WFM: "WFM", USB: "USB", LSB: "LSB", CW: "CW",
  DMR: "DMR", DN: "DMR", P25: "P25", NXDN: "NXDN96", YSF: "YSF", M17: "M17", DSTAR: "DSTAR",
};

function csvRows(text) {
  const rows = [];
  let row = [], field = "", quoted = false, i = 0;
  const s = String(text).replace(/^\uFEFF/, "");
  for (; i < s.length; i++) {
    const c = s[i];
    if (quoted) {
      if (c === '"') {
        if (s[i + 1] === '"') { field += '"'; i++; } else quoted = false;
      } else field += c;
      continue;
    }
    if (c === '"') { quoted = true; continue; }
    if (c === ",") { row.push(field); field = ""; continue; }
    if (c === "\r") continue;
    if (c === "\n") { row.push(field); rows.push(row); row = []; field = ""; continue; }
    field += c;
  }
  if (field !== "" || row.length) { row.push(field); rows.push(row); }
  return rows;
}

function splitCsv(text) {
  const rows = csvRows(text).filter((r) => r.some((c) => c.trim() !== ""));
  if (!rows.length) return { head: [], rows: [] };
  const head = rows[0].map((h) => h.trim());
  const body = rows.slice(1).map((r) => Object.fromEntries(head.map((h, i) => [h, r[i] ?? ""])));
  return { head, rows: body };
}

/// Reads CHIRP's CSV into a channel file. Duplex `-` and `+` move the transmit by the Offset, `off` and a blank
/// Duplex transmit on the receive, and a bare Offset is the transmit. Tone is CTCSS to send, TSQL tones both ways,
/// DTCS is the DCS code with `N`/`R` polarity.
export function fromChirpCsv(text) {
  const { rows } = splitCsv(text);
  const channels = rows.map((r, i) => {
    const rxHz = hertz(r.Frequency);
    const duplex = String(r.Duplex ?? "").trim().toLowerCase();
    const offset = hertz(r.Offset);
    let txHz = rxHz;
    if (duplex === "-") txHz = rxHz - offset;
    else if (duplex === "+") txHz = rxHz + offset;
    else if (duplex === "off" || duplex === "none") txHz = rxHz;
    else if (r.Offset && r.Offset.trim()) txHz = rxHz + hertz(r.Offset);
    const kind = String(r.Tone ?? "").trim().toLowerCase();
    const dcs = String(r.DtcsCode ?? "").trim();
    const inv = String(r.DtcsPolarity ?? "").trim().toUpperCase().startsWith("R");
    let rxTone = null, txTone = null;
    // CHIRP's columns: rToneFreq is the tone to send, cToneFreq the tone to squelch on. `Tone` says which way
    // the row uses them, so a plain Tone row's transmit is rToneFreq and its receive tone is cToneFreq (88.5 in a
    // sample file, which is not a real tone, so a cToneFreq with no Tone row means no receive tone).
    if (kind === "tone" && r.rToneFreq) {
      txTone = { type: "ctcss", tenthsHz: tenths(r.rToneFreq) };
      // 88.5 is CHIRP's column default, not a tone the row asked for, so it is not a receive tone
      const c = tenths(r.cToneFreq);
      if (c !== null && c !== txTone.tenthsHz && c !== 885) rxTone = { type: "ctcss", tenthsHz: c };
    }
    if (kind === "tsql" && r.rToneFreq) { rxTone = { type: "ctcss", tenthsHz: tenths(r.rToneFreq) }; txTone = rxTone; }
    if (kind === "cross" && r.rToneFreq && r.cToneFreq) { rxTone = { type: "ctcss", tenthsHz: tenths(r.cToneFreq) }; txTone = { type: "ctcss", tenthsHz: tenths(r.rToneFreq) }; }
    // CHIRP's sample files carry a default DtcsCode (023) even when the Tone column is blank, so the code alone
    // is not a tone: a DCS tone is one only when the Tone column says DTCS. The column is the authority, as
    // CHIRP's own exports are.
    if (dcs && DCS.test(dcs) && kind === "dtcs") {
      txTone = { type: "dcs", code: dcs, inverted: inv };
      rxTone = { type: "dcs", code: dcs, inverted: !inv };
    }
    return {
      id: `c${i + 1}`,
      name: String(r.Name ?? `Channel ${i + 1}`).trim(),
      rxHz,
      txHz,
      mode: CHIRP_MODE[String(r.Mode ?? "").trim().toUpperCase()] ?? "FM",
      rxTone,
      txTone,
      power: POWER_CHIRP[String(r.Power ?? "").trim().toUpperCase()] || "radio",
      scan: String(r.Skip ?? "").trim().toUpperCase() !== "S",
      squelch: 1,
      digital: null,
      extra: null,
    };
  });
  return { format: FORMAT, version: VERSION, zones: [], channels };
}

/// CHIRP's tone columns from a file's two tones. rToneFreq is the tone to send and cToneFreq the tone to squelch
/// on, so the file's txTone drives the first and its rxTone the second; a receive tone with no transmit tone is
/// TSQL (both ways), which is how CHIRP writes a squelch-only row.
function toneToChirp(tx, rx) {
  const base = { Tone: "", rToneFreq: "88.5", cToneFreq: "88.5", DtcsCode: "023", DtcsPolarity: "NN" };
  if (!tx && !rx) return base;
  if (tx?.type === "dcs") return { ...base, Tone: "DTCS", DtcsCode: tx.code, DtcsPolarity: tx.inverted ? "RR" : "NN" };
  if (rx?.type === "dcs") return { ...base, Tone: "DTCS", DtcsCode: rx.code, DtcsPolarity: rx.inverted ? "RR" : "NN" };
  const same = tx && rx && tx.tenthsHz === rx.tenthsHz;
  const tone = tx?.tenthsHz ?? rx?.tenthsHz;
  return {
    ...base,
    Tone: same ? "TSQL" : "Tone",
    rToneFreq: (tone / 10).toFixed(1),
    // a transmit-only row leaves cToneFreq at the column default, so it reads back with no receive tone
    cToneFreq: rx ? (rx.tenthsHz / 10).toFixed(1) : "88.5",
  };
}

const CHIRP_POWER = { radio: "50W", low: "L", mid: "M", high: "H" };
const POWER_CHIRP = { "50W": "radio", L: "low", M: "mid", H: "high", LOW: "low", MID: "mid", HIGH: "high" };

const esc = (v) => {
  const s = String(v ?? "");
  return s.includes(",") || s.includes('"') || s.includes("\n") ? `"${s.replace(/"/g, '""')}"` : s;
};

/// Writes a channel file as CHIRP's CSV. The columns are CHIRP's, the line ends are Windows, and a receive-only
/// channel has Duplex `off`.
export function toChirpCsv(file) {
  const rows = [CHIRP_COLUMNS.join(",")];
  (file.channels || []).forEach((c, i) => {
    const t = toneToChirp(c.txTone, c.rxTone);
    const duplex = c.txHz === null ? "off" : c.txHz < c.rxHz ? "-" : c.txHz > c.rxHz ? "+" : "off";
    const offset = c.txHz === null || c.txHz === c.rxHz ? 0 : Math.abs(c.txHz - c.rxHz) / 1e6;
    rows.push([
      i + 1,
      c.name,
      (c.rxHz / 1e6).toFixed(6),
      duplex,
      offset.toFixed(6),
      t.Tone,
      t.rToneFreq,
      t.cToneFreq,
      t.DtcsCode,
      t.DtcsPolarity,
      "",
      "Tone->Tone",
      c.mode,
      "5.00",
      c.scan ? "" : "S",
      CHIRP_POWER[c.power] || "50W",
      "",
      "",
      "",
      "",
      "",
    ].map(esc).join(","));
  });
  return rows.join("\r\n") + "\r\n";
}

// SPDX-License-Identifier: MIT
// The backup file's manifest, shared by dm32-backup.html (which writes one next to the backup) and
// flasher-template.html (which checks it before the first byte is written). One shape and one set of rules:
// a page that hand-reads the manifest here and another that rewrites it there drifted before.
// No browser objects and no radio calls in this file, so both pages import it as a module; shared/ is MIT
// (shared/LICENSE), like shared/channels/.

export const FORMAT = "dm32-backup-manifest";
export const VERSION = 1;

/// The bytes this page can flash onto a DM-32, and the backup sizes dm32-backup.html writes.
export const BACKUP_SIZES = [0x140000, 0x1000000];

const HEX = /^[0-9a-f]{64}$/;
const NAME = /^dm32-backup-\d{4}-\d{2}-\d{2}(-[0-9A-F]+)?-(full|quick)(-PRACTICE)?\.bin$/;

/// The .sha256 file's text: the format and version on its own line, then `name  size  sha256  date`, the four fields
/// separated by two spaces.

export function serialize(manifest) {
  const m = { format: FORMAT, version: VERSION, ...(manifest || {}) };
  return `${m.format}-${m.version}\n${m.name}  ${m.size}  ${m.sha256}  ${m.date}\n`;
}

/// A manifest's text, or null when it isn't one: the wrong first line, a missing field, a malformed size or digest,
/// or a name that isn't dm32-backup.html's own.
export function parse(text) {
  if (typeof text !== "string") return null;
  const lines = text.trim().split("\n");
  if (lines.length !== 2 || lines[0] !== `${FORMAT}-${VERSION}`) return null;
  const parts = lines[1].trim().split(/\s{2,}/);
  if (parts.length !== 4) return null;
  const [name, sizeText, sha256, date] = parts;
  const size = Number(sizeText);
  if (!NAME.test(name) || !/^\d+$/.test(sizeText) || !Number.isSafeInteger(size)) return null;
  if (!HEX.test(sha256) || !/^\d{4}-\d{2}-\d{2}$/.test(date)) return null;
  return { format: FORMAT, version: VERSION, name, size, sha256, date };
}

/// A backup's bytes and their computed digest against a manifest, for the flasher's gate. Only the size and the
/// digest decide: a browser saves a second backup as "name (1).bin", so the file's own name is reported as a note
/// (`renamed`) rather than refusing a backup whose bytes are the ones the manifest describes. `state` is the whole
/// answer: "ok", "missing" (no manifest picked), "size", "digest" or "bad-manifest" (the .sha256 isn't ours).
export function verify(backup, manifest, digestHex, fileName = "") {
  if (!manifest) return { state: "missing", manifest: null };
  const m = typeof manifest === "string" ? parse(manifest) : manifest;
  if (!m || m.format !== FORMAT) return { state: "bad-manifest", manifest: null };
  if (backup.length !== m.size) return { state: "size", manifest: m };
  if (digestHex !== m.sha256) return { state: "digest", manifest: m };
  return { state: "ok", manifest: m, renamed: Boolean(fileName) && m.name !== fileName };
}

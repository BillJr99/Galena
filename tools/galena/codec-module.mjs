// SPDX-License-Identifier: GPL-3.0-or-later
// Galena DM-32: the codec module file the loader reads (docs/CODEC-MODULE.md). The same checks the
// firmware's start-up runs, so a file the page accepts is a file the radio accepts. No real codec,
// source or binary is read, linked or named here; the tests use a made-up module.

export const CODEC_MAGIC = 0x4D445647;		// "GVDM" as the bytes 47 56 44 4D
export const CODEC_TARGET = 0x32334D44;		// "DM32" as the bytes 44 4D 33 32
export const CODEC_VERSION = 1;
export const CODEC_SLOT_ADDR = 0x030E8000;
export const CODEC_SLOT_END = 0x03100000;
export const CODEC_SLOT_SIZE = CODEC_SLOT_END - CODEC_SLOT_ADDR;		// 96 KB, the whole slot span
// The codec data is held to the first 21 sectors. The last three [0x030FD000, 0x03100000) hold
// the optional voice container and must keep every byte.
export const CODEC_SLOT_SECTORS = 21;
export const CODEC_SLOT_LIMIT = 0x030FD000;
export const CODEC_SLOT_BYTES = CODEC_SLOT_LIMIT - CODEC_SLOT_ADDR;		// 86,016
export const CODEC_WINDOW_ADDR = 0x00043A00;
export const CODEC_WINDOW_SIZE = 0x00058000 - CODEC_WINDOW_ADDR;		// 83,456
export const CODEC_ENTRIES = 10;
export const CODEC_HEADER_LEN = 96;
// The factory calibration page (src/cal.c, docs/FEATURES.md) and the radio ID the firmware shows in
// Settings > About: the CRC-32 of its working image, so a slot backup can be bound to its radio.
export const CODEC_CAL_PAGE = 0xA7000;
export const CODEC_CAL_PAGE_OFFSET = 0xFFF;
export const CODEC_CAL_PAGE_ID = 2;
export const CODEC_CAL_WORKING_LEN = 0x16D;

const CRC_TABLE = (() => {
  const t = new Uint32Array(256);
  for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; t[n] = c >>> 0; }
  return t;
})();

/** IEEE CRC-32 (poly 0xEDB88320, as the flasher uses) over the bytes given. */
export function crc32(bytes) {
  let c = 0xFFFFFFFF;
  for (let i = 0; i < bytes.length; i++) c = CRC_TABLE[(c ^ bytes[i]) & 0xFF] ^ (c >>> 8);
  return (~c) >>> 0;
}

// The stored bytes with the crc32 and sha256 header fields read as zero, as the page defines
function zeroed(bytes, length) {
  const b = bytes.slice(0, length);
  for (let i = 32; i < 36; i++) b[i] = 0;
  for (let i = 40; i < 72; i++) b[i] = 0;
  return b;
}

export function moduleCrc(bytes, length) { return crc32(zeroed(bytes, length)); }

/** SHA-256 over the stored bytes with the sha256 field read as zero, as the page defines. */
export async function moduleSha256(bytes, length) {
  const b = zeroed(bytes, length);
  const d = await globalThis.crypto.subtle.digest("SHA-256", b);
  return [...new Uint8Array(d)].map(x => x.toString(16).padStart(2, "0")).join("");
}

/**
 * A candidate module file. Returns { ok: true, length, memSize, name } or { ok: false, reason }.
 * The checks are the firmware's, so a module the loader accepts is one the radio accepts.
 */
export function validateCodecModule(bytes) {
  if (!(bytes instanceof Uint8Array)) return { ok: false, reason: "not-bytes" };
  if (bytes.length < CODEC_HEADER_LEN) return { ok: false, reason: "short" };
  const v = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  const magic = v.getUint32(0, true), version = v.getUint16(4, true), flags = v.getUint16(6, true);
  const target = v.getUint32(8, true), loadAddr = v.getUint32(12, true), slotAddr = v.getUint32(16, true);
  const length = v.getUint32(20, true), entryTable = v.getUint32(24, true);
  const entryCount = v.getUint16(28, true), reserved = v.getUint16(30, true);
  const crc = v.getUint32(32, true), memSize = v.getUint32(36, true);
  if (magic !== CODEC_MAGIC) return { ok: false, reason: "magic" };
  if (version !== CODEC_VERSION) return { ok: false, reason: "version" };
  if (target !== CODEC_TARGET) return { ok: false, reason: "target" };
  if (!(flags & 1) || reserved !== 0) return { ok: false, reason: "flags" };
  if (loadAddr !== CODEC_WINDOW_ADDR || slotAddr !== CODEC_SLOT_ADDR) return { ok: false, reason: "addr" };
  if (length < CODEC_HEADER_LEN || length > bytes.length || length > CODEC_SLOT_BYTES || length > CODEC_WINDOW_SIZE) return { ok: false, reason: "length" };
  if (memSize < length || memSize > CODEC_WINDOW_SIZE) return { ok: false, reason: "mem-size" };
  if (entryCount !== CODEC_ENTRIES) return { ok: false, reason: "entry-count" };
  if (entryTable < CODEC_HEADER_LEN || (entryTable & 3) !== 0) return { ok: false, reason: "table" };
  if (entryTable > length - CODEC_ENTRIES * 4) return { ok: false, reason: "table-end" };
  if (moduleCrc(bytes, length) !== crc) return { ok: false, reason: "crc" };
  for (let i = 0; i < CODEC_ENTRIES; i++) {
    const off = v.getUint32(entryTable + i * 4, true);
    // Thumb: the low bit is set; the function is past the header
    if (off < CODEC_HEADER_LEN || off >= length || (off & 1) === 0) return { ok: false, reason: "entry" };
  }
  let name = "";
  for (let i = 72; i < CODEC_HEADER_LEN && bytes[i]; i++) name += String.fromCharCode(bytes[i]);
  return { ok: true, length, memSize, name: name || "codec" };
}

/**
 * This radio's ID, the number the firmware shows in Settings > About (src/cal.c): the CRC-32 of the
 * calibration page's working image, its first 0x108 bytes, 0x15 at +0x200 and 0x50 at +0x300.
 * 0 when [page] is not a calibration page (no page marker), so a caller can refuse to bind a
 * backup to a radio it cannot identify.
 */
export function codecRadioId(page) {
  if (!(page instanceof Uint8Array) || page.length < 4096) return 0;
  if (page[CODEC_CAL_PAGE_OFFSET] !== CODEC_CAL_PAGE_ID) return 0;
  const im = new Uint8Array(CODEC_CAL_WORKING_LEN);
  im.set(page.subarray(0, 0x108), 0);
  im.set(page.subarray(0x200, 0x215), 0x108);
  im.set(page.subarray(0x300, 0x350), 0x11D);
  return crc32(im);
}

/** The 21-sector codec region: the module's stored bytes, then 0xFF to its end. */
export function codecSlotBytes(bytes, length) {
  const out = new Uint8Array(CODEC_SLOT_BYTES).fill(0xFF);
  out.set(bytes.subarray(0, length), 0);
  return out;
}

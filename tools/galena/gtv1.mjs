// SPDX-License-Identifier: GPL-3.0-or-later
// The optional voice container check the page runs before it writes anything (same checks and the
// same made-up vectors as src/tetra/speech/gtv1.c and the flasher's Gtv1.kt). No real tables here.
import { crc32 } from "./codec-module.mjs";

export const GTV1_SIZE = 8976;
export const GTV1_DATA = 8960;

/**
 * A candidate container. Returns { ok: true } or { ok: false, reason }, where reason is one of
 * short, long, erased, magic, version, target, length, crc (the C enum's names).
 */
export function validateGtv1(bytes) {
  if (!(bytes instanceof Uint8Array)) return { ok: false, reason: "short" };
  if (bytes.length < GTV1_SIZE) return { ok: false, reason: "short" };
  if (bytes.length > GTV1_SIZE) return { ok: false, reason: "long" };
  let ff = true;
  for (let i = 0; i < 16; i++) if (bytes[i] !== 0xff) { ff = false; break; }
  if (ff) return { ok: false, reason: "erased" };
  const v = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength);
  if (bytes[0] !== 0x47 || bytes[1] !== 0x54 || bytes[2] !== 0x56 || bytes[3] !== 0x31)
    return { ok: false, reason: "magic" };
  if (v.getUint16(4, true) !== 1) return { ok: false, reason: "version" };
  if (bytes[6] !== 0x44 || bytes[7] !== 0x4d) return { ok: false, reason: "target" };
  if (v.getUint32(8, true) !== GTV1_DATA) return { ok: false, reason: "length" };
  // CRC-32 over the header without its CRC field, then the payload.
  const covered = new Uint8Array(12 + GTV1_DATA);
  covered.set(bytes.subarray(0, 12), 0);
  covered.set(bytes.subarray(16), 12);
  if ((crc32(covered) >>> 0) !== v.getUint32(12, true)) return { ok: false, reason: "crc" };
  return { ok: true };
}

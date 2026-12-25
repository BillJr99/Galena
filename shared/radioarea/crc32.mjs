// SPDX-License-Identifier: MIT
// CRC-32 (the zip one), table-free, as the firmware's 'h' answer uses it.

const T = (() => {
  const t = new Uint32Array(16);
  for (let n = 0; n < 16; n++) {
    let c = n;
    for (let k = 0; k < 4; k++) c = (c & 1) ? (0xEDB88320 ^ (c >>> 1)) : (c >>> 1);
    t[n] = c >>> 0;
  }
  return t;
})();

export function crc32(bytes) {
  let c = 0xFFFFFFFF;
  for (let i = 0; i < bytes.length; i++) {
    c ^= bytes[i];
    c = (c >>> 4) ^ T[c & 15];
    c = (c >>> 4) ^ T[c & 15];
  }
  return (~c) >>> 0;
}

// SPDX-License-Identifier: GPL-3.0-or-later
// Galena web emulator flash image: one file the try page keeps in the browser.
//
// Layout, all integers little-endian: magic "GXF1" (4), format version u16 (1),
// settings length u16, the emulator's settings bytes, then the 192 KiB channel area
// (48 sectors at 0xF80000, erased 0xFF). The settings are opaque here: only the C side
// knows their size, and the version gate keeps an old page from staging a new layout.
// Written fresh for the emulator page; nothing in it comes from another project.

export const FLASH_MAGIC = "GXF1";
export const FLASH_VERSION = 1;
export const FLASH_CHANNEL_LEN = 0x30000;
export const FLASH_HEADER_LEN = 8;
export const FLASH_MAX_SETTINGS_LEN = 8192;

function readU16(view, at) {
  return view.getUint8(at) | (view.getUint8(at + 1) << 8);
}

function writeU16(view, at, value) {
  view.setUint8(at, value & 0xff);
  view.setUint8(at + 1, (value >> 8) & 0xff);
}

/** The full byte length of an image with this many settings bytes. */
export function flashImageSize(settingsLen) {
  return FLASH_HEADER_LEN + settingsLen + FLASH_CHANNEL_LEN;
}

/** Pack settings and channel bytes into one image. Both must be Uint8Array. */
export function buildFlashImage(settings, channels) {
  if (!(settings instanceof Uint8Array) || !(channels instanceof Uint8Array)) {
    throw new Error("flash image needs Uint8Array settings and channels");
  }
  if (channels.length !== FLASH_CHANNEL_LEN) {
    throw new Error(`channel area must be ${FLASH_CHANNEL_LEN} bytes, got ${channels.length}`);
  }
  if (settings.length < 1 || settings.length > FLASH_MAX_SETTINGS_LEN) {
    throw new Error(`settings must be 1..${FLASH_MAX_SETTINGS_LEN} bytes, got ${settings.length}`);
  }
  const out = new Uint8Array(flashImageSize(settings.length));
  const view = new DataView(out.buffer);
  for (let i = 0; i < 4; i++) view.setUint8(i, FLASH_MAGIC.charCodeAt(i));
  writeU16(view, 4, FLASH_VERSION);
  writeU16(view, 6, settings.length);
  out.set(settings, FLASH_HEADER_LEN);
  out.set(channels, FLASH_HEADER_LEN + settings.length);
  return out;
}

/**
 * Split an image back into settings and channels. Throws a plain Error whose message
 * is safe to show: damaged input starts the emulator clean, never halfway.
 */
export function parseFlashImage(bytes) {
  const view = bytes instanceof Uint8Array
    ? new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength)
    : null;
  if (!view || bytes.length < FLASH_HEADER_LEN) {
    throw new Error("not a Galena flash image: too short for its header");
  }
  let magic = "";
  for (let i = 0; i < 4; i++) magic += String.fromCharCode(view.getUint8(i));
  if (magic !== FLASH_MAGIC) {
    throw new Error("not a Galena flash image: bad magic, starting clean");
  }
  const version = readU16(view, 4);
  if (version !== FLASH_VERSION) {
    throw new Error(`flash image version ${version} is not this page's version ${FLASH_VERSION}: starting clean`);
  }
  const settingsLen = readU16(view, 6);
  if (settingsLen < 1 || settingsLen > FLASH_MAX_SETTINGS_LEN) {
    throw new Error("flash image has a bad settings length: starting clean");
  }
  if (bytes.length !== flashImageSize(settingsLen)) {
    throw new Error("flash image is truncated or has trailing bytes: starting clean");
  }
  return {
    settings: bytes.slice(FLASH_HEADER_LEN, FLASH_HEADER_LEN + settingsLen),
    channels: bytes.slice(FLASH_HEADER_LEN + settingsLen),
  };
}

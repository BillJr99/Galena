// SPDX-License-Identifier: GPL-3.0-or-later
// The host side of the N6 street map: read the radio's area before touching it, check an image,
// write it with the header sector last, or put the saved bytes back. The caller supplies the cable
// link; this module holds the order and the decisions, not the serial framing.

import { readMap, crc32, MapError, MAP_HEADER, MAP_MAGIC } from "./aprs-map.mjs";

export const TICK_MS = 84000;			// the radio tick rate, src/aprs_map.h
export const TIMEOUT_MS = 10000;
export const TIMEOUT_TICKS = TIMEOUT_MS * TICK_MS;
export function timedOut(now, last) { return ((now - last) >>> 0) > TIMEOUT_TICKS; }

export const MAP_AREA = 4;			// src/pcread.h PCR_MAP
export const MAP_ADDR = 0x748000;
export const MAP_END = 0x7F8000;
export const MAP_MAX = 0xAF000;			// the image: sectors 0..174
export const MAP_SECTORS = MAP_MAX / 4096;
export const MAP_SAVE_MAX = MAP_END - MAP_ADDR;	// the whole area, mark sector included
export const MAP_SAVE_SECTORS = MAP_SAVE_MAX / 4096;

const encoder = new TextEncoder();

export function looksLikeMap(bytes) {
	if (!bytes || bytes.length < MAP_HEADER) return false;
	const magic = (bytes[0] | bytes[1] << 8 | bytes[2] << 16 | bytes[3] << 24) >>> 0;
	return magic === MAP_MAGIC;
}

/** The whole area, sector by sector, so the caller can save it before anything is written. */
export async function readArea(io) {
	const out = new Uint8Array(MAP_SAVE_MAX);
	for (let s = 0; s < MAP_SAVE_SECTORS; s++)
		for (let part = 0; part < 4; part++) {
			const b = await io.readPart(MAP_AREA, s, part);
			if (b.length !== 1024) throw new Error(`short area read at sector ${s} part ${part}`);
			out.set(b, s * 4096 + part * 1024);
		}
	return out;
}

export function sameBytes(a, b) {
	if (a.length !== b.length) return false;
	for (let i = 0; i < a.length; i++) if (a[i] !== b[i]) return false;
	return true;
}

export function checkImage(bytes) {
	if (!looksLikeMap(bytes)) throw new MapError("not an N2MP file");
	const size = bytes[8] | bytes[9] << 8 | bytes[10] << 16 | bytes[11] << 24;
	if (size < MAP_HEADER || size > MAP_MAX) throw new MapError(`map size ${size} does not fit the area`);
	return readMap(bytes.subarray(0, size));	// trailing bytes after the header size are ignored
}

async function sendSector(io, cmd, checked, sector, data) {
	for (let part = 0; part < 4; part++) {
		const payload = new Uint8Array(4 + 1024);
		payload[0] = checked ? 1 : 0;
		payload[1] = sector & 0xff; payload[2] = sector >> 8; payload[3] = part;
		payload.set(data.subarray(part * 1024, part * 1024 + 1024), 4);
		const r = await io.command(cmd, payload);
		if (!r || r.length < 1 || r[0] !== 1) throw new Error(`${cmd} refused sector ${sector} part ${part}`);
		if (part === 3) return r;
	}
	throw new Error(`${cmd}: no final part`);
}

/**
 * Load a map. The caller must have read and saved the old area first; [confirmed] records the user's
 * yes. Sector 0 (the header) goes last, so an interrupted transfer leaves the checked mark clear.
 */
export async function writeMap(io, bytes, { confirmed = true } = {}) {
	const info = checkImage(bytes);
	bytes = bytes.subarray(0, info.size);			// never upload trailing bytes past the header size
	const nsec = Math.ceil(bytes.length / 4096);
	if (!nsec || nsec > MAP_SECTORS) throw new Error("map image too large");
	// Only m.size counts on the radio: the last sector's padding is irrelevant to the map.
	const image = new Uint8Array(nsec * 4096).fill(0xff);
	image.set(bytes);
	const start = await io.command("n", new Uint8Array());
	if (!start || start[0] !== 1) throw new Error("the radio would not start a map load");
	for (let s = 1; s < nsec; s++) await sendSector(io, "m", confirmed, s, image.subarray(s * 4096, s * 4096 + 4096));
	const end = await sendSector(io, "m", confirmed, 0, image);
	return { ok: end[0] === 1, sectors: nsec };
}

/** Put the previously saved area back, byte for byte. No map checks: it may be any old contents. */
export async function putBack(io, saved, { confirmed = true } = {}) {
	if (saved.length !== MAP_SAVE_MAX) throw new Error(`saved area is ${saved.length} bytes, want ${MAP_SAVE_MAX}`);
	const start = await io.command("n", new Uint8Array());
	if (!start || start[0] !== 1) throw new Error("the radio would not start an area restore");
	// The mark sector is written last, so a broken restore leaves no half map.
	for (let s = 1; s < MAP_SAVE_SECTORS - 1; s++) await sendSector(io, "p", confirmed, s, saved.subarray(s * 4096, s * 4096 + 4096));
	await sendSector(io, "p", confirmed, 0, saved);
	const end = await sendSector(io, "p", confirmed, MAP_SAVE_SECTORS - 1, saved.subarray((MAP_SAVE_SECTORS - 1) * 4096));
	return { ok: end[0] === 1 };
}

/** A short plain-language line about what the area holds now. */
export function describeArea(bytes) {
	if (looksLikeMap(bytes)) {
		const size = bytes[8] | bytes[9] << 8 | bytes[10] << 16 | bytes[11] << 24;
		if (size >= MAP_HEADER && size <= Math.min(bytes.length, MAP_MAX)) {
			try { const m = readMap(bytes.subarray(0, size)); return `a street map (${m.name || "unnamed"}, ${(m.size / 1024).toFixed(0)} KB)`; } catch (e) { return "a broken street-map header"; }
		}
		return "a broken street-map header";
	}
	let used = 0;
	for (let i = 0; i < bytes.length; i++) if (bytes[i] !== 0xff) used++;
	return used ? `${used} bytes that are not blank` : "nothing (all 0xFF)";
}

export { crc32, encoder };

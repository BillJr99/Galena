// SPDX-License-Identifier: GPL-3.0-or-later
// APRS street map ("N2MP" version 1) reader and host renderer.
//
// The format is a published fact set (a 256-byte header, three grid levels, per-cell line runs with
// 8-bit deltas), not copied code. This host tool proves a made-up .n2map file decodes and draws; the
// firmware renderer will share the same field meanings. Little endian throughout.

export const MAP_MAGIC = 0x504d324e; // "N2MP"
export const MAP_HEADER = 256;
export const MAP_VERSION = 1;
export const MAP_MAX_SHIFT = 15;
export const MAP_MAX_CELLS = 262144;

const CLS_COLORS = [
	[220, 40, 40],		// 0 motorway
	[230, 120, 30],		// 1 trunk
	[230, 190, 40],		// 2 primary
	[220, 220, 120],	// 3 secondary
	[200, 200, 200],	// 4 tertiary
	[190, 190, 190],	// 5 street
	[170, 170, 170],	// 6 minor
	[40, 40, 40],		// 7 rail
	[40, 120, 220],		// 8 river
	[80, 160, 240],		// 9 stream
	[150, 200, 240],	// 10 water
	[120, 200, 120],	// 11 park
];

const CRC_TABLE = (() => {
	const t = new Uint32Array(256);
	for (let n = 0; n < 256; n++) {
		let c = n;
		for (let k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
		t[n] = c >>> 0;
	}
	return t;
})();

export class MapError extends Error {}

export function crc32(bytes, start = 0, end = bytes.length) {
	let c = 0xffffffff;
	for (let i = start; i < end; i++) c = CRC_TABLE[(c ^ bytes[i]) & 0xff] ^ (c >>> 8);
	return (c ^ 0xffffffff) >>> 0;
}

const u16 = (b, o) => b[o] | (b[o + 1] << 8);
const u32 = (b, o) => (b[o] | (b[o + 1] << 8) | (b[o + 2] << 16) | (b[o + 3] << 24)) >>> 0;
const i16 = (b, o) => (u16(b, o) << 16) >> 16;
const s8 = (v) => (v << 24) >> 24;

/**
 * Parse and check an N2MP image. Returns the header facts and keeps the bytes for forEachLine.
 * Throws MapError on a bad magic, version, length or header checksum.
 */
export function readMap(bytes) {
	if (!(bytes instanceof Uint8Array) || bytes.length < MAP_HEADER) throw new MapError("short N2MP");
	if (u32(bytes, 0) !== MAP_MAGIC) throw new MapError("not N2MP");
	if (bytes[4] !== MAP_VERSION) throw new MapError("version " + bytes[4]);
	const headerLen = u16(bytes, 6), size = u32(bytes, 8);
	if (headerLen !== MAP_HEADER || size !== bytes.length) throw new MapError("bad header length or size");
	if (u32(bytes, 12) !== crc32(bytes, MAP_HEADER)) throw new MapError("header checksum");
	const nlev = bytes[5];
	if (!nlev || 64 + nlev * 16 > MAP_HEADER) throw new MapError("bad level count");
	const nameEnd = bytes.indexOf(0, 16);
	const name = new TextDecoder().decode(bytes.subarray(16, nameEnd < 0 ? 40 : nameEnd)).replace(/[^\x20-\x7e]/g, "");
	const width = u32(bytes, 56), height = u32(bytes, 60);
	if (!width || width > 0x7fffffff || !height || height > 0x7fffffff) throw new MapError("bad map bounds");
	const levels = [];
	for (let k = 0; k < nlev; k++) {
		const o = 64 + k * 16;
		const lv = {
			cell: u16(bytes, o), shift: bytes[o + 2], nx: u16(bytes, o + 4), ny: u16(bytes, o + 6),
			index: u32(bytes, o + 8), data: u32(bytes, o + 12),
		};
		if (!lv.cell || !lv.nx || !lv.ny) throw new MapError("empty level " + k);
		if (lv.shift > MAP_MAX_SHIFT) throw new MapError("level " + k + " shift too large");
		const cells = lv.nx * lv.ny;
		if (cells < 1 || cells > MAP_MAX_CELLS) throw new MapError("level " + k + " grid too large");
		if (lv.index + (cells + 1) * 4 > bytes.length || lv.data >= bytes.length) throw new MapError("level " + k + " out of range");
		levels.push(lv);
	}
	return {
		name, bytes, size,
		lat0: u32(bytes, 40) | 0, lon0: u32(bytes, 44) | 0,
		kx: u32(bytes, 48) / 4294967296, ky: u32(bytes, 52) / 4294967296,
		width, height, levels,
	};
}

/**
 * Walk one level's lines. Each callback gets (cls, pts) with pts in metres east and north of the
 * map's south-west corner. Lines come in stored order (minor first), cell by cell.
 */
export function forEachLine(map, level, cb) {
	const lv = map.levels[level];
	if (!lv) throw new MapError("no level " + level);
	const b = map.bytes, unit = 1 << lv.shift, cells = lv.nx * lv.ny;
	let drawn = 0;
	for (let c = 0; c < cells; c++) {
		// The index holds offsets from the level's data start, not from the image start.
		let p = lv.data + u32(b, lv.index + c * 4), end = lv.data + u32(b, lv.index + (c + 1) * 4);
		if (end < p || end > map.size) throw new MapError("cell index out of range");
		const ox = (c % lv.nx) * lv.cell, oy = Math.floor(c / lv.nx) * lv.cell;
		while (p < end) {
			if (p + 2 > end) throw new MapError("short line header");
			const cls = b[p], n = b[p + 1];
			p += 2;
			if (n < 2 || p + 4 > end) throw new MapError(`short line: level ${level} cell ${c} p ${p} end ${end} n ${n} cls ${cls}`);
			let x = i16(b, p), y = i16(b, p + 2);
			p += 4;
			const pts = [[ox + x * unit, oy + y * unit]];
			for (let i = 1; i < n; i++) {
				if (p + 2 > end) throw new MapError("short delta");
				if (b[p] === 0x80) {
					if (p + 5 > end) throw new MapError("long delta past the cell");
					x += i16(b, p + 1); y += i16(b, p + 3); p += 5;
				} else {
					x += s8(b[p]); y += s8(b[p + 1]); p += 2;
				}
				pts.push([ox + x * unit, oy + y * unit]);
			}
			cb(cls, pts);
			drawn++;
		}
	}
	return drawn;
}

export function lineCount(map) {
	let n = 0;
	for (let k = 0; k < map.levels.length; k++) forEachLine(map, k, () => n++);
	return n;
}

/**
 * Draw the map to a binary PPM (P6). Higher levels are drawn first so the major roads of level 0
 * end on top, matching the stored minor-to-major order within a level.
 */
export function renderPpm(map, { width = 240, height = 320, pad = 8, background = [250, 250, 245] } = {}) {
	const sx = (width - 2 * pad) / map.width, sy = (height - 2 * pad) / map.height;
	const scale = Math.min(sx, sy);
	const ox = pad + ((width - 2 * pad) - map.width * scale) / 2;
	const oy = pad + ((height - 2 * pad) - map.height * scale) / 2;
	const px = (x) => Math.round(ox + x * scale);
	const py = (y) => Math.round(height - 1 - (oy + y * scale));
	const img = new Uint8Array(width * height * 3);
	for (let i = 0; i < width * height; i++) img.set(background, i * 3);
	for (let k = map.levels.length - 1; k >= 0; k--) {
		forEachLine(map, k, (cls, pts) => {
			const col = CLS_COLORS[cls] || [120, 120, 120];
			for (let i = 1; i < pts.length; i++) {
				let x0 = px(pts[i - 1][0]), y0 = py(pts[i - 1][1]);
				const x1 = px(pts[i][0]), y1 = py(pts[i][1]);
				const dx = Math.abs(x1 - x0), dy = Math.abs(y1 - y0);
				const sx2 = x0 < x1 ? 1 : -1, sy2 = y0 < y1 ? 1 : -1;
				let err = dx - dy;
				for (;;) {
					if (x0 >= 0 && x0 < width && y0 >= 0 && y0 < height) img.set(col, (y0 * width + x0) * 3);
					if (x0 === x1 && y0 === y1) break;
					const e2 = 2 * err;
					if (e2 > -dy) { err -= dy; x0 += sx2; }
					if (e2 < dx) { err += dx; y0 += sy2; }
				}
			}
		});
	}
	const head = Buffer.from(`P6\n${width} ${height}\n255\n`, "ascii");
	return Buffer.concat([head, Buffer.from(img.buffer, img.byteOffset, img.length)]);
}

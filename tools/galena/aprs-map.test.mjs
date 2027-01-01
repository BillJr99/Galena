// SPDX-License-Identifier: GPL-3.0-or-later
// A made-up N2MP town: build it here from the published field facts, read it back, draw it and check
// the header checksum. No other project's code is imported.

import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { readMap, forEachLine, lineCount, renderPpm, crc32, MapError, MAP_HEADER } from "./aprs-map.mjs";

const u16 = (b, o, v) => { b[o] = v & 0xff; b[o + 1] = v >> 8; };
const u32 = (b, o, v) => { b[o] = v & 0xff; b[o + 1] = (v >>> 8) & 0xff; b[o + 2] = (v >>> 16) & 0xff; b[o + 3] = (v >>> 24) & 0xff; };
const i16 = (b, o, v) => { v = ((v + 0x8000) & 0xffff) - 0x8000; u16(b, o, v); };

function encodeCell(lines) {
	const out = [];
	const p16 = (v) => { const x = ((v + 0x8000) & 0xffff) - 0x8000; out.push(x & 0xff, (x >> 8) & 0xff); };
	for (const { cls, pts } of lines) {
		out.push(cls, pts.length);
		p16(pts[0][0]); p16(pts[0][1]);
		for (let i = 1; i < pts.length; i++) {
			const dx = pts[i][0] - pts[i - 1][0], dy = pts[i][1] - pts[i - 1][1];
			if (dx >= -127 && dx <= 127 && dy >= -127 && dy <= 127) out.push(dx & 0xff, dy & 0xff);
			else { out.push(0x80); p16(dx); p16(dy); }
		}
	}
	return out;
}

// levels: [{cell, shift, nx, ny, cells: [[{cls, pts:[[x,y], ...]}]]}] (pts in cell units)
function buildMap({ name, lat0, lon0, width, height, levels }) {
	const indexLen = levels.reduce((n, l) => n + (l.nx * l.ny + 1) * 4, 0);
	let size = MAP_HEADER + indexLen;
	const data = [];
	for (const l of levels) {
		const enc = l.cells.map((lines) => encodeCell(lines));
		data.push(enc);
		size += enc.reduce((n, e) => n + e.length, 0);
	}
	const b = new Uint8Array(size);
	u32(b, 0, 0x504d324e);
	b[4] = 1; b[5] = levels.length; u16(b, 6, MAP_HEADER); u32(b, 8, size);
	for (let i = 0; i < name.length && i < 23; i++) b[16 + i] = name.charCodeAt(i);
	u32(b, 40, lat0); u32(b, 44, lon0);
	u32(b, 48, Math.round(0.011132 * 4294967296)); u32(b, 52, Math.round(0.0110574 * 4294967296));
	u32(b, 56, width); u32(b, 60, height);
	let io = MAP_HEADER;
	levels.forEach((l, k) => {
		const o = 64 + k * 16;
		u16(b, o, l.cell); b[o + 2] = l.shift; u16(b, o + 4, l.nx); u16(b, o + 6, l.ny);
		u32(b, o + 8, io);
		const dataOff = io + (l.nx * l.ny + 1) * 4;
		u32(b, o + 12, dataOff);
		let at = dataOff;
		l.cells.forEach((lines, c) => {
			u32(b, io + c * 4, at - dataOff);
			for (const x of data[k][c]) b[at++] = x;
		});
		u32(b, io + l.nx * l.ny * 4, at - dataOff);
		io = at;
	});
	u32(b, 12, crc32(b, MAP_HEADER));
	return b;
}

test("a made-up town reads back with its header, levels, classes and points", () => {
	const empty = (n) => Array.from({ length: n }, () => []);
	const l0 = empty(4), l1 = empty(64);
	l0[0] = [{ cls: 0, pts: [[0, 0], [1000, 1000]] }];
		l1[16] = [{ cls: 5, pts: [[500, 500], [500, 900]] }];	// cell x0 y2: 0 east, 2000 north
	const map = buildMap({
		name: "Made Up", lat0: 429600000, lon0: -787000000, width: 8000, height: 8000,
		levels: [
			{ cell: 4000, shift: 2, nx: 2, ny: 2, cells: l0 },
			{ cell: 1000, shift: 0, nx: 8, ny: 8, cells: l1 },
		],
	});
	const m = readMap(map);
	assert.equal(m.name, "Made Up");
	assert.equal(m.lat0, 429600000);
	assert.equal(m.lon0, -787000000);
	assert.equal(m.width, 8000);
	assert.equal(m.height, 8000);
	assert.equal(m.levels.length, 2);
	assert.equal(lineCount(m), 2);
	const seen = [];
	forEachLine(m, 0, (cls, pts) => seen.push([cls, pts]));
	assert.deepEqual(seen, [[0, [[0, 0], [4000, 4000]]]]);
	const street = [];
	forEachLine(m, 1, (cls, pts) => street.push([cls, pts]));
	// Cell (0, 2) starts at 0 east, 2000 north; local (500, 500) is in metres already (shift 0).
	assert.deepEqual(street, [[5, [[500, 2500], [500, 2900]]]]);
});

test("the host draws the map and the checksum rejects a changed byte", () => {
	const map = buildMap({
		name: "Line", lat0: 0, lon0: 0, width: 1000, height: 1000,
		levels: [{ cell: 1000, shift: 0, nx: 1, ny: 1, cells: [[
			{ cls: 0, pts: [[100, 500], [900, 500]] },
			{ cls: 5, pts: [[500, 100], [500, 900]] },
		]] }],
	});
	const ppm = renderPpm(readMap(map), { width: 100, height: 100, pad: 8 });
	assert.equal(ppm.subarray(0, 15).toString("ascii"), "P6\n100 100\n255\n");
	const at = (x, y) => 15 + (y * 100 + x) * 3;
	assert.deepEqual([...ppm.subarray(at(30, 49), at(30, 49) + 3)], [220, 40, 40]); // the east-west motorway
	assert.notDeepEqual([...ppm.subarray(at(8, 8), at(8, 8) + 3)], [220, 40, 40]); // background stays clear
	const bad = map.slice();
	bad[bad.length - 1] ^= 1;
	assert.throws(() => readMap(bad), MapError);
	const notMap = new Uint8Array(MAP_HEADER);
	assert.throws(() => readMap(notMap), MapError);
});

// The same committed image drives the C reader in tests/aprs_map_test.c.
test("the committed fixture is the made-up town", () => {
	const bytes = new Uint8Array(readFileSync(new URL("../../tests/data/n2mp_town.n2map", import.meta.url)));
	const m = readMap(bytes);
	assert.equal(m.name, "Made Up");
	assert.equal(lineCount(m), 2);
	const seen = [];
	forEachLine(m, 0, (cls, pts) => seen.push([cls, pts]));
	forEachLine(m, 1, (cls, pts) => seen.push([cls, pts]));
	assert.deepEqual(seen, [[0, [[0, 0], [4000, 4000]]], [5, [[500, 2500], [500, 2900]]]]);
});

// Fixed seed: a mutated image either fails to open or walks to an end. Half the mutations get a
// corrected CRC so the checksum cannot hide a bounds fault.
test("a fixed-seed fuzz of damaged images never hangs", () => {
	let rng = 123456789;
	const rnd = () => ((rng = (rng * 1664525 + 1013904223) >>> 0) / 4294967296);
	const base = buildMap({
		name: "Fuzz", lat0: 0, lon0: 0, width: 1000, height: 1000,
		levels: [{ cell: 1000, shift: 0, nx: 1, ny: 1, cells: [[
			{ cls: 0, pts: [[100, 500], [900, 500]] },
			{ cls: 5, pts: [[500, 100], [500, 900]] },
		]] }],
	});
	let opened = 0;
	for (let it = 0; it < 4000; it++) {
		const b = base.slice();
		b[Math.floor(rnd() * b.length)] = Math.floor(rnd() * 256);
		const v = crc32(b, MAP_HEADER);
		b[12] = v & 0xff; b[13] = (v >>> 8) & 0xff; b[14] = (v >>> 16) & 0xff; b[15] = (v >>> 24) & 0xff;
		let m;
		try { m = readMap(b); } catch (e) { assert.ok(e instanceof MapError); continue; }
		opened++;
		let segs = 0;
		try {
			for (let k = 0; k < m.levels.length; k++) {
				forEachLine(m, k, () => { segs++; if (segs > 1e6) throw new Error("unbounded"); });
			}
		} catch (e) {
			assert.ok(e instanceof MapError, e.message);	// malformed cell: both readers stop
		}
	}
	console.log(`fuzz: 4000 images, ${opened} passed open()`);
	assert.ok(opened >= 500, `only ${opened} images reached the walk, want at least 500`);
});

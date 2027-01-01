// SPDX-License-Identifier: GPL-3.0-or-later
// Host-side order for the street map against a simulation of the radio's n/m/p commands. No device.
import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { readMap, crc32, MapError } from "./aprs-map.mjs";
import { readArea, sameBytes, checkImage, writeMap, putBack, describeArea,
         MAP_ADDR, MAP_END, MAP_MAX, MAP_SECTORS } from "./aprs-map-host.mjs";

const FLAG_ADDR = 0x7F7000;
const FLAG_MAGIC = 0x4B4F324E;

function simRadio() {
	const flash = new Uint8Array(0x1000000).fill(0xff);
	let flag = 0xffffffff, last = 0;
	const seen = new Uint8Array(MAP_SECTORS / 8);
	const part = new Uint8Array(4096);
	function command(cmd, payload) {
		if (cmd === "n") { flag = 0xffffffff; last = 0; seen.fill(0); return new Uint8Array([1]); }
		const checked = payload[0], s = payload[1] | payload[2] << 8, which = payload[3];
		const data = payload.subarray(4);
		if ((cmd !== "m" && cmd !== "p") || !checked || s >= MAP_SECTORS || which > 3 || data.length !== 1024)
			return new Uint8Array([0]);
		part.set(data, which * 1024);
		if (which < 3) return new Uint8Array([1]);
		flash.set(part, MAP_ADDR + s * 4096);
		if (s === 0) {
			if (cmd === "p") { flag = 0xffffffff; last = 0; seen.fill(0); return new Uint8Array([1]); }
			for (let k = 1; k <= last; k++) if (!(seen[k >> 3] & (1 << (k & 7)))) { flag = 0xffffffff; return new Uint8Array([0]); }
			const size = flash[MAP_ADDR + 8] | flash[MAP_ADDR + 9] << 8 | flash[MAP_ADDR + 10] << 16 | flash[MAP_ADDR + 11] << 24;
			if (!size || size < 256 || size > MAP_MAX) { flag = 0xffffffff; return new Uint8Array([0]); }
			const stored = flash[MAP_ADDR + 12] | flash[MAP_ADDR + 13] << 8 | flash[MAP_ADDR + 14] << 16 | flash[MAP_ADDR + 15] << 24;
			if (((crc32(flash.subarray(MAP_ADDR + 256, MAP_ADDR + size)) >>> 0) !== (stored >>> 0)) ||
			    flash[MAP_ADDR] !== 0x4e || flash[MAP_ADDR + 1] !== 0x32 || flash[MAP_ADDR + 2] !== 0x4d || flash[MAP_ADDR + 3] !== 0x50) {
				flag = 0xffffffff; return new Uint8Array([0]);
			}
			flag = FLAG_MAGIC; last = 0; seen.fill(0);
			return new Uint8Array([1]);
		}
		seen[s >> 3] |= 1 << (s & 7);
		if (s > last) last = s;
		return new Uint8Array([1]);
	}
	return {
		command,
		readPart: async (area, s, p) => { assert.equal(area, 4); return flash.slice(MAP_ADDR + s * 4096 + p * 1024, MAP_ADDR + s * 4096 + (p + 1) * 1024); },
		flag: () => flag,
		flash,
	};
}

const fixture = new Uint8Array(readFileSync(new URL("../../tests/data/n2mp_town.n2map", import.meta.url)));

test("a complete load writes the header last and sets the mark only after the CRC", async () => {
	const radio = simRadio();
	await writeMap(radio, fixture);
	assert.equal(radio.flag(), FLAG_MAGIC);
	const area = await readArea(radio);
	assert.deepEqual([...area.slice(0, fixture.length)], [...fixture]);
	assert.equal(describeArea(area).startsWith("a street map"), true);
});

test("an interrupted load leaves no half map", async () => {
	const radio = simRadio();
	await radio.command("n", new Uint8Array());
	const nsec = Math.ceil(fixture.length / 4096);
	const image = new Uint8Array(nsec * 4096).fill(0xff); image.set(fixture);
	for (let s = 1; s < nsec; s++)
		for (let p = 0; p < 4; p++) assert.equal((await radio.command("m", new Uint8Array([1, s & 255, s >> 8, p, ...image.subarray(s * 4096 + p * 1024, s * 4096 + (p + 1) * 1024)])))[0], 1);
	assert.notEqual(radio.flag(), FLAG_MAGIC);
	const area = await readArea(radio);
	assert.match(describeArea(area), /broken|nothing/);
	// The same radio takes a full load afterwards.
	await writeMap(radio, fixture);
	assert.equal(radio.flag(), FLAG_MAGIC);
});

test("putting the old bytes back restores them exactly and clears the mark", async () => {
	const radio = simRadio();
	const old = new Uint8Array(MAP_MAX).fill(0xff);
	for (let i = 0; i < 5000; i++) old[i] = (i * 37) & 0xff;	// the owner's unknown old contents
	for (let s = 0; s < MAP_SECTORS; s++)
		for (let p = 0; p < 4; p++) await radio.command("p", new Uint8Array([1, s & 255, s >> 8, p, ...old.subarray(s * 4096 + p * 1024, s * 4096 + (p + 1) * 1024)]));
	assert.equal(radio.flag(), 0xffffffff);
	await writeMap(radio, fixture);
	assert.equal(radio.flag(), FLAG_MAGIC);
	const back = await putBack(radio, old);
	assert.equal(back.ok, true);
	assert.equal(radio.flag(), 0xffffffff);
	assert.ok(sameBytes(await readArea(radio), old));
});

test("checkImage rejects a wrong magic or an off-sector size", () => {
	assert.throws(() => checkImage(fixture.slice(0, 100)), MapError);
	const bad = fixture.slice(); bad[0] ^= 1;
	assert.throws(() => checkImage(bad), MapError);
	const huge = fixture.slice();
	const sz = MAP_MAX + 1;
	huge[8] = sz & 0xff; huge[9] = (sz >>> 8) & 0xff; huge[10] = (sz >>> 16) & 0xff; huge[11] = (sz >>> 24) & 0xff;
	const c = crc32(huge, 256);
	huge[12] = c & 0xff; huge[13] = (c >>> 8) & 0xff; huge[14] = (c >>> 16) & 0xff; huge[15] = (c >>> 24) & 0xff;
	assert.throws(() => checkImage(huge), /size|fit/);
});

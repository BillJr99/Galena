// SPDX-License-Identifier: GPL-3.0-or-later
// Host-side order for the street map against a simulation of the radio's n/m/p commands. No device.
import test from "node:test";
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import { readMap, crc32, MapError } from "./aprs-map.mjs";
import { readArea, sameBytes, checkImage, writeMap, putBack, describeArea, timedOut,
         TICK_MS, TIMEOUT_MS, TIMEOUT_TICKS,
         MAP_ADDR, MAP_MAX, MAP_SAVE_MAX, MAP_SECTORS, MAP_SAVE_SECTORS } from "./aprs-map-host.mjs";

const FLAG_ADDR = 0x7F7000;
const FLAG_MAGIC = 0x4B4F324E;
const FLAG_SECTOR = (FLAG_ADDR - MAP_ADDR) / 4096;
const DATA_SECTORS = MAP_SECTORS;

function simRadio() {
	const flash = new Uint8Array(0x1000000).fill(0xff);
	let flag = 0xffffffff, last = 0, loading = 0, part = 0, nowMs = 0, map_ms = 0;
	const tick = () => (nowMs * TICK_MS) >>> 0;
	const seen = new Uint8Array(MAP_SAVE_SECTORS / 8);
	const sect = new Uint8Array(4096);
	function command(cmd, payload) {
		if (cmd === "n") {
			flag = 0xffffffff; last = 0; loading = 1; part = 0; seen.fill(0); map_ms = tick();
			return new Uint8Array([1]);
		}
		if (cmd !== "m" && cmd !== "p") return new Uint8Array([0]);
		const checked = payload[0], s = payload[1] | payload[2] << 8, which = payload[3];
		const data = payload.subarray(4);
		const lim = cmd === "m" ? DATA_SECTORS : MAP_SAVE_SECTORS;
		if (timedOut(tick(), map_ms)) loading = 0;
		if (!checked || !loading || s >= lim || which > 3 || data.length !== 1024 || which !== part)
			return new Uint8Array([0]);
		map_ms = tick();
		sect.set(data, which * 1024);
		if (which < 3) { part++; return new Uint8Array([1]); }
		part = 0;
		flash.set(sect, MAP_ADDR + s * 4096);
		if (cmd === "m" && s === 0) {
			for (let k = 1; k <= last; k++) if (!(seen[k >> 3] & (1 << (k & 7)))) { loading = 0; return new Uint8Array([0]); }
			const size = flash[MAP_ADDR + 8] | flash[MAP_ADDR + 9] << 8 | flash[MAP_ADDR + 10] << 16 | flash[MAP_ADDR + 11] << 24;
			if (!size || size < 256 || size > MAP_MAX) { loading = 0; return new Uint8Array([0]); }
			const stored = flash[MAP_ADDR + 12] | flash[MAP_ADDR + 13] << 8 | flash[MAP_ADDR + 14] << 16 | flash[MAP_ADDR + 15] << 24;
			if (((crc32(flash.subarray(MAP_ADDR + 256, MAP_ADDR + size)) >>> 0) !== (stored >>> 0)) ||
			    flash[MAP_ADDR] !== 0x4e || flash[MAP_ADDR + 1] !== 0x32 || flash[MAP_ADDR + 2] !== 0x4d || flash[MAP_ADDR + 3] !== 0x50) {
				loading = 0; return new Uint8Array([0]);
			}
			flag = FLAG_MAGIC; loading = 0; last = 0; seen.fill(0);
			return new Uint8Array([1]);
		}
		if (cmd === "p" && s === FLAG_SECTOR) { loading = 0; last = 0; seen.fill(0); return new Uint8Array([1]); }
		seen[s >> 3] |= 1 << (s & 7);
		if (s > last) last = s;
		return new Uint8Array([1]);
	}
	return {
		command,
		readPart: async (area, s, p) => { assert.equal(area, 4); return flash.slice(MAP_ADDR + s * 4096 + p * 1024, MAP_ADDR + s * 4096 + (p + 1) * 1024); },
		flag: () => flag, flash,
		loading: () => loading, setNow: ms => { nowMs = ms; },
	};
}

const fixture = new Uint8Array(readFileSync(new URL("../../tests/data/n2mp_town.n2map", import.meta.url)));

function sized(image, size) {
	const b = new Uint8Array(size).fill(0xff);
	b.set(image);
	b[8] = size & 0xff; b[9] = (size >>> 8) & 0xff; b[10] = (size >>> 16) & 0xff; b[11] = (size >>> 24) & 0xff;
	const c = crc32(b, 256);
	b[12] = c & 0xff; b[13] = (c >>> 8) & 0xff; b[14] = (c >>> 16) & 0xff; b[15] = (c >>> 24) & 0xff;
	return b;
}

test("a complete load writes the header last and sets the mark only after the CRC", async () => {
	const radio = simRadio();
	await writeMap(radio, fixture);
	assert.equal(radio.flag(), FLAG_MAGIC);
	const area = await readArea(radio);
	assert.deepEqual([...area.slice(0, fixture.length)], [...fixture]);
	assert.equal(describeArea(area).startsWith("a street map"), true);
});

test("a full-size map keeps the mark sector out of its data", async () => {
	const radio = simRadio();
	const big = sized(fixture, MAP_MAX);
	checkImage(big);
	await writeMap(radio, big);
	assert.equal(radio.flag(), FLAG_MAGIC);
	const area = await readArea(radio);
	assert.deepEqual([...area.slice(MAP_MAX - 16, MAP_MAX)], [...big.slice(MAP_MAX - 16)]);
	assert.notEqual([...area.slice(MAP_MAX, MAP_MAX + 4)].join(), [0x4e, 0x32, 0x4d, 0x50].join());
	// The radio refuses a sector in the mark's place.
	const r = await radio.command("m", new Uint8Array([1, DATA_SECTORS & 255, DATA_SECTORS >> 8, 0, ...new Uint8Array(1024)]));
	assert.equal(r[0], 0);
});

test("an interrupted load leaves no half map, and a sector without n is refused", async () => {
	const radio = simRadio();
	const none = await radio.command("m", new Uint8Array([1, 1, 0, 0, ...new Uint8Array(1024)]));
	assert.equal(none[0], 0);
	assert.equal(radio.loading(), 0);
	await radio.command("n", new Uint8Array());
	const nsec = Math.ceil(fixture.length / 4096);
	const image = new Uint8Array(nsec * 4096).fill(0xff); image.set(fixture);
	for (let s = 1; s < nsec; s++)
		for (let p = 0; p < 4; p++) assert.equal((await radio.command("m", new Uint8Array([1, s & 255, s >> 8, p, ...image.subarray(s * 4096 + p * 1024, s * 4096 + (p + 1) * 1024)])))[0], 1);
	assert.notEqual(radio.flag(), FLAG_MAGIC);
	assert.match(describeArea(await readArea(radio)), /broken|nothing/);
	// Out of order parts are refused.
	const bad = await radio.command("m", new Uint8Array([1, 0, 0, 1, ...new Uint8Array(1024)]));
	assert.equal(bad[0], 0);
	await writeMap(radio, fixture);
	assert.equal(radio.flag(), FLAG_MAGIC);
});

test("putting the old bytes back restores them exactly, mark sector included", async () => {
	const radio = simRadio();
	const old = new Uint8Array(MAP_SAVE_MAX).fill(0xff);
	for (let i = 0; i < 5000; i++) old[i] = (i * 37) & 0xff;
	old[FLAG_SECTOR * 4096] = 0xAB;			// an old, non-N2OK mark sector, restored as saved
	await radio.command("n", new Uint8Array());
	for (let s = 1; s < MAP_SAVE_SECTORS - 1; s++)
		for (let p = 0; p < 4; p++) await radio.command("p", new Uint8Array([1, s & 255, s >> 8, p, ...old.subarray(s * 4096 + p * 1024, s * 4096 + (p + 1) * 1024)]));
	for (let p = 0; p < 4; p++) await radio.command("p", new Uint8Array([1, 0, 0, p, ...old.subarray(p * 1024, (p + 1) * 1024)]));
	for (let p = 0; p < 4; p++) await radio.command("p", new Uint8Array([1, FLAG_SECTOR & 255, FLAG_SECTOR >> 8, p, ...old.subarray(FLAG_SECTOR * 4096 + p * 1024, FLAG_SECTOR * 4096 + (p + 1) * 1024)]));
	assert.ok(sameBytes(await readArea(radio), old));
	await writeMap(radio, fixture);
	assert.equal(radio.flag(), FLAG_MAGIC);
	const back = await putBack(radio, old);
	assert.equal(back.ok, true);
	assert.ok(sameBytes(await readArea(radio), old));
});

test("checkImage accepts 0xAF000 and rejects one byte more or a wrong magic", () => {
	checkImage(sized(fixture, MAP_MAX));
	assert.throws(() => checkImage(sized(fixture, MAP_MAX + 1)), /size|fit/);
	const bad = fixture.slice(); bad[0] ^= 1;
	assert.throws(() => checkImage(bad), MapError);
});

test("the host clock and timeout constants are the firmware's, and 9 s passes while 11 s aborts", async () => {
	const header = readFileSync(new URL("../../src/aprs_map.h", import.meta.url), "utf8");
	const tick = Number(header.match(/#define APRS_MAP_TICK_MS\s+(\d+)/)[1]);
	const ms = Number(header.match(/#define APRS_MAP_TIMEOUT_MS\s+(\d+)/)[1]);
	assert.equal(TICK_MS, tick);
	assert.equal(TIMEOUT_MS, ms);
	assert.equal(TIMEOUT_TICKS, tick * ms);

	const radio = simRadio();
	await radio.command("n", new Uint8Array());
	radio.setNow(9000);
	const okPart = await radio.command("m", new Uint8Array([1, 1, 0, 0, ...new Uint8Array(1024)]));
	assert.equal(okPart[0], 1);
	radio.setNow(9000 + 11000);			// 11 s since the last part: too long
	const late = await radio.command("m", new Uint8Array([1, 1, 0, 1, ...new Uint8Array(1024)]));
	assert.equal(late[0], 0);
	assert.equal(radio.loading(), 0);

	// The 32-bit tick wraps at about 51 s; a 9 s gap across the wrap still passes.
	const wrap = simRadio();
	wrap.setNow(Math.floor(0xFFFFF000 / TICK_MS));
	await wrap.command("n", new Uint8Array());
	wrap.setNow(Math.floor(0xFFFFF000 / TICK_MS) + 9000);
	const wrapped = await wrap.command("m", new Uint8Array([1, 1, 0, 0, ...new Uint8Array(1024)]));
	assert.equal(wrapped[0], 1);
});

test("trailing bytes past the header size are not uploaded", async () => {
	const radio = simRadio();
	const junk = new Uint8Array(fixture.length + 777);
	junk.set(fixture); for (let i = fixture.length; i < junk.length; i++) junk[i] = 0xA5;
	await writeMap(radio, junk);
	const area = await readArea(radio);
	assert.equal(area[fixture.length], 0xff);
	assert.equal(area[MAP_MAX - 1], 0xff);
});

// The Companion's saved-area file is the same raw area this module takes back: the Kotlin test writes
// exactly this fixture from a fake radio, and the web page's put-back must accept it byte for byte.
test("the Companion saved-area file is taken back byte for byte", async () => {
	const file = new Uint8Array(readFileSync(new URL("../../tests/data/n2mp_town_area.bin", import.meta.url)));
	assert.equal(file.length, MAP_SAVE_MAX);
	assert.match(describeArea(file), /^a street map \(/);
	const radio = simRadio();
	const r = await putBack(radio, file);
	assert.equal(r.ok, true);
	assert.ok(sameBytes(await readArea(radio), file));
});

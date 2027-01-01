// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// Checks tools/repeaters.html (the reading and packing part) in Node: node tools/test_repeaters.mjs [out.bin]
// The sample files in tests/repeaters are made up (no real repeaters).
import fs from 'node:fs'; import vm from 'node:vm'; import path from 'node:path'; import url from 'node:url';
const here = path.dirname(url.fileURLToPath(import.meta.url)), root = path.join(here, '..');
const html = fs.readFileSync(path.join(here, 'repeaters.html'), 'utf8');
const core = html.match(/<script id="core">([\s\S]*?)<\/script>/)[1];
const ctx = { module: { exports: {} } }; vm.createContext(ctx); vm.runInContext(core, ctx);
const R = ctx.module.exports;
let checks = 0, fails = 0;
const check = (c, m) => { checks++; if (!c) { fails++; console.log('FAIL ' + m); } else console.log('ok   ' + m); };
const rd = f => R.objects(f, fs.readFileSync(path.join(root, 'tests/repeaters', f), 'utf8'));
// RepeaterBook's CSV
let r = R.rows(rd('rb_sample.csv'), { split: true, tg: 9, ts: 2 });
const by = n => r.list.find(x => x.name.startsWith(n));
check(r.repeaterbook, 'RepeaterBook columns recognised');
check(r.skipped.band === 1 && r.skipped.offair === 1, `6 m left out, off-air left out (band ${r.skipped.band}, off ${r.skipped.offair})`);
check(by('ED7DMA').mode === 0 && by('ED7DMA').txTone === 719 && by('ED7DMA').rxTone === 0 && by('ED7DMA').wide === 0 && by('ED7DMA').tx === 145000000, 'FM: PL 71.9 to send, 12.5 kHz, input 145.000');
check(by('ED7DMB').mode === 1 && by('ED7DMB').cc === 1 && by('ED7DMB').ts === 2 && by('ED7DMB').tg === 9, 'DMR: CC1, slot 2 and TG 9 by default');
check(by('ED7DMC').mode === 8, 'D-STAR');
check(r.list.filter(x => x.name.startsWith('ED7DMD')).map(x => x.mode).join() === '0,6' && by('ED7DMD').name === 'ED7DMD', 'FM + Fusion: two entries, one name');
check(by('ED7DMG') && by('ED7DMG').mode === 7, 'M17, status Unknown kept');
// CHIRP
r = R.rows(rd('chirp_sample.csv'), {});
check(r.list[0].txTone === 1230 && r.list[0].rxTone === 0 && r.list[0].tx === 145012500 && r.list[0].wide === 0, 'CHIRP Tone: 123.0 to send, NFM, duplex -0.6');
check(r.list[1].txTone === 885 && r.list[1].rxTone === 885 && r.list[1].tx === 430600000, 'CHIRP TSQL: 88.5 both ways, -7.6');
check(r.list[2].txTone === (0x8000 | 0o47) && r.list[2].rxTone === (0x8000 | 0x4000 | 0o47), 'CHIRP DTCS 047 NR: normal out, inverted in');
// CHIRP Cross rows: the tones each way are kept, not dropped (the arrow is transmit then receive)
r = R.rows(rd('chirp_cross_sample.csv'), {});
check(r.list.length === 4, 'four cross rows read');
check(r.list[0].txTone === 1000 && r.list[0].rxTone === 885, 'CHIRP Cross Tone->Tone: 100.0 out, 88.5 in');
check(r.list[1].txTone === (0x8000 | 0o47) && r.list[1].rxTone === 0, 'CHIRP Cross DTCS->: DCS out, no in');
check(r.list[2].txTone === 1000 && r.list[2].rxTone === (0x8000 | 0x4000 | 0o47), 'CHIRP Cross Tone->DTCS: CTCSS out, inverted DCS in');
check(r.list[3].txTone === (0x8000 | 0o23) && r.list[3].rxTone === (0x8000 | 0o47), 'CHIRP Cross DTCS->DTCS: each code its own');
// Anytone
r = R.rows(rd('anytone_sample.csv'), {});
check(r.list[0].mode === 1 && r.list[0].cc === 3 && r.list[0].ts === 1 && r.list[0].tg === 214, 'Anytone DMR: CC3, slot 1, TG 214');
check(r.list[1].mode === 0 && r.list[1].txTone === (0x8000 | 0o754) && r.list[1].wide === 1, 'Anytone analog: DCS 754 to send, 25K');
// tones, position, distance
check(R.tone('D023N') === (0x8000 | 0o23) && R.tone('023I') === (0x8000 | 0x4000 | 0o23) && R.tone('88.5') === 885 && R.tone('Off') === 0, 'tone forms');
const p = R.position('IM76HM'); check(Math.abs(p[0] - 36.52) < 0.03 && Math.abs(p[1] + 5.375) < 0.05, 'locator IM76HM');
// the image: all three files, nearest first from Cadiz
const all = [].concat(R.rows(rd('rb_sample.csv'), { split: true }).list, R.rows(rd('chirp_sample.csv'), {}).list, R.rows(rd('anytone_sample.csv'), {}).list);
const near = R.nearest(all, [36.53, -6.29], 4010);
check(near[0].name.startsWith('ED7DMA'), 'nearest first: ' + near[0].name);
const im = R.image(near, 48), v = new DataView(im.bytes.buffer);
check(String.fromCharCode(...im.bytes.slice(0, 4)) === 'WXRP' && im.bytes[8] === 48 && (im.bytes[4] | im.bytes[5] << 8) === near.length, 'header WXRP, 48-byte records, count ' + near.length);
const o = 4096 + 48 * near.findIndex(x => x.name === 'ED7DMB');
check(im.bytes[o + 27] === 1 && (im.bytes[o + 28] & 15) === 1 && (im.bytes[o + 28] & 0x10) && v.getUint32(o + 30, true) === 9 && v.getUint32(o + 14, true) === 438425000 && v.getInt32(o + 40, true) === 3668500, 'a DMR record as chans.h lays it out');
const im32 = R.image(near, 32); check(im32.bytes[8] === 32 && new DataView(im32.bytes.buffer).getUint32(4096, true) === near[0].rx, 'classic 32-byte records');
const f = R.frame('Q', new Uint8Array([1, 0, 2])); check(f[0] === 0xAB && f[1] === 0xCD && f[2] === 81 && f[3] === 3 && f[8] === ((81 + 3 + 1 + 2) & 255), 'PC-link frame and checksum');
if (process.argv[2]) fs.writeFileSync(process.argv[2], im.bytes);
console.log(`${checks} checks, ${fails} failed`); process.exit(fails ? 1 : 0);

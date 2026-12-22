const { chromium } = require('playwright');
(async () => {
  const browser = await chromium.launch({ executablePath: '/usr/bin/google-chrome', args: ['--no-sandbox'] });
  const page = await browser.newPage(); const errs = []; page.on('pageerror', e => errs.push(e.message));
  await page.goto('file://' + process.argv[2]);
  await page.evaluate(() => { localStorage.clear(); });
  await page.reload();
  await page.selectOption('#zMode', 'add');
  await page.setInputFiles('#zFile', [__dirname + '/chirp.csv']);
  await page.waitForTimeout(500);
  console.log('chirp:', await page.$eval('#zSt', e => e.textContent));
  await page.setInputFiles('#zFile', [__dirname + '/gmrs.csv']);
  await page.waitForTimeout(500);
  console.log('gmrs:', await page.$eval('#zSt', e => e.textContent));
  const res = await page.evaluate(() => {
    RXG[0] = { name: "BM", tg: "91, 3100, 9990" }; rxgSave();
    Z[0].ch[0].rxg = 1; Z[0].ch[3].sq = 4; Z[0].ch[3].pw = 1;
    const pk = zPack(); const get = (o, n) => pk.img.slice(o, o + n);
    const back = zUnpack(get);
    return { chans: back[0].ch.map(c => [c.name, c.rx, c.tx, c.mode, c.rt, c.tt, c.sq, c.pw, c.rxg].join("|")), rxg: RXG[0] };
  });
  console.log(res.chans.join('\n')); console.log('rxg back:', JSON.stringify(res.rxg));
  console.log('page errors:', errs.length ? errs : 'none');
  await browser.close();
})().catch(e => { console.error('TEST ERROR', e.message); process.exit(2); });

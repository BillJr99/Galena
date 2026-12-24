// Two WaveX pages and one cable, in a real Chrome (Playwright): page A connects its PC link (Live on), the user goes to
// page B in another window and installs. Windows opens a port once only, so B gets it only if A lets go.
//   node tests/two_pages/run.js <page A .html> [<page B .html>]
const { chromium } = require('playwright');
const file = process.argv[2], fileB = process.argv[3] || process.argv[2];
(async () => {
  const browser = await chromium.launch({ executablePath: '/usr/bin/google-chrome', args: ['--no-sandbox'] });
  const ctx = await browser.newContext();
  let holder = null, open = false;                         // which page has the cable open, as Windows would know it
  // sweep app: 'open' is the cable itself, so a second open on the SAME page loses too
  await ctx.exposeBinding('__osOpen', ({ page }) => { if (open || (holder && holder !== page)) return false; holder = page; open = true; return true; });
  await ctx.exposeBinding('__osClose', ({ page }) => { if (holder === page) { holder = null; open = false; } return true; });
  await ctx.addInitScript({ path: __dirname + '/mock.js' });
  const url = 'file://' + file;
  const A = await ctx.newPage(); await A.goto(url);
  // page A: the PC link, connected, Live on (its default)
  await A.click('#pcConnect');
  await A.waitForFunction(() => /Connected|Read from the radio/.test(document.getElementById('pcSt').textContent), null, { timeout: 15000 });
  await A.waitForTimeout(2500);
  const heldByA = holder === A;
  // the user goes to another window: page B, the installer
  const B = await ctx.newPage(); await B.goto('file://' + fileB);
  await A.evaluate(() => { window.__focused = false; window.dispatchEvent(new Event('blur')); });
  await B.evaluate(() => { const a = document.getElementById('agree'); if (!a.checked) a.click(); });
  await B.click('#btnGo');
  await B.waitForFunction(() => { const t = document.getElementById('st').textContent; return t && !/Looking for the radio/.test(t) && document.getElementById('btnGo').disabled === false; }, null, { timeout: 40000 }).catch(() => {});
  const st = await B.evaluate(() => document.getElementById('st').textContent);
  const log = await B.evaluate(() => document.getElementById('log').textContent);
  console.log('page A held the cable while Live ran:', heldByA);
  console.log('installer in the other window: port opened =', /port open/.test(log));
  console.log('installer status:', st.slice(0, 110));
  // and back: page A gets the focus again, its Live view carries on
  await A.evaluate(() => { window.__focused = true; window.dispatchEvent(new Event('focus')); });
  await A.waitForTimeout(3000);
  console.log('back on page A, Live has the cable again:', holder === A);
  await browser.close();
})().catch(e => { console.error('TEST ERROR', e.message); process.exit(2); });

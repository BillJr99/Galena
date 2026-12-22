// Practice restore on the backup page (no radio): the page's own SimLink. node run.js <backup.html> <backup.bin>
const { chromium } = require('playwright');
(async () => {
  const browser = await chromium.launch({ executablePath: '/usr/bin/google-chrome', args: ['--no-sandbox'] });
  const page = await browser.newPage();
  const errs = []; page.on('pageerror', e => errs.push(e.message));
  await page.goto('file://' + process.argv[2]);
  await page.setInputFiles('#rsFile', process.argv[3]);
  await page.waitForFunction(() => /Ready/.test(document.getElementById('rsSt').textContent), null, { timeout: 5000 });
  console.log('file:', await page.$eval('#rsSt', e => e.textContent));
  await page.click('#btnRsSim');
  await page.waitForFunction(() => /finished|went wrong|another radio|Stopped/.test(document.getElementById('rsSt').textContent), null, { timeout: 120000 });
  console.log('result:', await page.$eval('#rsSt', e => e.textContent));
  const log = await page.$eval('#log', e => e.textContent);
  console.log(log.split('\n').filter(l => /restore|calibration|error/.test(l)).slice(-5).join('\n'));
  // the firmware picker message for a backup on the install page is checked separately
  console.log('page errors:', errs.length ? errs : 'none');
  await browser.close();
})().catch(e => { console.error('TEST ERROR', e.message); process.exit(2); });

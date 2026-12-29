// SPDX-License-Identifier: Apache-2.0
// Node + playwright. Run against fresh simulators, this selects and restarts 1-1.
// node tools/sim/check_glass.js http://127.0.0.1:8486/ http://127.0.0.1:8501/
'use strict';
const assert = require('node:assert/strict');
const { chromium } = require('playwright');

async function layout(page, name) {
  const toggle = page.locator('button[data-layout="' + name + '"]');
  await toggle.click();
  assert.equal(await toggle.getAttribute('aria-pressed'), 'true');
  // Wait for the jump button to settle, including any position transition.
  await page.locator('.controls [data-bit="4"]').first().click({ trial: true });
  const screens = await page.locator('.screen').evaluateAll(elements => elements.map(screen => {
    const bounds = screen.querySelector('canvas').getBoundingClientRect();
    return [1, 4, 2].map(id => {
      const button = screen.querySelector('.controls [data-bit="' + id + '"]');
      const r = button.getBoundingClientRect();
      if (!r.width || !r.height || r.left < bounds.left || r.top < bounds.top ||
          r.right > bounds.right || r.bottom > bounds.bottom) throw Error('Control outside canvas: ' + id);
      return { id, x: r.x + r.width / 2, y: r.y + r.height / 2, left: r.left, right: r.right };
    });
  }));
  assert.equal(screens.length, await page.locator('canvas').count());
  for (const [left, jump, right] of screens) {
    assert(left.right < jump.left && jump.right < right.left, 'Need empty space between hit areas');
    assert(Math.abs(left.y - right.y) < 2, 'Uneven directions');
    assert(name === 'triangle' ? jump.y < left.y - 2 : Math.abs(jump.y - left.y) < 2, name);
  }
  return screens[0];
}

async function mailHandoff(page, n) {
  const key = page.keyboard;
  const mail = async (armed, pos) => page.waitForFunction(async ([armed, pos]) => {
    const m = (await (await fetch('/api/v1/state')).json()).mail;
    return m && m.armed === armed && m.pos[0] === pos && !m.flight[0] &&
      m.net.every((charge, i) => charge === (armed & (1 << i) ? m.net_ticks : 0));
  }, [armed, pos], { polling: 30, timeout: 3500 });
  await page.locator('#levels button[aria-label^="2-1"]').click();
  await page.locator('#levels button[aria-label^="2-1"][aria-pressed=true]').waitFor();
  await key.down(n === 1 ? 'i' : 'ArrowUp');
  await key.down('w');
  await mail(3, 1);
  await page.evaluate(() => window.dispatchEvent(new Event('blur')));
  await mail(0, 1);
  await key.up('w');
  await key.up(n === 1 ? 'i' : 'ArrowUp');
  if (n === 1) {
    // Hold the first net while switching to P2, then switch back to send.
    for (const armed of [1, 3]) {
      await key.down('w');
      await mail(armed, 1);
      await page.waitForFunction(bits => state.mail.net.slice(0, bits === 1 ? 1 : 2)
        .every(charge => charge === state.mail.net_ticks), armed);
      await key.press(armed === 1 ? 'Tab' : 'Digit1');
      await key.up('w');
      await page.locator('#seats button[aria-pressed=true]:nth-child(' + (armed === 1 ? 2 : 1) + ')').waitFor();
    }
  } else {
    await key.down('ArrowUp');
  }
  await key.down('w');
  await mail(3, 1);
  await key.up('w');
  if (n === 1) await key.press('Tab');
  await mail(2, 2);
  if (n > 1) await key.up('ArrowUp');
  await page.locator('#levels button').first().click();
  await page.locator('#levels button:first-child[aria-pressed=true]').waitFor();
}

async function check(page, url) {
  page.setDefaultTimeout(8000);
  await page.goto(url);
  await page.locator('#levels button[aria-pressed=true]:enabled').waitFor();
  await page.locator('#levels button').first().click();
  await page.locator('#levels button:first-child[aria-pressed=true]').waitFor();
  const session = await page.context().newCDPSession(page);
  const touch = (type, ...points) => session.send('Input.dispatchTouchEvent', {
    type, touchPoints: points.map(({ id, x, y }) => ({ id, x, y }))
  });
  // Each Chromium contact is tracked by id. Check that other seats stay idle too.
  const held = async (expected, seat = 0) => {
    const masks = await page.locator('.screen .controls').evaluateAll(sets => sets.map(set =>
      [...set.querySelectorAll('.down')].reduce((n, b) => n | Number(b.dataset.bit), 0)));
    assert.deepEqual(masks, masks.map((_, i) => i === seat ? expected : 0), 'Unexpected touch state: ' + masks);
  };
  const [left, jump, right] = await layout(page, 'triangle');
  const gap = { id: 1, x: (left.right + jump.left) / 2, y: left.y };
  await touch('touchStart', gap);
  await touch('touchMove', left);
  await held(0);
  await touch('touchEnd');

  await touch('touchStart', left);
  await held(1);
  await touch('touchMove', { ...jump, id: left.id });
  await held(1);
  await touch('touchCancel');
  await held(0);

  await touch('touchStart', left);
  await touch('touchStart', left, right);
  await held(1);
  await touch('touchEnd', right);
  await held(1);
  await touch('touchStart', left, jump);
  await held(5);
  // This label comes from the rendered native frame, not the pressed CSS class.
  await page.waitForFunction(() => document.querySelector('#seats button small, section .action')?.textContent === '起跳');
  await touch('touchEnd', jump);
  await held(1);
  await touch('touchEnd');
  await held(0);

  await touch('touchStart', left);
  const [, middle, east] = await layout(page, 'row');
  await held(0);
  await touch('touchEnd');
  await touch('touchStart', east, middle);
  await held(6);
  await touch('touchEnd', east);
  await held(4);
  await page.evaluate(() => window.dispatchEvent(new Event('blur')));
  await held(0);
  await touch('touchEnd');
  const n = await page.locator('canvas').count();
  if (n === 1) {
    // A failed frame clears local holds. The next connection also has to stop
    // the native player, even though its original pointer is still down.
    await touch('touchStart', left);
    await held(1);
    await page.route('**/api/v1/frame', route => route.abort(), { times: 1 });
    await page.locator('#overlay').waitFor({ state: 'visible' });
    await held(0);
    const reset = await page.waitForRequest(req => req.url().endsWith('/input')
      && req.postDataJSON().actions.some(action => action.code === 32));
    assert.ok((await reset.response()).ok());
    await page.locator('#overlay').waitFor({ state: 'hidden' });
    await touch('touchEnd');
  }
  for (let seat = 1; seat < n; seat++) {
    const r = await page.locator('.controls [data-bit="4"]').nth(seat).boundingBox();
    await touch('touchStart', { id: 4, x: r.x + r.width / 2, y: r.y + r.height / 2 });
    await held(4, seat);
    await page.waitForFunction(i => document.querySelectorAll('section .action')[i].textContent === '起跳', seat);
    await touch('touchEnd');
    await held(0);
  }
  // Run off a real two-contact chord and land past the first creek in 1-1.
  await page.locator('#reset:enabled').click();
  const at = x => page.waitForFunction(async x => {
    const s = await (await fetch('/api/v1/state')).json();
    return s.players[0].x >= x;
  }, x, { polling: 30, timeout: 3000 });
  await page.waitForFunction(() => document.querySelector('#seats button small, section .action')?.textContent === '待命');
  await touch('touchStart', east);
  await at(139);
  await touch('touchStart', east, middle);
  await at(282);
  await touch('touchEnd');
  await held(0);
  await page.waitForFunction(async () => {
    const s = await (await fetch('/api/v1/state')).json();
    return (s.crossed & 1) && s.players[0].x > 266;
  }, null, { polling: 60, timeout: 3000 });
  await page.reload();
  await page.locator('[data-layout="row"][aria-pressed=true]').waitFor();
  await layout(page, 'triangle');
  await page.locator('#reset:enabled').click();
  await mailHandoff(page, n);
  console.log('PASS', url, n, 'screen(s), layout + reload, touch, jump, cancel, blur, creek, mail,',
    n === 1 ? 'reconnect' : 'independent seats');
}

async function main(urls) {
  assert(urls.length, 'Provide at least one Play, Duo or Six simulator URL');
  const browser = await chromium.launch({ channel: process.platform === 'win32' ? 'msedge' : undefined });
  try {
    for (const url of urls) {
      const page = await browser.newPage({ hasTouch: true, viewport: { width: 1280, height: 900 } });
      await check(page, url);
      await page.close();
    }
  } finally {
    await browser.close();
  }
}
main(process.argv.slice(2)).catch(error => { console.error(error); process.exitCode = 1; });

// SPDX-License-Identifier: Apache-2.0
// Node + playwright. Run against fresh simulators, this selects and restarts 1-1.
// node tools/sim/check_glass.js http://127.0.0.1:8486/ http://127.0.0.1:8501/
'use strict';
const assert = require('node:assert/strict');
const { chromium } = require('playwright');

async function layout(page) {
  await page.locator('.controls [data-corner="left"]').first().click({ trial: true });
  const screens = await page.locator('.screen').evaluateAll(elements => elements.map(screen => {
    const bounds = screen.querySelector('canvas').getBoundingClientRect();
    const selectors = ['[data-bit="1"]', '[data-bit="2"]', '[data-corner="left"]', '[data-corner="right"]'];
    if (screen.querySelectorAll('.controls [data-bit="4"]').length !== 2) throw Error('Expected two jump buttons');
    return selectors.map((selector, index) => {
      const button = screen.querySelector('.controls ' + selector);
      const r = button.getBoundingClientRect();
      const edges = [[2,478],[478,478],[2,2],[478,2]];
      const insets = [[115,355],[365,355],[141,236],[339,236]];
      if (index>=2) {
        const gap=document.elementFromPoint(bounds.left+edges[index][0]*bounds.width/480,
          bounds.top+245*bounds.height/480);
        if (gap?.closest('.controls button')) throw Error('Control reaches below the jump area');
      }
      for (const [px,py] of [edges[index],insets[index]]) {
        const hit=document.elementFromPoint(bounds.left+px*bounds.width/480,bounds.top+py*bounds.height/480);
        if (hit?.closest('button')!==button) throw Error('Missed corner: '+[index,px,py]);
      }
      if (!r.width || !r.height || r.left < bounds.left || r.top < bounds.top ||
          r.right > bounds.right || r.bottom > bounds.bottom) throw Error('Control outside canvas: ' + selector);
      const x = r.x + r.width / 2, y = r.y + r.height / 2, scale = 480 / bounds.width;
      return { id: index + 1, x, y, cx: (x - bounds.x) * scale, cy: (y - bounds.y) * scale, size: r.width * scale };
    });
  }));
  assert.equal(screens.length, await page.locator('canvas').count());
  for (const screen of screens) {
    const expected = [[62.4, 429.6, 91.2], [417.6, 429.6, 91.2], [52, 50, 98], [428, 50, 98]];
    screen.forEach(({ cx, cy, size }, i) => {
      const [x, y, diameter] = expected[i];
      assert.ok(Math.abs(cx - x) < 1 && Math.abs(cy - y) < 1 && Math.abs(size - diameter) < 1,
        'Touch area drift ' + JSON.stringify(screen[i]));
    });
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

// Solo Host only. Check both the room tag and the actual touch targets on a
// narrow viewport. Sorting crates can reach y=421 on the recovery conveyor.
async function smallScreen(page) {
  const desktop = page.viewportSize();
  await page.setViewportSize({ width: 375, height: 812 });
  const levels = page.locator('#levels button');
  const counts = page.locator('#counts button');
  await counts.last().click();
  await page.waitForFunction(() => state.count === 6 && !pending);
  for (let level = 1; level <= 16; ++level) {
    const tag = Math.ceil(level / 4) + '-' + (1 + (level - 1) % 4);
    await levels.nth(level - 1).click();
    await page.waitForFunction(id => state.level === id && !pending, level);
    assert.ok(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth), tag);
    await page.keyboard.press('p');
    await page.waitForFunction(() => state.phase === 'paused');
    assert.ok((await page.locator('#overlay span').innerText()).includes(tag), tag);
    const screen = await page.locator('canvas').boundingBox();
    await page.locator('canvas').click({position:{x:screen.width*328/480,y:screen.height*403/480}});
    await page.waitForFunction(() => state.phase === 'playing');
    await page.locator('canvas').scrollIntoViewIfNeeded();
    const signs = await page.locator('.controls button:visible .sign').evaluateAll(nodes => {
      const canvas = document.querySelector('canvas').getBoundingClientRect();
      return nodes.map(node => {
        const r = node.getBoundingClientRect(), button = node.closest('button');
        const hit = document.elementFromPoint(r.x + r.width / 2, r.y + r.height / 2);
        return { top: (r.top - canvas.top) * 480 / canvas.height, hit: hit === button,
          corner: button.dataset.corner };
      });
    });
    assert.equal(signs.length, level === 9 ? 2 : 4, tag);
    assert.deepEqual(signs.filter(s => s.corner).map(s => s.corner), ['left', 'right'], tag);
    for (const sign of signs) {
      assert.ok(sign.hit, tag + JSON.stringify(sign));
      if (sign.corner) assert.ok(sign.top < 50, tag);
      else if (level === 14) assert.ok(sign.top > 421, tag);
    }
  }
  await levels.first().click();
  await page.waitForFunction(() => state.level === 1 && !pending);
  await counts.first().click();
  await page.waitForFunction(() => state.count === 2 && !pending);
  await page.setViewportSize(desktop);
}

async function check(page, url) {
  page.setDefaultTimeout(8000);
  await page.goto(url);
  await page.locator('#levels button[aria-pressed=true]:enabled').waitFor();
  const modes=page.locator('#helpLevels button');
  assert.equal(await modes.count(),3);
  assert.equal(await page.locator('#helpLevels [aria-pressed=true]').innerText(),'目标');
  await page.locator('#levels button').nth(2).click();
  await page.locator('#levels button:nth-child(3)[aria-pressed=true]').waitFor();
  await page.waitForFunction(()=>/码头|出口还锁着/.test(document.querySelector('#tip').innerText));
  await modes.nth(1).click();
  await page.waitForFunction(()=>document.querySelector('#tip').innerText.includes('另一岸'));
  await modes.last().click();
  await page.waitForFunction(()=>!document.querySelector('#tip').innerText.includes('另一岸'));
  await modes.first().click();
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
  const [left, right, upperLeft, upperRight] = await layout(page);
  // Run and jump from well below the arrow, near the screen midline.
  const lowJump = { ...upperRight, y: upperRight.y + 170 * upperRight.size / 98 };
  const n = await page.locator('canvas').count();
  const gap = { id: 1, x: (left.x + right.x) / 2, y: left.y };
  await touch('touchStart', gap);
  await touch('touchMove', left);
  await held(0);
  if (n === 1) await page.waitForFunction(() => !pending && !state.players[0].keys && !state.players[0].vy);
  await touch('touchEnd');

  await touch('touchStart', left);
  await held(1);
  await touch('touchMove', { ...upperLeft, id: left.id });
  await held(1);
  await touch('touchCancel');
  await held(0);

  await touch('touchStart', left);
  await touch('touchStart', left, right);
  await held(1);
  await touch('touchEnd', right);
  await held(1);
  await touch('touchStart', left, lowJump);
  await held(5);
  // This label comes from the rendered native frame, not the pressed CSS class.
  await page.waitForFunction(() => document.querySelector('#seats button small, section .action')?.textContent === '起跳');
  await touch('touchEnd', lowJump);
  await held(1);
  await touch('touchEnd');
  await held(0);

  // Trade hands on the jump key. A surviving finger keeps the native key down.
  for (const [first, second] of [[upperLeft, upperRight], [upperRight, upperLeft]]) {
    await touch('touchStart', first);
    await held(4);
    assert.equal(await page.locator('.controls [data-corner].down').count(), 1);
    await touch('touchStart', first, second);
    assert.equal(await page.locator('.controls [data-corner].down').count(), 2);
    await touch('touchEnd', first);
    await held(4);
    assert.equal(await page.locator('.controls [data-corner].down').getAttribute('data-corner'),
      second === upperLeft ? 'left' : 'right');
    if (n === 1) await page.waitForFunction(() => !pending && state.players[0].keys === 4);
    await touch('touchEnd');
    await held(0);
    if (n === 1) await page.waitForFunction(() => !pending && state.players[0].keys === 0);
  }
  await touch('touchStart', right, upperLeft);
  await held(6);
  await touch('touchEnd', right);
  await held(4);
  await page.evaluate(() => window.dispatchEvent(new Event('blur')));
  await held(0);
  await touch('touchEnd');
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
    const r = await page.locator('.screen').nth(seat).locator('.controls [data-bit="4"]').nth(seat % 2).boundingBox();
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
  await touch('touchStart', right);
  await at(139);
  await touch('touchStart', right, upperLeft);
  await at(282);
  await touch('touchEnd');
  await held(0);
  await page.waitForFunction(async () => {
    const s = await (await fetch('/api/v1/state')).json();
    return (s.crossed & 1) && s.players[0].x > 266;
  }, null, { polling: 60, timeout: 3000 });
  // A player upgrading with the former layout preference must get both corners.
  await page.evaluate(() => localStorage.setItem('snap_jump.padLayout', 'row'));
  await page.reload();
  await page.locator('#levels button[aria-pressed=true]:enabled').waitFor();
  await layout(page);
  await page.locator('#reset:enabled').click();
  await mailHandoff(page, n);
  if (n === 1) await smallScreen(page);
  console.log('PASS', url, n, 'screen(s), two corners + reload, touch, hand swap, cancel, blur, creek, mail,',
    n === 1 ? 'reconnect, 16 narrow rooms, six seats, sorter clearance' : 'independent seats');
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

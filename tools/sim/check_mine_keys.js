// SPDX-License-Identifier: Apache-2.0
// node tools/sim/check_mine_keys.js http://127.0.0.1:8491/ [--delay-ms 150]
// One attempt on the current network profile. Leaves the room waiting at 3-3.
'use strict';
const assert = require('node:assert/strict');
const { setTimeout: wait } = require('node:timers/promises');
const { chromium } = require('playwright');

const bindings = [
  ['a', 'd', 'w'], ['ArrowLeft', 'ArrowRight', 'ArrowUp'], ['j', 'l', 'i'],
  ['f', 'h', 't'], ['z', 'c', 'x'], ['v', 'n', 'b']
];

async function selectMine(page) {
  const stage = page.locator('#levels button').filter({ hasText: '3-3' });
  assert.equal(await stage.textContent(), '3-3');
  const [reply] = await Promise.all([
    page.waitForResponse(r => r.url().endsWith('/control') && r.request().method() === 'POST'
      && r.request().postDataJSON().code === 93),
    stage.click()
  ]);
  assert.ok(reply.ok(), '3-3 selection failed');
  // Even if already on 3-3, wait for every canvas to show a fresh idle frame.
  const seq = await page.evaluate(() => Math.max(...views.map(v => v.state.seq)));
  await page.waitForFunction(seq => ready() && views.every(({ state: s }) =>
    s.seq > seq && s.level === 11 && s.phase === 'playing' && !s.demo && !s.retry &&
    s.mine.section === 1 && s.mine.step === 0), seq);
}

async function play(page, count, delayMs) {
  const seats = Array.from({ length: count }, () => ({
    section: 1, beat: 0, handoffs: 0, jumps: [0, 0, 0], pedals: [0, 0, 0]
  }));
  const taps = [];
  let tapError;
  const deadline = performance.now() + 60000;
  await page.keyboard.press('d', { delay: 72 });
  try {
    while (performance.now() < deadline) {
      // Read the last frame actually drawn on each screen. A guest never
      // schedules a key from the host's earlier view of the approaching beat.
      const frames = await page.evaluate(() => views.map(({ state: s }, i) => ({
        seat: i + 1, seq: s.seq, phase: s.phase, cleared: s.cleared, retry: s.retry,
        section: s.mine.section, order: s.mine.order, step: s.mine.step, beat: s.mine.beat,
        due: s.mine.due, cue: s.mine.cue, action: s.mine.action[i],
        crash: s.retry ? s.mine : undefined
      })));
      const hit = frames.find(s => s.retry);
      if (hit) throw Error('First collision ' + JSON.stringify({ hit, delayMs, seats }));
      if (tapError) throw tapError;
      if (frames.every(s => s.phase === 'won')) {
        assert.ok(frames.every(s => (s.cleared & (1 << 10)) && s.cleared === frames[0].cleared),
          '3-3 completion marks differ or are missing');
        for (const [i, p] of seats.entries()) {
          assert.equal(p.section, 3, 'P' + (i + 1) + ' missed the last section');
          assert.deepEqual(p.jumps, [2, 3, 4], 'P' + (i + 1) + ' missing jumps');
          assert.deepEqual(p.pedals, [3, 4, 5], 'P' + (i + 1) + ' missing pedals');
          assert.equal(p.handoffs, 18, 'P' + (i + 1) + ' missed a handoff');
        }
        return { players: count, delayMs, cleared: frames[0].cleared, sections: 3,
          jumps: count * 9, pedals: count * 12, handoffsPerSeat: seats.map(p => p.handoffs) };
      }

      const now = performance.now();
      await Promise.all(frames.map(async (s, i) => {
        const p = seats[i];
        const changed = s.section !== p.section;
        if (p.held && (changed || s.step >= p.releaseStep)) {
          await page.keyboard.up(p.held);
          p.held = null;
        }
        if (changed) {
          assert.equal(s.section, p.section + 1, 'P' + s.seat + ' skipped a section');
          const order = Array.from({ length: count }, (_, seat) => seat);
          for (let j = 1; j < s.section; j++) order.unshift(order.pop());
          assert.deepEqual(s.order, order, 'P' + s.seat + ' sees wrong leader');
          p.section = s.section;
          p.beat = 0;
          p.pending = null;
        }
        if (!s.step || s.phase !== 'playing') return;
        const jump = s.action >= 3;
        if (s.action && s.beat > p.beat && s.due <= s.cue) {
          p.beat = s.beat;
          p.pending = { at: now + delayMs, jump, key: bindings[i][jump ? 2 : s.action - 1] };
        }
        if (!p.pending || now < p.pending.at) return;
        const press = p.pending;
        p.pending = null;
        // Count only adjacent pedal-to-jump or jump-to-pedal changes within
        // one section. The automatic run-up between lamps is a rest.
        if (p.lastSection === s.section && p.lastBeat + 1 === s.beat && p.lastJump !== press.jump) p.handoffs++;
        p.lastSection = s.section;
        p.lastBeat = s.beat;
        p.lastJump = press.jump;
        if (press.jump) {
          // A 72 ms tap must not block another screen's reaction timer.
          p.jumps[s.section - 1]++;
          taps.push(page.keyboard.press(press.key, { delay: 72 }).catch(e => { tapError = e; }));
        } else {
          p.pedals[s.section - 1]++;
          p.held = press.key;
          p.releaseStep = s.step + s.due + 9;
          await page.keyboard.down(p.held);
        }
      }));
      await wait(5);
    }
    throw Error('Timed out waiting for all seats to finish 3-3');
  } finally {
    await Promise.all([...taps, ...seats.filter(s => s.held).map(s => page.keyboard.up(s.held))]);
  }
}

async function main(args) {
  const [url, flag, value] = args;
  const delayMs = flag === undefined ? 150 : Number(value);
  assert.ok(url && (args.length === 1 || (args.length === 3 && flag === '--delay-ms'))
    && Number.isFinite(delayMs) && delayMs >= 0, 'Usage: node check_mine_keys.js URL [--delay-ms 150]');
  const browser = await chromium.launch({ channel: process.platform === 'win32' ? 'msedge' : undefined });
  try {
    const page = await browser.newPage({ viewport: { width: 1280, height: 900 } });
    page.setDefaultTimeout(10000);
    await page.goto(url);
    await page.waitForFunction(() => ready());
    const count = await page.evaluate(() => views.length);
    assert.ok(count === 2 || count === 6, 'Open a Duo or Six room');
    await selectMine(page);
    let result;
    try {
      result = await play(page, count, delayMs);
    } finally {
      await selectMine(page);
    }
    console.log('PASS', url, JSON.stringify(result));
  } finally {
    await browser.close();
  }
}

main(process.argv.slice(2)).catch(error => { console.error(error); process.exitCode = 1; });

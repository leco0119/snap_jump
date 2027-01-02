// SPDX-License-Identifier: Apache-2.0
// Run on a separate idle Play.cmd instance. This test selects levels and changes team size.
'use strict';
const assert = require('node:assert/strict');
const { setTimeout: wait } = require('node:timers/promises');
const { chromium } = require('playwright');

async function play(page, level, seat, { trial = false, handoff = false, rescue = false, first = false } = {}) {
  await page.waitForFunction(([l, i]) => state.level === l && state.mine.practice &&
    state.mine.step === 0 && state.active === i, [level, seat]);
  const press = key => page.keyboard.press(key, { delay: 45 });
  await press('a');
  let last = '', held = '', jumps = 0, stops = 0, stalled = false, returned = false;
  let hooked = false, saved = false, holding = false, released = false;
  async function lean(key = '') {
    if (held) await page.keyboard.up(held);
    held = key;
    if (key) await page.keyboard.down(key);
  }

  const gates = new Set(), caught = new Set();
  const deadline = Date.now() + 145000;
  while (Date.now() < deadline) {
    // Read the same native frame as the controller. Send only the active player's keys.
    const s = await page.evaluate(() => ({
      m: state.mine, retry: state.retry, phase: state.phase, active: state.active,
      cleared: state.cleared, task: document.querySelector('#task').innerText
    }));
    assert.equal(s.active, seat);
    assert.equal(s.retry, 0, JSON.stringify(s));
    if (s.phase === 'won') {
      await lean();
      assert.equal(s.cleared & (1 << (level - 1)), 0, 'practice awarded a mark');
      assert.equal(jumps, level === 10 ? 2 : 5);
      assert.equal(gates.size,level===10?0:2);
      assert.equal(caught.size,gates.size);
      if(level===12)assert.equal(s.m.flips,first?1:0);
      assert.equal(stops, level === 10 ? 2 : 0);
      assert.equal(stalled, trial);
      assert.equal(returned, handoff);
      assert.equal(holding && released, handoff);
      assert.equal(hooked && saved, rescue);
      console.log({ level, count:s.m.order.length, player: seat + 1, jumps, stops, stalled, returned, saved, gates:gates.size, order:s.m.order });
      return;
    }
    const { section, beat, due, action, cue, lesson, hung, resuming, waiting } = s.m;
    const id = section + '-' + beat;
    const a = action[seat];
    if (s.m.transfer) {
      if (!gates.has(section)) {
        await lean();
        gates.add(section);
        assert.match(s.task,/接钩/);
      }
      const k = s.m.link[seat];
      const waitForTap = section===1 && first && !caught.has(section);
      if ((k&3) && !waitForTap) {
        const target = k&1 ? 'a':'d';
        if (held!==target) await lean(target);
      } else if ((s.m.pull & (1<<seat)) && !caught.has(section)) {
        await lean();
        await press('Space');
        caught.add(section);
      }
      await wait(20);
      continue;
    }
    if (hung && !resuming && !hooked) {
      assert.ok(rescue && hung === 2, 'unexpected hook');
      await lean('a');
      hooked = true;
    } else if (resuming && !saved) {
      // No second keydown: a continuous hold must survive all three lights.
      assert.equal(held, 'a');
      saved = true;
    } else if (!hung) {
      if (last !== id && held) await lean();
      if (trial && lesson && !stalled) {
        assert.equal(s.m.step, 163);
        await lean('d');
        stalled = true;
        last = id;
      }
      if (handoff && lesson && !returned) {
        assert.equal(s.m.step, 220);
        assert.match(await page.locator('#tip').innerText(), /按住 ← 帮 2 号起跳/);
        assert.equal(await page.locator('.controls button.look').getAttribute('data-bit'), '1');
        await lean('d');
        await page.waitForFunction(() => state.mine.lesson && state.mine.press[0] === 6 &&
          state.mine.lean[0] === 2, null, { timeout: 2000 });
        assert.equal(await page.locator('#relay b').innerText(), '0/6');
        await page.locator('#speed').click();
        await page.waitForFunction(() => state.mine.slow);
        assert.equal(await page.evaluate(() => state.mine.step), 220);
        await lean('a');
        returned = true;
        last = id;
      }
      if (returned && section === 2 && !lesson && !released) {
        if (s.m.release & 1) {
          assert.match(s.task, /可以松手/);
          assert.ok(holding);
          released = true;
        } else if (beat === 3 && s.m.press[0] === 6 && s.m.lean[0] === 1) {
          assert.match(s.task, /继续按住/);
          holding = true;
        }
      }
      const delayLever = section === 2 &&
        ((trial && beat === 2 && !stalled) || (handoff && beat === 3 && !returned));
      if (!delayLever && last !== id && a && due <= cue - 5) {
        if (a >= 3) {
          if (level !== 10 || waiting) {
            if (waiting) ++stops;
            await press('Space');
            ++jumps;
            last = id;
          }
        } else {
          // Deliberately miss the last assist, then pull the tail back up.
          const wrong = rescue && section === 3 && beat === s.m.total-1;
          await lean(wrong ? 'd' : a === 1 ? 'a' : 'd');
          last = id;
        }
      }
    }
    await wait(8);
  }
  throw Error('Timeout playing level ' + level);
}

async function main(url) {
  assert.ok(url, 'Supply the URL of a fresh solo simulator');
  const browser = await chromium.launch({ channel: 'msedge' });
  try {
    const page = await browser.newPage({ viewport: { width: 1260, height: 866 } });
    const errors = [];
    page.on('pageerror', e => errors.push(e.message));
    await page.goto(url);
    await page.waitForFunction(() => state?.game_id === 'snap_jump');
    await page.getByRole('button', {name:'详解',exact:true}).click();
    const initial = await page.evaluate(() => [state.level, state.cleared, state.count, state.phase]);
    assert.deepEqual(initial, [1, 0, 2, 'playing'], 'use a separate, fresh simulator');
    assert.ok(await page.locator('#speed').isHidden());
    const levels = page.locator('#levels button');
    assert.equal(await levels.count(), 16);
    const select = label => levels.filter({ hasText: label }).click();
    await select('3-2');
    await play(page, 10, 0, { handoff: true });
    await page.keyboard.press('Enter');
    await page.waitForFunction(() => state.level === 11 && state.mine.practice);
    await page.locator('#speed').click();
    await page.waitForFunction(() => !state.mine.slow);
    await page.keyboard.press('a');
    await page.waitForFunction(() => state.mine.next[0] === 3);
    assert.match(await page.locator('#forecast').innerText(), /下拍.*小跳/);
    await select('3-4');
    await play(page, 12, 0, { rescue: true });
    await page.keyboard.press('Enter');
    await page.waitForFunction(() => state.level === 13 && state.factory.practice);
    await select('3-2');
    await page.waitForFunction(() => state.level === 10 && state.mine.practice);
    await page.locator('#counts button').filter({ hasText: '6' }).click();
    await page.waitForFunction(() => state.count === 6);
    await page.keyboard.press('2');
    await play(page, 10, 1, { trial: true });
    await select('3-4');
    await page.waitForFunction(() => state.level===12 && state.count===6 && state.mine.practice);
    await page.keyboard.press('1');
    await play(page,12,0,{first:true});
    assert.deepEqual(errors, []);
  } finally {
    await browser.close();
  }
}
main(process.argv[2]).catch(e => { console.error(e); process.exitCode = 1; });

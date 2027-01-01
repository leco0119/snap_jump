// SPDX-License-Identifier: Apache-2.0
// Use a disposable solo Host. Inputs here travel through the real keyboard adapter.
const assert = require('node:assert/strict');
const { chromium } = require('playwright');

async function check(url) {
  assert.ok(url, 'Pass the URL of a disposable solo simulator');
  const browser = await chromium.launch({channel: process.platform === 'win32' ? 'msedge' : undefined});
  try {
    const page = await browser.newPage({viewport:{width:1280,height:860}});
    const errors = [];
    page.on('pageerror', error => errors.push(error.message));
    page.setDefaultTimeout(8000);
    await page.goto(url);
    await page.waitForFunction(() => state?.game_id === 'snap_jump');
    const choose = async level => {
      await page.locator('#levels button').nth(level-1).click();
      await page.waitForFunction(n => state.level===n && !pending, level);
    };
    const mode = async name => {
      await page.getByRole('button',{name,exact:true}).click();
      await page.waitForFunction(() => !pending);
      assert.equal(await page.locator('#helpLevels [aria-pressed=true]').innerText(),name);
    };
    assert.equal(await page.locator('#helpLevels [aria-pressed=true]').innerText(),'目标');
    for (let level=1;level<=16;level++) {
      await choose(level);
      const goal=await page.locator('#tip').innerText();
      assert.ok(goal && !/undefined|NaN/.test(goal),goal);
      await mode('线索');
      if(level===3)assert.match(await page.locator('#tip').innerText(),/另一岸/);
      await mode('详解');
      assert.ok(await page.locator('#tip').innerText());
      await mode('目标');
      assert.equal(await page.evaluate(()=>state.level),level);
    }
    await choose(2);
    await page.locator('#counts button').filter({hasText:'6'}).click();
    await page.waitForFunction(()=>state.count===6&&!pending);
    await page.keyboard.down('d');
    await page.waitForFunction(()=>state.bases===1);
    await page.keyboard.up('d');
    assert.doesNotMatch(await page.locator('#tip').innerText(),/下一位就能借肩/);
    await mode('线索');
    assert.match(await page.locator('#tip').innerText(),/下一位就能借肩/);
    await mode('目标');
    await choose(11);
    if(await page.evaluate(()=>state.mine.practice))await page.locator('#practice').click();
    await page.waitForFunction(()=>!state.mine.practice);
    assert.match(await page.locator('#second').innerText(),/3号 V F T.*6号 M K O/);
    const verify = expected => page.waitForFunction(row=>
      state.players.every((p,i)=>p.keys===row[i]),expected);
    await page.keyboard.down('a');
    await page.keyboard.down('f');
    await verify([1,0,2,0,0,0]);
    await mode('详解');
    await verify([1,0,2,0,0,0]);
    await mode('目标');
    assert.ok(await page.locator('#forecast').isHidden());
    for(const key of ['j','b','h','m'])await page.keyboard.down(key);
    await verify([1,1,2,1,2,1]);
    for(const key of ['a','j','f','b','h','m'])await page.keyboard.up(key);
    await verify([0,0,0,0,0,0]);
    await choose(9);
    await page.keyboard.press('6');
    await page.waitForFunction(()=>state.active===5);
    assert.match(await page.locator('#second').innerText(),/1号 I.*2号 T.*5号 O/);
    await page.keyboard.down('t');
    await page.keyboard.down('o');
    await verify([0,4,0,0,4,0]);
    await page.keyboard.up('t');
    await page.keyboard.up('o');
    await verify([0,0,0,0,0,0]);
    await choose(3);
    await page.keyboard.down('v');
    await page.keyboard.down('k');
    await verify([0,0,1,0,0,2]);
    await page.keyboard.up('v');
    await page.keyboard.up('k');
    await verify([0,0,0,0,0,0]);
    await choose(5);
    await page.keyboard.down('t');
    await page.waitForFunction(()=>state.mail.net[2]===state.mail.net_ticks);
    await page.keyboard.press('2');
    await page.keyboard.up('t');
    await page.keyboard.down('d');
    await page.waitForFunction(()=>state.active===1&&state.players[1].keys===2);
    assert.ok(await page.evaluate(()=>state.mail.net[2]===state.mail.net_ticks));
    await page.keyboard.up('d');
    await page.keyboard.press('r');
    await verify([0,0,0,0,0,0]);
    assert.deepEqual(errors,[]);
    console.log('PASS 16 rooms, three hint modes, simultaneous 1+3 and six seats, wraparound jumps and release');
  } finally {
    await browser.close();
  }
}
check(process.argv[2]).catch(e=>{console.error(e);process.exitCode=1;});

// SPDX-License-Identifier: Apache-2.0
// Drive a dedicated, fresh Play.cmd room with the same keys as one player.
'use strict';
const assert = require('node:assert/strict');
const {chromium} = require('playwright');

async function main(url) {
  assert.ok(url, 'Pass the address of a fresh solo simulator.');
  const browser = await chromium.launch({channel:'msedge'});
  try {
    const page = await browser.newPage({viewport:{width:1260,height:866}});
    const errors = [];
    page.on('pageerror', e => {console.error(e.message); errors.push(e.message)});
    await page.goto(url);
    await page.waitForFunction(() => state?.level===1 && state.count===2 && !state.cleared);
    await page.locator('#levels button').filter({hasText:'4-1'}).click();
    await page.waitForFunction(() => state.factory?.practice && state.active===0);
    const capture = async name => {
      if (process.env.FACTORY_CAPTURE)
        await page.screenshot({path:process.env.FACTORY_CAPTURE+'/factory-'+name+'.png'});
    };
    await capture('start');
    const press = key => page.keyboard.press(key,{delay:50});
    const drive = async () => {
      await page.keyboard.down('d');
      await page.waitForFunction(() => state.camera>170 && state.factory.camera_y<400);
      await page.waitForFunction(() => state.factory.box===state.factory.slot);
      await page.keyboard.up('d');
    };
    await drive();
    await page.waitForFunction(() => state.factory.phase===1);
    await capture('transfer');
    await page.waitForFunction(() => state.factory.haul>35 && state.factory.phase===2);
    await capture('diagonal');
    await page.waitForFunction(() => state.factory.phase===3);
    await page.keyboard.down('a');
    for (let i=0; i<18; ++i) {
      if (await page.evaluate(() => state.phase==='won')) break;
      await page.keyboard.press('Space',{delay:310});
      await page.waitForFunction(() => state.phase==='won'||state.players[0].floor!==0);
    }
    await page.keyboard.up('a');
    await page.waitForFunction(() => state.phase==='won',{},{timeout:4500});
    assert.deepEqual(await page.evaluate(() => [state.ready,state.factory.camera_y,state.cleared]),[3,0,0]);
    await capture('roof');
    await press('r');
    await page.waitForFunction(() => state.factory.phase===0 && state.factory.practice);
    await page.locator('#counts button').last().click();
    await page.waitForFunction(() => state.count===6 && state.factory.practice);
    const force = text => page.waitForFunction(t => document.querySelector('#goal b').innerText===t,text);
    await force('3/4');
    await page.keyboard.down('d');
    await page.waitForFunction(() => state.factory.box>385);
    await force('4/4');
    await capture('six-push');
    await page.keyboard.up('d');
    await force('3/4');
    const stop = await page.evaluate(() => [state.factory.box,state.players[0].x]);
    await page.waitForFunction(x => state.factory.box<x-10 && state.factory.speed_pct===-20,stop[0]);
    assert.equal(await page.locator('#mechanism').innerText(),'货箱下滑');
    assert.ok(await page.evaluate(x => state.players[0].x<x && state.factory.pushers===14,stop[1]));
    await capture('six-slip');
    await page.keyboard.down('d');
    await force('4/4');
    await page.waitForFunction(x => state.factory.box>x && !state.factory.slip_ticks,stop[0]);
    await force('3/3');
    await page.keyboard.up('d');
    await force('2/3');
    const flat = await page.evaluate(() => [state.tick,state.factory.box]);
    await page.waitForFunction(t => state.tick>=t+36,flat[0]);
    assert.equal(await page.evaluate(() => state.factory.box),flat[1]);
    await capture('six-rest');
    const point = await page.evaluate(() => {
      const rect=document.querySelector('canvas').getBoundingClientRect(), p=state.players[3];
      return [rect.x+(p.x-state.camera)*rect.width/480,
              rect.y+(p.y-25-state.factory.camera_y)*rect.height/480];
    });
    await page.mouse.click(...point);
    await page.waitForFunction(() => state.active===3);
    // Clear the tilted lid, land on the uphill side, then lean left.
    await press('r');
    await page.waitForFunction(() => !state.active && state.factory.box===252);
    await page.keyboard.down('d');
    await page.waitForFunction(() => state.factory.box>=368);
    await page.keyboard.down('Space');
    await page.waitForFunction(() => state.players[0].floor===1 && state.players[0].x>state.factory.box+65);
    await page.keyboard.up('Space');
    await page.keyboard.up('d');
    await page.keyboard.down('a');
    await page.waitForFunction(() => state.factory.opposing===1 && state.factory.speed_pct===-20);
    await force('3/4');
    assert.equal(await page.locator('#mechanism').innerText(),'货箱下滑');
    assert.match(await page.locator('aside').innerText(),/4 人向右推，1 人反推。上坡还差 1 人的力/);
    assert.equal(await page.evaluate(() => state.factory.pushers),30);
    await capture('six-counter');
    const brace = await page.evaluate(() => state.factory.box);
    await page.keyboard.up('a');
    await force('4/4');
    await page.waitForFunction(x => state.factory.box>x+12 && !state.factory.opposing,brace);
    assert.ok(await page.evaluate(() => state.players[0].x>=state.factory.box+34));
    for (const seat of [5,6]) {
      await press('r');
      await page.waitForFunction(() => !state.active && state.factory.box===252 && !state.factory.slip_ticks);
      await press(String(seat));
      await page.waitForFunction(n => state.active===n-1,seat);
      await page.keyboard.down('d');
      await page.waitForFunction(() => state.factory.box>360);
      await force(seat+'/4');
      assert.equal(await page.evaluate(() => state.factory.speed_pct),100+(seat-4)*10);
      await page.keyboard.up('d');
      await force('3/4');
      await page.waitForFunction(() => state.factory.speed_pct===-20);
    }
    await page.locator('#practice').click();
    await page.waitForFunction(() => state.factory && !state.factory.practice && !state.active);
    for (const k of ['d','l','f']) await page.keyboard.down(k);
    await force('3/4');
    assert.equal(await page.evaluate(() => state.factory.box),252);
    await page.keyboard.down('g');
    await page.waitForFunction(() => state.factory.box>275);
    await force('4/4');
    await page.waitForFunction(() => state.factory.box>=335);
    await page.keyboard.up('l');
    await page.waitForFunction(() => state.factory.speed_pct<0);
    await page.keyboard.down('h');
    await page.waitForFunction(() => state.factory.pushers===29&&state.factory.speed_pct>0);
    await page.waitForFunction(() => state.factory.speed_pct===0&&state.factory.box>=535);
    assert.equal(await page.locator('#mechanism').innerText(),'等队尾跟上');
    await capture('relief');
    await page.keyboard.down('k');
    await page.waitForFunction(() => state.factory.box>=650);
    assert.notEqual(await page.locator('#mechanism').innerText(),'等队尾跟上');
    // P6 only brings the camera along. P2 transmits the push without adding force.
    assert.equal(await page.evaluate(()=>state.factory.pushers),29);
    for (const k of ['k','h','g','f','d']) await page.keyboard.up(k);
    await force('0/3');
    await press('p');
    await page.waitForFunction(() => state.phase==='paused');
    await press('p');
    await page.waitForFunction(() => state.phase==='playing');
    await page.locator('#levels button').first().click();
    await page.waitForFunction(() => state.level===1 && !state.factory);
    assert.deepEqual(errors,[]);
    console.log('4-1 passed: practice, camera, roof, 6 seats, rollback, counterpush, relief, camera release, selection, manual and pause');
  } finally { await browser.close(); }
}
main(process.argv[2]).catch(e=>{ console.error(e); process.exitCode=1 });

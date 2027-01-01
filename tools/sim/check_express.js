// SPDX-License-Identifier: Apache-2.0
// Real keys on a disposable solo Host. Never edit or step the native game.
'use strict';
const assert=require('node:assert/strict');
const {chromium}=require('playwright');

async function main(url){
  const browser=await chromium.launch({channel:process.platform==='win32'?'msedge':undefined});
  const page=await browser.newPage({viewport:{width:1280,height:820}});
  const errors=[];
  page.on('pageerror',e=>errors.push(e.message));
  page.setDefaultTimeout(6500);
  const wait=condition=>page.waitForFunction(condition);
  const key=page.keyboard;
  async function shot(name){
    if(process.env.EXPRESS_CAPTURE)
      await page.screenshot({path:process.env.EXPRESS_CAPTURE+'/'+name+'.png'});
  }
  async function send(from,to){
    await key.down(from);
    await key.down(to);
    await wait(()=>state.mail.net[0]===12&&state.mail.net[1]===12);
    await key.up(from);
    await wait(()=>state.mail.flight[0]>0);
    await key.up(to);
  }
  async function leap(dir,jump,arrive){
    await key.down(dir);
    await key.down(jump);
    await wait(arrive);
    await key.up(dir);
    await key.up(jump);
  }
  async function charge(){
    await key.down('i');
    await wait(()=>state.mail.net[1]===12);
  }
  try{
    await page.goto(url);
    await wait(()=>state?.game_id==='snap_jump');
    await page.locator('#levels button').nth(6).click();
    await wait(()=>state.level===7&&!pending);
    await page.getByRole('button',{name:'2 人',exact:true}).click();
    await wait(()=>state.count===2&&!pending);
    await send('w','i');
    await wait(()=>state.mail.swap===1);
    await key.down('w');
    await wait(()=>state.players[0].y<278);
    await key.down('d');
    await key.down('j');
    await wait(()=>state.players[0].x>=120);
    await key.up('d');
    await key.up('j');
    await key.up('w');
    await wait(()=>state.mail.swap===2);
    await leap('l','i',()=>state.players[1].x>=194);
    await wait(()=>state.mail.pad[1]===3);
    await send('w','i');
    await wait(()=>state.mail.express);
    await leap('d','w',()=>state.players[0].x>=268);
    await wait(()=>state.mail.pad[0]===4);
    assert.match(await page.locator('#tip').innerText(),/弹袋/);
    await shot('express-ready');
    await charge();
    await key.press('2');
    await key.up('i');
    await wait(()=>state.active===1&&state.mail.net[1]===12&&!pending);
    assert.equal(await page.evaluate(()=>state.mail.bounce),0);
    await key.press('p');
    await wait(()=>state.phase==='paused'&&!state.mail.armed);
    await key.press('p');
    await key.press('1');
    await wait(()=>state.phase==='playing'&&state.active===0&&!pending);
    await charge();
    await key.up('i');
    await wait(()=>state.mail.bounce>0);
    assert.match(await page.locator('#task').innerText(),/弹起/);
    await wait(()=>state.mail.bounce<125);
    await shot('express-bounce');
    await wait(()=>!state.mail.bounce);
    assert.deepEqual(await page.evaluate(()=>[state.mail.pos[0],state.mail.rescuer]),[3,0]);
    await charge();
    await key.up('i');
    await wait(()=>state.mail.bounce>0&&state.mail.bounce<148);
    await leap('a','w',()=>state.players[0].x<=247||state.mail.rescuer===1);
    await wait(()=>state.mail.rescuer===1&&state.mail.round===2);
    assert.deepEqual(await page.evaluate(()=>state.mail.owners.slice(2,4)),[1,0]);
    assert.match(await page.locator('#task').innerText(),/1 号.*接手 D/);
    await wait(()=>state.players[0].floor===1);
    await shot('express-rescue');
    if(await page.evaluate(()=>state.players[0].x<263)){
      await key.down('d');
      await wait(()=>state.players[0].x>=268);
      await key.up('d');
    }
    await wait(()=>state.mail.round===2&&state.mail.swap===2);
    await key.down('w');
    await wait(()=>state.mail.net[0]===12);
    await key.up('w');
    await wait(()=>state.mail.pos[0]===7&&state.mail.pos[1]===3);
    await key.press('r');
    await wait(()=>state.mail.round===0&&!state.mail.rescuer&&!state.mail.bounce);
    assert.deepEqual(errors,[]);
    console.log('PASS 2-3 live keyboard, switch, pause, miss both arcs, D rescue, reassignment, stamp, restart');
  }catch(e){
    console.error(await page.evaluate(()=>[state?.mail,state?.players,state?.phase]),errors);
    throw e;
  }finally{await browser.close()}
}
main(process.argv[2]).catch(e=>{console.error(e);process.exitCode=1});

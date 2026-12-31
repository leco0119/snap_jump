// SPDX-License-Identifier: Apache-2.0
// Run against a fresh 2P Play.cmd room. Drive only the selected seat,
// deliberately miss each jump, and check the visible retry and clean restart.
'use strict';
const assert=require('node:assert/strict');
const {chromium}=require('playwright');

async function main(url){
  assert.ok(url,'Pass the address of a fresh solo simulator.');
  const browser=await chromium.launch({channel:'msedge'});
  const page=await browser.newPage({viewport:{width:1260,height:866}});
  const errors=[];
  page.on('pageerror',e=>errors.push(e.message));
  async function select(level,seat){
    await page.locator('#levels button').filter({hasText:'4-'+(level-12)}).click();
    await page.waitForFunction(id=>state.level===id&&state.count===2&&state.factory.practice,level);
    await page.keyboard.press(String(seat+1));
    await page.waitForFunction(s=>state.active===s,seat);
  }
  async function lose(level,seat,dir,reason){
    await page.keyboard.down(dir);
    await page.waitForFunction(()=>state.phase==='retry',null,{timeout:8000});
    assert.deepEqual(await page.evaluate(()=>[state.level,state.active,state.wet]),[level,seat,1<<seat]);
    const message=await page.locator('#overlay span').innerText();
    assert.ok(message.includes((seat+1)+' 号')&&message.includes(reason)&&message.includes('全队重来'),message);
    if(process.env.FACTORY_CAPTURE)
      await page.screenshot({path:process.env.FACTORY_CAPTURE+'/fall-'+level+'.png'});
    await page.waitForFunction(()=>state.phase==='playing'&&!state.retry&&state.tick>=5);
    await page.keyboard.up(dir);
    assert.deepEqual(await page.evaluate(()=>[state.level,state.count,state.active,state.factory.practice,
      state.factory.stage??state.factory.phase,state.wet,state.ready,state.cleared,state.players[state.active].keys]),
      [level,2,seat,true,0,0,0,0,0]);
    console.log('4-'+(level-12),message,'OK');
  }
  try{
    await page.goto(url);
    await page.waitForFunction(()=>state?.level===1&&state.count===2&&!state.cleared);
    await select(13,0);
    await page.keyboard.down('d');
    await page.waitForFunction(()=>state.factory.box===state.factory.slot);
    await page.keyboard.up('d');
    await page.waitForFunction(()=>state.factory.phase===2);
    await lose(13,0,'d','熔岩');

    await select(14,1);
    await lose(14,1,'d','电网');
    // No gaps on the outbound yellow lane. Holding D must run off the car.
    await select(14,0);
    await lose(14,0,'d','电网');

    await select(15,0);
    await page.keyboard.down('d');
    await page.waitForFunction(()=>state.factory.stage===1);
    await page.keyboard.up('d');
    await page.keyboard.down('a');
    await page.waitForFunction(()=>state.factory.stage===2);
    await page.keyboard.up('a');
    await lose(15,0,'d','齿轮');

    await select(16,1);
    await page.keyboard.down('d');
    await page.waitForFunction(()=>state.factory.stage===1);
    await page.keyboard.up('d');
    await page.waitForFunction(()=>state.factory.stage===2);
    await lose(16,1,'a','齿轮');

    // The first three riders must fall if a guard jumps off the switch.
    await page.locator('#counts button').last().click();
    await page.waitForFunction(()=>state.count===6&&state.level===16);
    await page.keyboard.press('4');
    await page.waitForFunction(()=>state.active===3);
    await page.keyboard.down('d');
    await page.waitForFunction(()=>state.factory.stage===1);
    await page.keyboard.up('d');
    await page.waitForFunction(()=>state.factory.stage===2);
    await page.keyboard.down('a');
    await page.waitForFunction(()=>state.factory.cue&4);
    await page.keyboard.press('Space',{delay:65});
    await page.waitForFunction(()=>state.factory.stage===3&&state.factory.travel>=100);
    await page.keyboard.up('a');
    await page.keyboard.press('Space',{delay:65});
    await page.waitForFunction(()=>state.factory.flags&1);
    await page.waitForFunction(()=>state.phase==='retry');
    assert.equal(await page.evaluate(()=>state.wet),7);
    const notice=await page.locator('#overlay span').innerText();
    assert.match(notice,/梯底打开.*1、2、3 号坠落/);
    if(process.env.FACTORY_CAPTURE)
      await page.screenshot({path:process.env.FACTORY_CAPTURE+'/fall-crew.png'});
    await page.waitForFunction(()=>state.phase==='playing'&&!state.retry&&state.tick>=5);
    assert.deepEqual(await page.evaluate(()=>[state.level,state.count,state.active,state.factory.practice,
      state.factory.stage,state.wet,state.ready,state.cleared]),[16,6,3,true,0,0,0,0]);
    console.log('4-4 6P',notice,'OK');
    assert.deepEqual(errors,[]);
  }catch(error){
    console.error(await page.evaluate(()=>[state?.level,state?.phase,state?.active,state?.factory,state?.players]));
    throw error;
  }finally{
    await browser.close();
  }
}
main(process.argv[2]).catch(e=>{console.error(e);process.exitCode=1});

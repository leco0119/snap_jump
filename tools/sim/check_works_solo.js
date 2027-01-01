// SPDX-License-Identifier: Apache-2.0
// Real keyboard inputs in a fresh, dedicated Play.cmd room. No state injection.
'use strict';
const assert = require('node:assert/strict');
const {chromium} = require('playwright');

async function main(url) {
  assert.ok(url,'Pass the address of a fresh solo simulator.');
  const browser=await chromium.launch({channel:'msedge'});
  try {
    const page=await browser.newPage({viewport:{width:1260,height:866}});
    const errors=[];
    page.on('pageerror',e=>{errors.push(e.message);console.error(e.message)});
    await page.goto(url);
    await page.waitForFunction(()=>state?.level===1 && state.count===2 && !state.cleared);
    // Jump highlights are a detailed-help affordance.
    await page.locator('#helpLevels button').last().click();
    const press=key=>page.keyboard.press(key,{delay:45});
    const levels=page.locator('#levels button');
    assert.equal(await levels.count(),16);
    const capture=async tag=>{
      if(process.env.FACTORY_CAPTURE)
        await page.screenshot({path:process.env.FACTORY_CAPTURE+'/play-'+tag+'.png'});
    };
    await levels.filter({hasText:'4-1'}).click();
    await page.waitForFunction(()=>state.factory?.practice && state.level===13);
    await page.locator('#counts button').last().click();
    await page.waitForFunction(()=>state.count===6 && !state.active);
    await page.keyboard.down('d');
    await page.waitForFunction(()=>state.factory.box===state.factory.slot);
    await page.keyboard.up('d');
    await page.waitForFunction(()=>state.factory.phase===3);
    await page.keyboard.down('a');
    for(let j=0;j<20;j++){
      if(await page.evaluate(()=>state.phase==='won'))break;
      await page.keyboard.press('Space',{delay:300});
      await page.waitForFunction(()=>state.phase==='won'||state.players[0].floor!==0);
    }
    await page.keyboard.up('a');
    await page.waitForFunction(()=>state.phase==='won');
    assert.equal(await page.locator('#next span').innerText(),'下一关');
    await press('Enter');
    for (let level=14;level<=16;level++) {
      await page.waitForFunction(id=>state.level===id && state.factory.practice && state.count===6,level);
      await page.waitForFunction(()=>state.tick>10);
      await capture(level+'-start');
      assert.match(await page.locator('#progress').innerText(),new RegExp('4-'+(level-12)));
      const seen=new Set();
      let held='', start=Date.now(), last, jumpTime=0;
      while (Date.now()-start<60000) {
        const s=await page.evaluate(()=>({
          phase:state.phase,p:state.players[state.active],active:state.active,f:state.factory,
          cue:!!document.querySelector('.controls button.look[data-bit="4"]'),
          title:document.querySelector('#task').innerText,tip:document.querySelector('#tip').innerText
        }));
        last=s;
        if(s.phase==='won')break;
        assert.notEqual(s.phase,'retry',JSON.stringify(s));
        const {p,f,active:i}=s, k=f.stage, team=f.team&(1<<i);
        const way=f.direction>0?'d':'a', back=way==='d'?'a':'d';
        let dir='';
        if(level===14){
          if(k!==4)dir=way;
          if(f.edge<=105||team&&f.misses&&(k===2||!k))dir=f.cue&1?'a':f.cue&2?'d':'';
        }else if(level===15){
          if(k===4)dir=f.cue&1?'a':f.cue&2?'d':'';
          else if(!f.timer)dir=team && k%2===0?back:!team && f.speed<0?'':way;
        }else{
          if(!k||k===6||k===1&&p.x<412)dir='d';
          if(k>=2&&k<=5)dir=f.cue&1?'a':f.cue&2?'d':'';
        }
        if(dir!==held){
          if(held)await page.keyboard.up(held);
          if(dir)await page.keyboard.down(dir);
          held=dir;
        }
        if(s.cue && Date.now()-jumpTime>300){
          await press('Space');
          jumpTime=Date.now();
        }
        const tag=level+'-'+k+(level===14?'-'+way:'');
        if(!seen.has(tag)){
          seen.add(tag);
          if((level===14&&k===4)||(level===15&&k===4)||(level===16&&k===5))await capture(tag);
        }
        await page.waitForTimeout(42);
      }
      if(held)await page.keyboard.up(held);
      assert.equal(last.phase,'won',JSON.stringify(last));
      assert.deepEqual(await page.evaluate(()=>[state.ready,state.cleared]),[63,0]);
      console.log('Solo 6P',level,'won',Array.from(seen).join(', '));
      await capture(level+'-won');
      await press('Enter');
    }
    await page.waitForFunction(()=>state.level===1 && state.count===6 && !state.cleared);
    // Manual controls for the extra seats include independent left, right, jump.
    await levels.filter({hasText:'4-2'}).click();
    await page.waitForFunction(()=>state.level===14 && state.factory.practice);
    await page.locator('#practice').click();
    await page.waitForFunction(()=>!state.factory.practice && state.count===6);
    await page.keyboard.down('v');
    await page.keyboard.down('y');
    await page.waitForFunction(()=>state.players[2].keys===1 && state.players[3].keys===4);
    await page.keyboard.up('v');
    await page.keyboard.up('y');
    await press('p');
    await page.waitForFunction(()=>state.phase==='paused');
    await press('r');
    await page.waitForFunction(()=>state.phase==='playing'&&!state.factory.timer);
    assert.deepEqual(errors,[]);
  } finally {await browser.close()}
}
main(process.argv[2]).catch(e=>{console.error(e);process.exitCode=1});

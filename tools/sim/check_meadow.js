// SPDX-License-Identifier: Apache-2.0
// Two seats on a fresh solo Host. No state injection or frame stepping.
'use strict';
const assert=require('node:assert/strict');
const {chromium}=require('playwright');

async function main(url){
  const browser=await chromium.launch({channel:process.platform==='win32'?'msedge':undefined});
  const page=await browser.newPage({viewport:{width:1280,height:720}});
  const errors=[];
  page.on('pageerror',e=>errors.push(e.message));
  page.setDefaultTimeout(5500);
  const wait=condition=>page.waitForFunction(condition);
  const key=page.keyboard;
  async function move(button,until){
    await key.down(button);
    await wait(until);
    await key.up(button);
  }
  const tap=button=>key.press(button,{delay:70});
  async function hints(goal,clue,solution){
    const modes=page.locator('#helpLevels button');
    const tip=page.locator('.hint p');
    assert.match(await tip.innerText(),goal);
    await modes.nth(1).click();
    assert.match(await tip.innerText(),clue);
    await modes.nth(2).click();
    assert.match(await tip.innerText(),solution);
    await modes.first().click();
    assert.match(await tip.innerText(),goal);
  }
  async function capture(name){
    if(!process.env.MEADOW_CAPTURE)return;
    const path=process.env.MEADOW_CAPTURE+'/'+name;
    await page.screenshot({path:path+'.png'});
    const frame=await page.locator('#screen').evaluate(c=>c.toDataURL().split(',')[1]);
    require('node:fs').writeFileSync(path+'-native.png',Buffer.from(frame,'base64'));
  }
  async function river(gold,boost=false){
    await page.locator('#levels button').nth(2).click();
    await wait(()=>state.level===3 && state.meadow.stage===0&&!pending);
    await key.down('d');
    await move('l',gold?()=>state.players[1].x>=124:()=>state.players[1].x>=171);
    await wait(()=>state.players[0].x>=396);
    await key.up('d');
    await wait(()=>state.unlocked);
    assert.equal(await page.evaluate(()=>state.meadow.rig),gold?1:2);
    await capture(gold?'gold-lock':'blue-lock');
    await key.down('l');
    await wait(()=>state.players[1].x>=339);
    await move('d',()=>state.meadow.stage===1);
    await key.up('l');
    await wait(()=>state.players.every(p=>p.keys===0));
    assert.equal(await page.evaluate(()=>state.meadow.team),2);
    assert.match(await page.locator('#progress').innerText(),/水车摆渡/);
    // Pass the original shore worker without moving either player by script.
    await key.down('j');
    await move('a',()=>state.players[0].x<=51&&state.players[1].x<=21);
    await key.up('j');
    await key.down('i');
    await wait(()=>state.players[1].y<=278);
    await key.down('l');
    await wait(()=>state.players[1].x>=state.players[0].x+8);
    await key.down('a');
    await wait(()=>state.players[1].x>=119);
    await key.up('l');
    await wait(()=>state.players[0].x<=25);
    await key.up('a');
    await key.up('i');
    await wait(()=>state.bases===2&&state.plate===1&&!state.players[1].vx);
    const pump=gold?'w':'i';
    await tap(pump);
    await wait(()=>state.meadow.phase===2);
    await hints(/拉船.*吊环.*同船/,/2 号.*1 号/,/白框/);
    // Watch both demos on a stationary boat. Only a new jump may choose.
    const film=()=>page.locator('#screen').evaluate(c=>[18,256].map(x=>{
      const strip=c.getContext('2d').getImageData(x,46,202,90).data;
      return strip.reduce((acc,v)=>Math.imul(acc^v,16777619),0);
    }));
    if(gold){
      const still=await film();
      await page.waitForTimeout(800);
      const moving=await film();
      for(const i of [0,1])assert.notEqual(moving[i],still[i],'frozen bell '+i);
      await tap('p');
      await wait(()=>state.phase==='paused');
      const frozen=await film();
      await page.waitForTimeout(300);
      assert.deepEqual(await film(),frozen);
      await tap('p');
      await wait(()=>state.phase==='playing');
    }else{
      await move('l',()=>state.players[1].x>=255);
      await wait(()=>!state.players[1].vx);
    }
    if(!gold && process.env.MEADOW_CAPTURE){
      await page.waitForFunction(()=>state.tick%360>=95 && state.tick%360<=108,null,{timeout:7600});
      await capture('blue-shoulder');
    }
    await capture(gold?'river-bell':'blue-bell');
    assert.equal(await page.evaluate(()=>state.meadow.hook),0);
    await tap('i');
    await wait(()=>state.meadow.stage===2);
    assert.equal(await page.evaluate(()=>state.meadow.hook),gold?1:2);
    assert.match(await page.locator('#progress').innerText(),gold?/你拉我跳/:/同船借力/);
    if(gold){
      await move('l',()=>state.meadow.phase===1);
      await hints(/送回左岸/,/帽号/,/2 号/);
      await move('j',()=>state.meadow.phase===2);
      await key.down('d');
      await wait(()=>state.players[0].x>=102);
      await tap('w');
      await wait(()=>state.meadow.phase===3);
      await key.up('d');
      await move('l',()=>state.meadow.travel===54);
      await capture('winch-miss');
      await tap('w'); // Past the ring. Nothing opens.
      await wait(()=>state.players[0].floor===5);
      assert.equal(await page.evaluate(()=>state.meadow.phase),3);
      await move('j',()=>state.meadow.travel<=40);
      await wait(()=>state.meadow.pull===0 && !state.charge);
      await hints(/抓环/,/对齐/,/松开方向键/);
      await capture('winch-aligned');
      await tap('w');
      await wait(()=>state.meadow.phase===5);
      await capture('winch-wait');
      await tap('w'); // Early drop, bounced back onto the rail.
      await wait(()=>state.players[0].y>303);
      await wait(()=>state.plate===1&&state.players[0].y===262&&!state.players[0].vy);
      await move('l',()=>state.meadow.travel>=156);
      await wait(()=>state.meadow.pull<0);
      await move('j',()=>state.meadow.travel<=136);
      await wait(()=>!state.meadow.pull);
      await capture('winch-return');
      await tap('w');
      await wait(()=>state.meadow.phase===6);
      await move('l',()=>state.meadow.phase===7);
      await move('d',()=>state.phase==='won');
    }else{
      await wait(()=>state.meadow.phase===1);
      await key.down('l');
      await move('d',()=>state.meadow.phase===2);
      await key.up('l');
      await hints(/船头/,/跷跷板/,/船尾/);
      await capture('balance-wrong');
      assert.equal(await page.evaluate(()=>state.meadow.travel),0);
      async function shift(a,b,test){
        await key.down(a);
        await move(b,test);
        await key.up(a);
      }
      await shift('a','j',()=>state.meadow.travel>=26);
      await shift('d','l',()=>state.meadow.travel===0);
      await capture('balance-slip');
      await shift('a','j',()=>state.meadow.travel>=14);
      await capture('balance-stern');
      await wait(()=>state.meadow.phase===3);
      await capture('balance-pivot');
      await hints(/树杈/,/帽子/,/向右跳/);
      await shift('l','d',()=>state.players[0].x>=state.meadow.mid-50&&state.players[1].x>=state.meadow.mid-20);
      await wait(()=>state.players.every(p=>!p.vx));
      assert.equal(await page.evaluate(()=>state.meadow.fork),1);
      await capture('teal-stuck');
      // The rear player first jumps onto the hat, then jumps off it.
      await key.down('w');
      await wait(()=>state.players[0].vy>12&&state.players[0].floor===0);
      await key.down('d');
      await wait(()=>state.players[0].support===1);
      await key.up('d');
      await key.up('w');
      await capture('teal-hat');
      await key.down('w');
      await move('d',()=>state.players[0].x>=state.meadow.mid+105&&state.players[0].floor===5);
      await key.up('w');
      await wait(()=>state.far===1&&!state.players[0].vx);
      await hints(/肩膀/,/跷跷板/,/最右/);
      await capture('teal-split');
      async function backUp(){
        await move('j',()=>state.players[1].x<=state.meadow.mid-46);
        await wait(()=>!state.players[1].vx);
        await page.waitForTimeout(370);
      }
      async function miss(){
        await key.down('i');
        await key.down('l');
        await wait(()=>state.players[1].vy<0);
        await wait(()=>state.players[1].floor===5);
        await key.up('l');
        await key.up('i');
        assert.equal(await page.evaluate(()=>state.meadow.fork),1);
      }
      await miss(); // Jumping right up against the trunk is too low.
      await backUp();
      if(boost){
        await move('a',()=>state.players[0].x<=state.meadow.mid+74);
        await wait(()=>!state.players[0].vx);
        await page.waitForTimeout(360);
        await miss(); // This much static pressure is insufficient.
        await backUp();
        await capture('teal-before-stomp');
        await tap('w');
        await wait(()=>state.charge>0&&state.charge<=9&&state.meadow.high===2);
      }else{
        assert.equal(await page.evaluate(()=>state.meadow.high),2);
        await capture('teal-steady');
      }
      await key.down('i');
      await key.down('l');
      await wait(()=>state.players[1].vy<0);
      assert.equal(await page.evaluate(()=>state.meadow.boost),boost?2:0);
      await capture(boost?'teal-stomp':'teal-leap');
      await wait(()=>state.players[1].x>=state.meadow.mid+20);
      await key.up('i');
      await key.down('d');
      await wait(()=>state.meadow.travel>=111);
      await key.up('d');
      await key.up('l');
      console.log(boost?'PASS impact assist, including a failed ordinary jump':'PASS steady counterweight, including a missed jump at the trunk');
      await capture('balance-bow');
      await wait(()=>state.phase==='won');
    }
    await capture(gold?'river-winch-won':boost?'teal-stomp-won':'teal-steady-won');
    assert.equal(await page.evaluate(()=>state.cleared),4);
  }
  try{
    await page.goto(url);
    await wait(()=>state?.count===2 && !(state.cleared&~4));
    await river(true);
    await river(false);
    await river(false,true);
    await tap('Enter');
    await wait(()=>state.level===4 && state.meadow.stage===0);
    assert.deepEqual(errors,[]);
    console.log('PASS 1-3 live keyboard, two animated bells, winch overshoot and rescue, both teal transfers, balance slip and recovery, hints, next level');
  }catch(e){
    await capture('failure');
    console.error(await page.evaluate(()=>[state?.meadow,state?.players,state?.plate,state?.far,state?.phase]),errors);
    throw e;
  }finally{await browser.close()}
}
main(process.argv[2]).catch(e=>{console.error(e);process.exitCode=1;});

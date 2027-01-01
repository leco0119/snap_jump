// SPDX-License-Identifier: Apache-2.0
// Real-time, two manual seats. Only keys and visible controls drive the Host.
'use strict';
const assert=require('node:assert/strict');
const {chromium}=require('playwright');

async function main(url){
  const browser=await chromium.launch({channel:process.platform==='win32'?'msedge':undefined});
  const page=await browser.newPage({viewport:{width:1280,height:820}});
  const errors=[];
  page.on('pageerror',e=>errors.push(e.message));
  page.setDefaultTimeout(5400);
  const wait=(predicate,arg)=>page.waitForFunction(predicate,arg);
  const down=k=>page.keyboard.down(k), up=k=>page.keyboard.up(k);
  async function move(k,predicate,arg){
    await down(k);
    await wait(predicate,arg);
    await up(k);
  }
  async function capture(name){
    if(!process.env.HANDOFF_CAPTURE)return;
    const path=process.env.HANDOFF_CAPTURE+'/'+name;
    const data=await page.locator('#screen').evaluate(c=>c.toDataURL().split(',')[1]);
    require('node:fs').writeFileSync(path+'-native.png',Buffer.from(data,'base64'));
    await page.screenshot({path:path+'.png'});
  }
  async function choose(n){
    await page.locator('#levels button').nth(n-1).click();
    await wait(id=>state.level===id&&!pending,n);
    if(await page.evaluate(()=>state.factory?.practice)){
      await page.locator('#practice').click();
      await wait(()=>!state.factory.practice&&!pending);
    }
    await wait(()=>state.active===0&&state.count===2&&state.phase==='playing');
  }
  async function hints(goal,clue,full){
    const modes=page.locator('#helpLevels button');
    assert.match(await page.locator('#tip').innerText(),goal);
    for(const [index,expected] of [[1,clue],[2,full],[0,goal]]){
      await modes.nth(index).click();
      assert.match(await page.locator('#tip').innerText(),expected);
    }
  }
  async function stack(fromRight=false){
    await down('i');
    await wait(()=>state.players[1].y<=state.players[0].y-62);
    if(fromRight)await move('j',()=>state.players[1].x<=state.players[0].x+13);
    else await move('l',()=>state.players[1].x>=state.players[0].x-13);
    await up('i');
    await wait(()=>state.players[1].support===0);
  }
  async function mill(miss){
    await choose(4);
    await down('l');
    await move('d',()=>state.players[0].x>=167);
    await wait(()=>!state.players[1].vx&&state.players[1].x>=135);
    await up('l');
    await stack();
    await move('i',()=>state.players[1].floor===6);
    await wait(()=>state.bridge===21);
    await move('d',()=>state.players[0].x>=394);
    await wait(()=>state.unlocked);
    await down('l');
    await wait(()=>state.upper===2);
    await move('d',()=>state.meadow.stage===1);
    await up('l');
    await wait(()=>state.players.every(p=>!p.keys));
    await move('d',()=>state.players[0].x>=242);
    await move('l',()=>state.players[1].x>=126);
    await wait(()=>state.meadow.travel===124);
    await down('d');
    await move('w',()=>state.players[0].floor===4);
    await wait(()=>state.players[0].x>=436);
    await up('d');
    await wait(()=>state.meadow.phase===2);
    await move('l',()=>state.players[1].x>=242);
    await move('a',()=>state.players[0].x<=358);
    await wait(()=>state.meadow.phase===3);
    await down('d');
    await down('l');
    await move('i',()=>state.meadow.stage===2);
    await up('l');
    await up('d');
    await wait(()=>state.players.every(p=>!p.keys));
    await stack();
    await capture('roof');
    assert.match(await page.locator('#progress').innerText(),/风中接人/);
    await hints(/接稳/,/风向袋/,/搭肩/);
    async function launch(dir){
      await wait(d=>state.meadow.wind===d&&state.meadow.timer%120<70,dir);
      await move('i',()=>state.meadow.phase===1);
      assert.deepEqual(await page.evaluate(()=>[state.meadow.carrier,state.meadow.wind]),[2,dir]);
    }
    if(miss){
      await launch(1);
      await wait(()=>state.meadow.phase===2);
      assert.equal(await page.evaluate(()=>state.unlocked),false);
      await capture('wind-miss');
      await move('j',()=>state.players[1].x<=state.players[0].x+32);
      await wait(()=>!state.players[1].vx&&state.meadow.phase===0);
      await stack(true);
    }
    await launch(miss?-1:1);
    const dir=miss?'a':'d';
    await capture('wind-'+(miss?'left':'right'));
    await move(dir,()=>Math.abs(state.players[0].x-state.meadow.target)<17);
    await capture('catch-'+(miss?'left':'right'));
    await wait(()=>state.meadow.phase===3);
    if(miss){
      await capture('wind-saved');
      await move('d',()=>state.phase==='won');
    }
    await wait(()=>state.phase==='won');
    assert.equal(await page.evaluate(()=>state.ready===3&&!!(state.cleared&8)),true);
    console.log('1-4 '+(miss?'miss, restack, catch left':'catch right')+': won');
  }
  async function descend(){
    await choose(15);
    await down('l');
    await move('d',()=>state.factory.stage===1);
    await up('l');
    await down('j');
    await move('a',()=>state.factory.stage===2);
    await up('j');
    await move('j',()=>state.factory.held===2);
  }
  async function jump(seat){
    const key=seat?'i':'w';
    await down(key);
    await wait(i=>state.players[i].vy<0,seat);
    await wait(i=>state.players[i].floor!==0,seat);
    await up(key);
  }
  async function cross(stage,seat){
    const walk=seat?'l':'d';
    await down(walk);
    await wait(i=>state.players[i].x>=142,seat);
    await jump(seat);
    if(stage>=6)await jump(seat);
    await wait(n=>state.factory.stage>n||state.factory.timer,stage);
    if(stage%2)await wait(i=>state.players[i].x>400,seat);
    await up(walk);
  }
  async function secondFloor(){
    await descend();
    await cross(2,0);
    await cross(3,1);
    await wait(()=>state.factory.stage===4&&!state.players[1].vx);
  }
  async function firstBoots(tower){
    await down('j');
    await wait(()=>state.players[1].x<=339);
    await down('i');
    await wait(()=>state.players[1].x<=250);
    if(!tower)await wait(()=>state.players[1].x===195);
    await up('j');
    await up('i');
    await wait(()=>state.factory.middle===2&&!state.players[1].vx);
  }
  async function exchange(tower,probe=false){
    const kind=probe?'retry':tower?'shoulder':'side';
    await secondFloor();
    await hints(/下一层/,/两个脚印/,/搭肩/);
    await firstBoots(tower);
    await capture('brake-'+kind+'-choice');
    assert.equal(await page.evaluate(()=>state.factory.flap),0);
    if(probe){
      // With yellow held the old second jump must hit the upright leaf.
      await down('j');
      await jump(1);
      await up('j');
      assert.deepEqual(await page.evaluate(()=>[state.factory.stage,state.factory.flap,state.players[1].x]),[4,0,195]);
      // Releasing yellow alone lowers it, but a solo leap unloads the pad.
      await move('a',()=>state.players[0].x<=388);
      await wait(()=>state.factory.flap===12);
      await down('j');
      await down('i');
      await wait(()=>state.factory.tension>0&&!state.factory.flap);
      await capture('brake-warning');
      await wait(()=>state.factory.rescue===3);
      await up('i');
      await up('j');
      await wait(()=>state.factory.flap===12);
      assert.equal(await page.evaluate(()=>state.factory.far_bar),0);
    }
    await down('a');
    await wait(()=>state.players[0].x<=339);
    await down('w');
    await wait(()=>state.factory.middle===3);
    await up('a');
    await up('w');
    await wait(()=>!state.players[0].vx);
    const pass=await page.evaluate(()=>[state.players[0].support,state.factory.flap,state.factory.misses]);
    await capture('brake-'+kind);
    assert.deepEqual(pass,[tower?1:-1,12,Number(probe)]);
    await hints(/一人守中台/,tower?/上面的人/:/哪边更高/,tower?/1 号向左/:/2 号向左/);
    if(probe){
      // The same leap from the rear position must land on the front
      // partner's hat. A second, deliberate jump can now use that hat.
      await down('a');
      await jump(0);
      await up('a');
      assert.deepEqual(await page.evaluate(()=>[state.players[0].support,state.factory.stage,state.factory.far_bar]),[1,4,0]);
      await capture('brake-convert');
      assert.match(await page.locator('#task').innerText(),/搭肩/);
    }
    const first=tower||probe?0:1, last=1-first;
    for(const seat of [first,last]){
      const run=seat?'j':'a';
      await down(run);
      await jump(seat);
      if(seat===first){
        await wait(()=>state.factory.stage===5);
        await up(run);
        await capture('brake-'+kind+'-lock');
        assert.equal(await page.evaluate(()=>state.factory.held),1<<first);
      }else{
        await wait(i=>state.players[i].x<80,seat);
        await up(run);
      }
    }
    await wait(()=>state.factory.stage===6);
    assert.deepEqual(await page.evaluate(()=>[state.factory.team,state.factory.held,state.factory.misses]),
      [1<<first,1<<first,Number(probe)]);
    await capture('brake-'+kind+'-next');
    await cross(6,last);
    await cross(7,first);
    await wait(()=>state.factory.stage===8);
    await down('a');
    await move('j',()=>state.phase==='won');
    await up('a');
    assert.equal(await page.evaluate(()=>state.ready===3&&!!(state.cleared&16384)),true);
    console.log('4-3 '+kind+': next guard '+(first+1)+(probe?', spring recovery and converted catch':', no spring')+', won');
  }
  try{
    await page.goto(url);
    await wait(()=>state?.game_id==='snap_jump');
    if(process.argv[3]!=='brake')for(const miss of [true,false])await mill(miss);
    if(process.argv[3]!=='mill'){
      for(const tower of [true,false])await exchange(tower);
      await exchange(false,true);
    }
    assert.deepEqual(errors,[]);
  }catch(e){
    console.log(await page.evaluate(()=>state),errors);
    await capture('failure');
    throw e;
  }finally{await browser.close()}
}
main(process.argv[2]).catch(e=>{console.error(e);process.exitCode=1});

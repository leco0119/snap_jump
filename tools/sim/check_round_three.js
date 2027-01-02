// SPDX-License-Identifier: Apache-2.0
// Disposable Play.cmd room. Drive the two seats through the normal keyboard adapter.
'use strict';
const assert=require('node:assert/strict');
const {chromium}=require('playwright');

async function main(url){
  assert.ok(url,'Pass the URL of a disposable solo simulator');
  const browser=await chromium.launch({channel:process.platform==='win32'?'msedge':undefined});
  const page=await browser.newPage({viewport:{width:1280,height:850}});
  const errors=[];
  page.on('pageerror',e=>errors.push(e.message));
  page.setDefaultTimeout(9000);
  const wait=(predicate,arg)=>page.waitForFunction(predicate,arg);
  const down=k=>page.keyboard.down(k),up=k=>page.keyboard.up(k);
  const tap=(k,delay=52)=>page.keyboard.press(k,{delay});
  const tip=()=>page.locator('#tip').innerText();
  const title=()=>page.locator('#task').innerText();
  async function capture(name){
    if(!process.env.ROUND_CAPTURE)return;
    const path=process.env.ROUND_CAPTURE+'/'+name;
    const data=await page.locator('#screen').evaluate(c=>c.toDataURL().split(',')[1]);
    require('node:fs').writeFileSync(path+'-native.png',Buffer.from(data,'base64'));
    await page.screenshot({path:path+'.png'});
  }
  async function choose(id,practice=false,count=2){
    await page.locator('#levels button').nth(id-1).click();
    await wait(n=>state.level===n&&!pending,id);
    if(await page.evaluate(()=>state.count)!==count){
      await page.locator('#counts button').nth(count-2).click();
      await wait(n=>state.count===n&&!pending,count);
    }
    if(await page.evaluate(()=>!!(state.mine||state.factory)?.practice)!==practice){
      await page.locator('#practice').click();
      await wait(p=>!!(state.mine||state.factory).practice===p&&!pending,practice);
    }
    await tap('r');
    await wait(()=>!pending&&!state.retry&&state.phase==='playing');
    if(await page.evaluate(()=>!!state.active))await tap('1');
    await wait(()=>!state.active);
  }
  async function leap(i,x){
    const right=await page.evaluate(([i,x])=>state.players[i].x<x,[i,x]);
    const dir=(right?'dl':'aj')[i],key='wi'[i];
    await down(dir);
    await down(key);
    await wait(([i,x,r])=>r?state.players[i].x>=x-11:state.players[i].x<=x+11,[i,x,right]);
    await up(dir);
    await up(key);
    await wait(i=>state.players[i].floor!==0&&!state.players[i].vx,i);
  }
  async function spring(p){
    const x=55+(p-1)*74;
    await wait(p=>state.mail.spring===p,p);
    if(p===1){
      await down('w');
      await wait(()=>state.mail.net[0]===12);
      await up('w');
      await wait(()=>!state.mail.armed);
      assert.equal(await page.evaluate(()=>state.mail.launched|state.mail.seals|state.mail.recoil),0);
    }
    await leap(1,x);
    await wait(()=>state.players[1].support===0);
    assert.match(await title(),/已坐稳/);
    if(p===1){
      await tap('w',75);
      await wait(()=>state.mail.recoil>0);
      assert.deepEqual(await page.evaluate(()=>[state.mail.pos[0],state.mail.seals,
        state.mail.launched,state.players[1].support,state.mail.flight[0]]),[1,0,0,0,0]);
      assert.match(await title(),/轻弹/);
    }
    if(p===3){
      for(const index of [1,2,0]){
        await page.locator('#helpLevels button').nth(index).click();
        await wait(()=>!pending);
        assert.doesNotMatch(await tip(),/按住|松手|向左|向右|跳上/);
        assert.match(await title(),/C 垫.*坐稳/);
      }
    }
    await down('w');
    await wait(()=>state.mail.net[0]===12);
    await capture('spring-'+p);
    await up('w');
    await wait(p=>(state.mail.seals&(1<<(p-1)))!==0,p);
    await wait(p=>state.mail.pad[1]===p+1,p);
    if(p===5){
      assert.match(await tip(),/F 垫/);
      await capture('spring-receive');
    }
  }
  async function post(id,returnPass=false){
    await choose(id);
    for(let p=1;p<=6;p++){
      if(id===6&&p%2)await spring(p);
      const from=p%2?'w':'i',to=p%2?'i':'w';
      await down(from);
      if(p<6)await down(to);
      await wait(p=>state.mail.net[1-p%2]===12&&(p===6||state.mail.net[p%2]===12),p);
      await up(from);
      if(p<6){
        await wait(()=>state.mail.flight[0]>0);
        await up(to);
      }
      await wait(p=>state.mail.returning||state.mail.pos[0]>p,p);
      if(p<=4&&(id===8||p%2))await leap(1-p%2,55+(p+1)*74);
    }
    if(id===6){
      await wait(()=>state.phase==='won');
      console.log('2-2 empty / short / full, three hint modes at C, F catch and stamp');
      return;
    }
    await wait(()=>state.mail.box?.mode===0);
    await leap(0,425);
    await wait(()=>state.mail.box.mode===1);
    // Board on approach to the right bumper. A held jump must never drop
    // the rider. Only a new key press chooses where to catch.
    await wait(()=>{
      const b=state.mail.box;
      return b.dir>0&&b.hook>=b.x-83&&b.hook<=b.x-54;
    });
    await down('w');
    await wait(()=>state.mail.box.mode===5);
    assert.doesNotMatch(await tip(),/再点跳/);
    // A loaded hook can make a full trip while the first press remains held.
    // The release hint belongs to the safe side of the bar.
    if(!returnPass){
      await wait(()=>state.mail.box.dir<0&&state.mail.box.x<state.mail.box.bar-16);
      assert.match(await tip(),/再点跳/);
      await wait(()=>state.mail.box.dir>0&&state.mail.box.x>state.mail.box.bar);
      assert.equal(await page.evaluate(()=>state.mail.box.mode),5);
    }
    await wait(()=>state.mail.box.hook===state.mail.box.rail_right);
    await up('w');
    await down('j');
    if(returnPass){
      // Let the hook pass overhead. Find space left of the expected landing
      // then run right on the return, not back towards the empty hook.
      await wait(()=>state.players[1].x<=154);
      await up('j');
      await wait(()=>!state.players[1].vx);
      await wait(()=>{
        const b=state.mail.box;
        return b.dir>0&&b.x<b.bar-52&&b.landing>=state.players[1].x+60;
      });
      await down('l');
    }else{
      // Lead the falling parcel by running into its projected landing.
      await wait(()=>state.mail.box.dir<0&&state.mail.box.landing<=132);
    }
    await down('w');
    await wait(()=>state.mail.box.mode===2);
    await up('w');
    assert.deepEqual(await page.evaluate(()=>[state.mail.box.swing,state.mail.box.gate]),[returnPass?1:-1,0]);
    assert.match(await title(),/没接稳/);
    assert.match(await tip(),returnPass?/回程/:/去程/);
    // Don't stall the catcher taking a screenshot. Stop inside the projected
    // shadow only after matching the parcel's direction for the required run.
    await wait(()=>{
      const b=state.mail.box;
      return b.drops||b.mode===7||(b.run>=b.run_need&&(b.landing-state.players[1].x)*b.swing<=12);
    });
    await up(returnPass?'l':'j');
    await wait(()=>state.mail.box.gate||state.mail.box.drops);
    assert.equal(await page.evaluate(()=>state.mail.box.gate),1);
    await capture(returnPass?'parcel-return':'parcel-chase');
    await down('j');
    await wait(()=>state.phase==='won');
    await up('j');
    assert.equal(await page.evaluate(()=>state.mail.box.drops),0);
    console.log('2-4 original carrier caught on the',returnPass?'return':'outbound','pass and delivered');
  }
  async function rails(){
    await choose(9);
    const drive=async(fail)=>{
      await tap('w');
      let last='';
      for(let start=Date.now();Date.now()-start<26000;){
        const s=await page.evaluate(()=>({m:state.mine,retry:state.retry,phase:state.phase}));
        if(s.retry||s.phase==='won')return s;
        const m=s.m,beat=m.section+'-'+m.beat;
        if(beat!==last&&m.due<=m.cue-4){
          if(fail&&m.section===2&&m.rail===1){
            assert.equal(m.rail_to,2);
            await down('i');
            await tap('w');
            await up('i');
          }else{
            if(m.action[0]===3)await tap('w');
            if(m.action[1]===3)await tap('i');
          }
          last=beat;
        }
        await page.waitForTimeout(15);
      }
      throw Error('Train failed to arrive');
    };
    assert.equal((await drive(true)).m.rock,1);
    await wait(()=>state.mine.rail_lost===2);
    assert.match(await tip(),/1 号车轮离开青轨.*2 号失去接应/);
    await capture('broken-rail');
    await wait(()=>!state.retry&&!state.mine.step&&state.mine.section===2);
    assert.equal((await drive(false)).phase,'won');
    console.log('3-1 manual follow-jump, front fault and trailing car, checkpoint and clear');
  }
  async function hoist(count){
    await choose(11,true,count);
    await tap('a');
    let held='',last='';
    const changed=new Set();
    const order=Array.from({length:count},(_,i)=>i);
    for(let start=Date.now();Date.now()-start<115000;){
      const s=await page.evaluate(()=>({m:state.mine,retry:state.retry,phase:state.phase}));
      const m=s.m,beat=m.section+'-'+m.beat,a=m.action[0];
      assert.equal(s.retry,0,JSON.stringify(m));
      if(s.phase==='won')break;
      if(last!==beat&&held){
        await up(held);
        held='';
      }
      if(m.rotating&&!changed.has(m.section)){
        changed.add(m.section);
        order.unshift(order.pop());
        assert.deepEqual(m.order,order);
        const label=order.slice().reverse().map(i=>i+1).join(' · ')+' 号';
        assert.ok((await tip()).includes(label),label);
        await capture('neighbors-'+(count===6?'6p-':'')+m.section);
      }
      if(!m.rotating&&last!==beat&&m.due<=m.cue-4){
        if(a>=3)await tap('w');
        else if(a){
          held=a===1?'a':'d';
          await down(held);
        }
        last=beat;
      }
      await page.waitForTimeout(12);
    }
    if(held)await up(held);
    assert.deepEqual([...changed],[2,3]);
    assert.equal(await page.evaluate(()=>state.phase),'won');
    console.log('3-3',count+'P two rotations in practice, tail leads at both hoists');
  }
  async function dispatch(){
    await choose(14);
    assert.match(await tip(),/0\/1/);
    await down('d');
    await wait(()=>state.factory.stage===1);
    await up('d');
    assert.equal(await page.evaluate(()=>state.factory.cleared),0);
    await wait(()=>state.factory.stage===2);
    assert.match(await title(),/回收/);
    await tap('r');
    await wait(()=>!state.factory.stage&&!state.factory.misses&&!pending);
    await down('l');
    await wait(()=>state.factory.flags&2);
    await tap('i',280);
    await wait(()=>state.factory.cleared===2);
    await up('l');
    await wait(()=>state.players[1].floor!==0);
    assert.match(await tip(),/1\/1/);
    assert.equal(await page.evaluate(()=>state.factory.stage),0);
    await capture('dispatch');
    await down('d');
    await wait(()=>state.factory.stage===1);
    await up('d');
    console.log('4-2 early dispatch, recovery, full crossing report, manual dispatch');
  }
  async function lift(){
    await choose(16,true);
    await down('d');
    await wait(()=>state.factory.stage===1);
    await up('d');
    await wait(()=>state.factory.stage===2);
    await down('a');
    await wait(()=>state.players[0].x<=480);
    await up('a');
    await wait(()=>state.factory.stage===3&&state.factory.travel>=58);
    assert.match(await title(),/楼下还有 2 号/);
    await tap('w');
    await wait(()=>state.factory.stage===3&&!state.factory.done);
    assert.match(await title(),/载重不足/);
    assert.equal(await page.evaluate(()=>state.factory.flags&1),0);
    await capture('lift-light');
    await wait(()=>state.factory.travel===226);
    await down('d');
    await wait(()=>state.factory.stage===4);
    await up('d');
    assert.equal(await page.evaluate(()=>state.factory.waiting),2);
    await capture('lift-return');
    await wait(()=>state.factory.stage===5&&state.factory.travel>=68);
    await tap('w');
    await wait(()=>state.factory.flags&1);
    assert.match(await title(),/守闸失压/);
    await capture('lift-fold');
    console.log('4-4 first passenger hop, return empty, then roof operator opens floor');
  }
  try{
    await page.goto(url);
    await wait(()=>state?.game_id==='snap_jump');
    for(const id of [6,8,9,11,14,16]){
      if(process.argv.length>3&&!process.argv.slice(3).includes(String(id)))continue;
      if(id<9)await post(id);
      if(id===8)await post(id,true);
      if(id===9)await rails();
      if(id===11){
        await hoist(2);
        await hoist(6);
      }
      if(id===14)await dispatch();
      if(id===16)await lift();
    }
    assert.deepEqual(errors,[]);
  }catch(e){
    console.error(await page.evaluate(()=>JSON.stringify([state.level,state.players,state.mail||state.factory||state.mine,
      document.querySelector('#task').textContent,document.querySelector('#tip').textContent])));
    await capture('round-error');
    throw e;
  }finally{await browser.close()}
}
main(process.argv[2]).catch(e=>{console.error(e);process.exitCode=1});

// SPDX-License-Identifier: Apache-2.0
// Use a disposable Play.cmd simulator. Exercise the public keyboard and
// read the latest Host state without altering the map, clock or players.
'use strict';
const assert=require('node:assert/strict');
const {chromium}=require('playwright');
const rows=['adw','jli','vft','bgy','nhu','mko'];

async function main(url){
  assert.ok(url,'Pass a disposable solo simulator URL');
  const browser=await chromium.launch({channel:process.platform==='win32'?'msedge':undefined});
  const page=await browser.newPage({viewport:{width:1280,height:850}});
  const errors=[];
  page.on('pageerror',e=>errors.push(e.message));
  page.setDefaultTimeout(6500);
  const wait=(pred,arg)=>page.waitForFunction(pred,arg);
  const down=k=>page.keyboard.down(k),up=k=>page.keyboard.up(k);
  const tip=()=>page.locator('#tip').innerText();
  const title=()=>page.locator('#task').innerText();
  const capture=async name=>{
    if(process.env.TEAM_SHOTS)await page.screenshot({path:process.env.TEAM_SHOTS+'/'+name+'.png'});
  };
  async function choose(level,n=6){
    await page.locator('#levels button').nth(level-1).click();
    await wait(id=>state.level===id&&!pending,level);
    await page.locator('#counts button').nth(n-2).click();
    await wait(n=>state.count===n&&!pending,n);
    await page.keyboard.press('r');
    await wait(()=>!pending&&state.phase==='playing'&&!state.active);
  }
  async function mode(i){
    await page.locator('#helpLevels button').nth(i).click();
    await wait(()=>!pending);
    assert.doesNotMatch(await tip(),/undefined|NaN/);
  }
  async function jumpTo(i,x){
    const right=await page.evaluate(i=>state.players[i].x,i)<x;
    const key=rows[i][+right],jump=rows[i][2];
    await down(key);await down(jump);
    await wait(([i,x,r])=>r?state.players[i].x>=x-11:state.players[i].x<=x+11,[i,x,right]);
    await up(key);await up(jump);
    await wait(i=>state.players[i].floor&&!state.players[i].vx,i);
  }
  async function stack(top,base){
    await jumpTo(top,await page.evaluate(i=>state.players[i].x,base));
    await wait(([i,j])=>state.players[i].support===j,[top,base]);
  }
  async function full(i){
    await down(rows[i][2]);
    await wait(i=>state.mail.net[i]===state.mail.net_ticks,i);
  }
  async function send(k,i,to){
    await full(i);await up(rows[i][2]);
    await wait(([k,p])=>state.mail.pos[k]===p&&!state.mail.flight[k],[k,to]);
  }
  async function cross(k,miss=false){
    await choose(6);
    assert.match(await title(),/两头/);
    const other=1-k,side=k?0:5,top=k?1:4,low=k?5:0,near=k?4:1;
    const mid=k?3:2,base=k?2:3;
    // Both ends may launch at once. Then transfer two letters in parallel.
    await stack(1,0);await stack(4,5);
    await full(0);await full(5);
    await up('w');await up('o');
    await wait(()=>state.mail.seals===33&&!state.mail.launched);
    for(const i of [1,4,0,5])await full(i);
    await up('w');await up('o');
    await wait(()=>state.mail.pos[0]===2&&state.mail.pos[1]===5);
    await full(2);await full(3);
    await up('i');await up('u');
    await wait(()=>state.mail.pos[0]===3&&state.mail.pos[1]===4);
    await up('t');await up('y');
    await wait(()=>!state.mail.armed);
    assert.match(await title(),/哪封/);
    for(const j of [1,2,0])await mode(j);
    if(!miss){
      await stack(top,side);
      await full(side);
      await wait(k=>state.mail.high_net===(1<<k),k);
      await page.keyboard.press('3');
      await up(rows[side][2]);
      await wait(()=>state.active===2);
      await page.keyboard.press('1');
      await wait(k=>!state.active&&state.mail.high_net===(1<<k),k);
    }
    await stack(mid,base);
    await full(base);
    await wait(k=>document.querySelector('#task').textContent.includes(k?'蓝':'红'),k);
    await capture(k?'blue-ready':'red-ready');
    await up(rows[base][2]);
    await wait(k=>state.mail.high===k+1&&!state.mail.launched,k);
    if(miss){
      assert.match(await title(),/补发/);
      // The low envelope can still be stamped before relaunching the high one.
      await capture('retry-high');
    }
    await full(near);
    await send(other,base,near+1);
    await full(low);
    await send(other,near,low+1);
    await send(other,low,7);
    if(miss){
      await stack(top,side);
      await full(side);
      await send(k,mid,side+1);
    }
    await wait(([k,p])=>state.mail.pos[k]===p,[k,side+1]);
    await send(k,side,7);
    await wait(()=>state.unlocked);
    await jumpTo(top,55+74*top);
    await wait(()=>state.phase==='won');
    assert.match(await page.locator('#relay').innerText(),/2\s*\/\s*2/);
    console.log('2-2',k?'blue':'red','high, opposite low, both stamped',miss?'after missing high':'with seat switching');
  }
  async function trio(direct){
    await choose(6,3);
    await stack(1,0);
    await full(2);await full(0);
    await up('w');
    await wait(()=>state.mail.seals===1&&!state.mail.launched);
    assert.match(await title(),/直送/);
    if(!direct){
      await full(1);
      await wait(()=>state.mail.dest[0]===2);
      assert.match(await title(),/隔垫/);
    }
    await send(0,0,direct?3:2);
    assert.equal(await page.evaluate(()=>state.mail.skip),+direct);
    if(!direct)await send(0,1,3);
    await up('t');
    await wait(()=>!state.mail.armed);
    console.log('2-2 3P',direct?'far net direct':'near net takes priority');
  }
  async function compact(n,k){
    await choose(6,n);
    const edge=k?0:n-1,other=k?n-1:0,mid=k?n-2:1,base=k?1:n-2;
    const key=i=>rows[i][2];
    await stack(1,0);await stack(n-2,n-1);
    await full(0);await full(n-1);
    await up(key(0));await up(key(n-1));
    await wait(()=>state.mail.seals===33&&!state.mail.launched);
    for(const i of [1,n-2,0,n-1])await full(i);
    await up(key(0));await up(key(n-1));
    await wait(()=>state.mail.pos[0]===2&&state.mail.pos[1]===5);
    await mode(2);
    assert.match(await tip(),/跟去/);
    await up(key(1));await up(key(n-2));
    await wait(()=>state.mail.pos[0]===3&&state.mail.pos[1]===4);
    if(n===5){
      await stack(2,k?1:n-2);
      await stack(2,edge);
    }else{
      const dir=rows[edge][1-k];
      await down(dir);
      await wait(i=>i?state.players[i].x>447:state.players[i].x<33,edge);
      await up(dir);
      await wait(i=>!state.players[i].vx,edge);
    }
    await full(edge);
    await wait(k=>state.mail.high_net===(1<<k),k);
    await jumpTo(1,203);await jumpTo(n-2,277);
    await stack(mid,base);
    await full(other);await full(base);
    await capture(n+'p-'+k);
    await mode(0);
    await up(key(base));
    await wait(k=>state.mail.high===k+1&&!state.mail.launched,k);
    await wait(k=>state.mail.pos[k]===state.mail.end[k],k);
    await send(1-k,base,k?6:1);
    await send(1-k,other,7);
    await send(k,edge,7);
    await wait(()=>state.unlocked);
    if(n===5)await jumpTo(2,k?129:351);
    else await jumpTo(edge,k?55:425);
    await wait(()=>state.phase==='won');
    console.log('2-2',n+'P',k?'blue':'red','high and low, both posted');
  }
  async function operate(gear){
    const {base,top}=await page.evaluate(()=>state.mail.reel);
    const dir=rows[base][2-gear];
    await down(dir);
    await wait(([g,i])=>g===2?state.players[i].x<state.mail.reel.x-13:state.players[i].x>state.mail.reel.x+13,[gear,base]);
    await up(dir);
    await wait(g=>state.mail.reel.side===g,gear);
    assert.equal(await page.evaluate(()=>state.mail.reel.gear),0);
    await mode(2);
    assert.match(await tip(),gear===2?/长扣/:/短扣/);
    await page.keyboard.press(rows[top][2],{delay:100});
    await wait(([g,i,j])=>state.mail.reel.gear===g&&state.players[i].floor&&
      (i===j||state.players[i].support===j),[gear,top,base]);
    await mode(0);
    assert.match(await page.locator('#mechanism').innerText(),gear===2?/长绳/:/短绳/);
  }
  async function reel(gear,n=6){
    await choose(8,n);
    // Release envelopes two beats apart, as soon as C is free.
    const total=Math.floor(n/2);
    for(let beat=0;beat<4+2*total;beat++){
      const senders=[beat,beat-2,beat-4].slice(0,total).filter(i=>i>=0&&i<6);
      for(const i of senders){
        await full(i%n);
        if(i<5)await full((i+1)%n);
      }
      for(const i of senders)await up(rows[i%n][2]);
      await wait(([t,count])=>state.mail.returning||state.mail.pos.slice(0,count).every((p,k)=>
        p===Math.max(0,Math.min(7,t-2*k+2))),[beat,total]);
      if(n<6){
        const runner=beat-(total-1)*2;
        if(runner>=0&&runner+n<6){
          await stack(runner,(runner+2)%n);
          await jumpTo(runner,55+74*(runner+n));
        }
      }else if(beat===5&&gear===2){
        // Save the receivers' nets. 1+2 should be free to work the reel
        // before the final envelope has been delivered.
        await page.keyboard.press('3');
        await wait(()=>state.active===2);
        await up('t');await up('u');
        await page.keyboard.press('1');
        await wait(()=>!state.active&&state.mail.reel?.gear===0);
        assert.deepEqual(await page.evaluate(()=>state.mail.pos),[7,5,3]);
        await capture('reel-first');
        await stack(0,1);
        await operate(gear);
        assert.deepEqual(await page.evaluate(()=>state.mail.pos),[7,5,3]);
      }
    }
    await wait(()=>state.mail.returning&&!pending);
    assert.ok(await page.evaluate(()=>!clipped.size&&!state.mail.armed));
    if(n<6){
      const {base,top,x}=await page.evaluate(()=>state.mail.reel);
      assert.equal(base===top,!!(n%2));
      assert.equal(x,n===5?129:277);
      if(base!==top)await stack(top,base);
      await capture(n+'p-reel');
      await operate(gear);
      console.log('2-4',n+'P',base===top?'single':'paired','reel',gear===2?'long':'short');
      return;
    }
    await stack(4,5);
    if(gear===1){
      assert.match(await title(),/空钩/);
      await stack(0,1);
      await operate(gear);
    }
    await wait(()=>state.mail.box.mode===1);
    await wait(()=>state.mail.box.dir>0&&state.mail.box.hook>state.mail.box.x-85&&
      state.mail.box.hook<state.mail.box.x-50);
    await page.keyboard.press('u',{delay:145});
    await wait(()=>state.mail.box.mode===5);
    await capture(gear===1?'short-hook':'long-hook');
    assert.match(await page.locator('#mechanism').innerText(),gear===2?/长绳/:/短绳/);
    console.log('2-4',gear===2?'early long rope, net handovers':'parked hook, short rope','and boarding');
  }
  try{
    await page.goto(url);
    await wait(()=>state?.game_id==='snap_jump');
    if(!process.argv[3]||process.argv[3]==='6'){
      await cross(0);
      await cross(1,true);
    }
    if(!process.argv[3]||process.argv[3]==='3'){
      await trio(false);
      await trio(true);
    }
    for(const n of [4,5])if(!process.argv[3]||Number(process.argv[3])===n){
      await compact(n,0);
      await compact(n,1);
    }
    if(!process.argv[3]||process.argv[3]==='8'){
      await reel(2);
      await reel(1);
    }
    for(const n of [3,4,5])if(!process.argv[3]||process.argv[3]==='8-'+n)
      await reel(n===5?1:2,n);
    assert.deepEqual(errors,[]);
  }catch(e){
    console.error(await page.evaluate(()=>[state?.players,state?.mail,
      document.querySelector('#task').textContent,document.querySelector('#tip').textContent]));
    await capture('team-error');
    throw e;
  }finally{await browser.close()}
}
main(process.argv[2]).catch(e=>{console.error(e);process.exitCode=1});

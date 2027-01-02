// SPDX-License-Identifier: Apache-2.0
// Run with an idle Duo or Six room. Use another player's rendered card,
// never mine.action / next / pull or a prerecorded route, to choose a key.
'use strict';
const assert = require('node:assert/strict');
const { setTimeout: wait } = require('node:timers/promises');
const { chromium } = require('playwright');
const bindings = [
  ['a','d','w'], ['ArrowLeft','ArrowRight','ArrowUp'], ['j','l','i'],
  ['f','h','t'], ['z','c','x'], ['v','n','b']
];

async function observe(page) {
  return page.evaluate(() => {
    const s = views[0].state, m = s.mine;
    const {section, beat, due, cue, order, transfer, linked, hung} = m;
    const out = {section, beat, due, order, transfer, linked, hung, retry:s.retry, phase:s.phase};
    if (s.retry || s.phase==='won' || (!transfer && (due>cue-2 || due<10))) return out;
    if (!views.every(v => v.state.mine.section===section && v.state.mine.beat===beat &&
      v.state.mine.transfer===transfer && (transfer || v.state.mine.due<=cue))) return out;
    const images = views.map(v=>v.ctx.getImageData(0,0,360,80).data);
    function read(seat,x) {
      const p=images[seat], offset=4*(360*58+x-13);
      const [r,g,b]=p.subarray(offset,offset+3);
      if (r>215 && b>170) return '?';
      if (r>215 && g>150) return p[4*(360*48+x-10)]<80?'low':'high';
      if (g>200 && b>185) return 'small';
      if (g>200 && b<175) return 'green';
      return '';
    }
    out.cards=order.map((seat,pos)=>{
      const x=order.length===6?355-46*pos:330-54*pos;
      return [read(seat,x),read(order[pos^1],x)];
    });
    return out;
  });
}

async function play(page,level,n) {
  const seq=await page.evaluate(()=>Math.max(...views.map(v=>v.state.seq)));
  await page.locator('#levels button').filter({hasText:'3-'+(level-8)}).click();
  await page.waitForFunction(([l,start])=>ready() && views.every(v=>v.state.seq>start+3 &&
    v.state.level===l&&!v.state.mine.step),[level,seq]);
  await page.keyboard.press('d',{delay:150});
  await page.waitForFunction(()=>views.every(v=>v.state.mine.step>0),null,{timeout:3000});
  const held = new Map(), deadline=Date.now()+145000;
  let last='', calls=0, catches=0;
  async function release() {
    await Promise.all([...held.values()].map(k=>page.keyboard.up(k)));
    held.clear();
  }
  async function hold(seat,side) {
    const k=bindings[seat][side];
    held.set(seat,k);
    await page.keyboard.down(k);
  }
  const tap=seat=>page.keyboard.press(bindings[seat][2],{delay:74});
  try {
    while (Date.now()<deadline) {
      const s=await observe(page);
      assert.ok(!s.retry&&!s.hung, JSON.stringify({level, n, last,s}));
      if (s.phase==='won') {
        await page.waitForFunction(()=>views.every(v=>v.state.phase==='won'));
        assert.equal(calls,n*(level===12?15:12));
        assert.equal(catches,level===12?n*2:0);
        console.log('PASS',n,'players',level,'calls',calls,'hook replies',catches, 'order',s.order);
        return;
      }
      const id=[s.section,s.beat,s.transfer].join('/');
      if (id!==last && held.size) await release();
      if (id===last || !s.cards) { await wait(15); continue; }
      if (s.transfer) {
        // Negotiate different first ends. Hold the lever until the caller
        // actually sees the response, including the final shared lift.
        for(let wave=0;wave<2;wave++){
          const targets=[];
          for(let front=0;front<n;front+=2) {
            const rearFirst=s.section===2 || front%4===2;
            const pos=front+(rearFirst?1-wave:wave);
            targets.push(pos);
            await hold(s.order[pos^1],pos===front?1:0);
          }
          const signal=Date.now()+4500;
          for(;;){
            const f=await observe(page);
            assert.ok(Date.now()<signal,'missing partner light '+JSON.stringify(f));
            if (f.cards && targets.every(p=>f.cards[p][1]==='green')) {
              for(const p of targets) assert.notEqual(f.cards[p][0],'green','own green leaked');
              break;
            }
            await wait(18);
          }
          await wait(190);
          await Promise.all(targets.map(p=>tap(s.order[p])));
          catches+=targets.length;
          await page.waitForFunction(({section,targets})=>{
            const m=views[0].state.mine;
            return m.section>section || targets.every(p=>m.linked&(1<<p));
          },{section:s.section,targets},{timeout:2500});
          await release();
        }
      } else {
        const needs=s.cards.map(([own,call])=>{
          if(call) {
            assert.equal(own,'?',JSON.stringify(s));
            calls++;
          }
          return call;
        });
        // Pick a side by the neighbours' requested heights. The game
        // accepts either safe direction when there is no jump to service.
        await wait(90);
        await Promise.all(needs.map((card,p)=>{
          if(card!=='low')return;
          const front=needs[p-1], back=needs[p+1];
          return hold(s.order[p],front==='high'||back==='small'?1:0);
        }));
        await wait(38);
        await Promise.all(needs.map((card,p)=>{
          if (card==='high'||card==='small')return tap(s.order[p]);
        }));
      }
      last=id;
    }
    throw Error('Timeout '+last);
  } finally { await release(); }
}

async function main(url) {
  const browser=await chromium.launch({channel:process.platform==='win32'?'msedge':undefined});
  try {
    const page=await browser.newPage({viewport:{width:1360,height:960}});
    const errors=[];
    page.on('pageerror',e=>{if(!errors.length)console.error(e.message);errors.push(e.message);});
    await page.goto(url);
    await page.waitForFunction(()=>ready());
    const n=await page.evaluate(()=>views.length);
    assert.ok(n===2||n===6);
    try {
      for (const level of [11,12]) await play(page,level,n);
    } catch(e) {
      console.error(await page.evaluate(()=>views.map(v=>[v.state.seq,v.state.level,
        v.state.mine?.step,v.state.mine?.due,v.state.mine?.beat,v.state.mine?.transfer,v.state.retry,v.state.phase])));
      throw e;
    }
    assert.deepEqual(errors,[]);
  } finally {await browser.close();}
}
main(process.argv[2]).catch(e=>{ console.error(e); process.exitCode=1; });

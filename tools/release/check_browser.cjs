// SPDX-License-Identifier: Apache-2.0
// Pass the extracted HTML filename. No simulator or web server should be running.
const {chromium}=require('playwright');
const {pathToFileURL}=require('node:url');
const assert=require('node:assert/strict');

async function check(file) {
  const browser=await chromium.launch({channel:process.env.BROWSER_CHANNEL||undefined,headless:true});
  try {
    const page=await browser.newPage({viewport:{width:1200,height:890},hasTouch:true,offline:true});
    page.setDefaultTimeout(8000);
    const problems=[];
    page.on('pageerror',error=>problems.push(String(error)));
    page.on('console',msg=>{if(msg.type()==='error')problems.push(msg.text())});
    page.on('request',request=>{if(/^https?:/.test(request.url()))problems.push(request.url())});
    await page.goto(pathToFileURL(file).href);
    const tap=async(x,y)=>{
      const b=await page.locator('#screen').boundingBox();
      await page.touchscreen.tap(b.x+x*b.width/480,b.y+y*b.height/480);
    };
    const panel=pageId=>page.waitForFunction(id=>state?.ui?.page===id,pageId);
    await panel(10);
    await tap(240,415);
    await panel(11);
    await tap(84,136);
    await panel(3);
    await tap(240,403);
    await panel(0);
    const initial=await page.evaluate(()=>state.players.map(p=>p.x));
    assert.equal(initial.length,2);
    await page.keyboard.down('d');
    await page.keyboard.down('l');
    await page.waitForFunction(xs=>state.players.every((p,i)=>p.x>xs[i]+2),initial);
    await page.keyboard.up('l');
    await page.keyboard.up('d');
    await page.keyboard.press('p');
    await page.waitForFunction(()=>state.phase==='paused');
    await page.keyboard.press('p');
    await page.waitForFunction(()=>state.phase==='playing');
    console.log('PASS offline title, touch picker, two keyboard players, pause and resume');
    for(let n=2;n<=6;n++) {
      if(n!==2)await page.locator('#counts button').nth(n-2).click();
      await page.waitForFunction(n=>state.count===n,n);
      for(let room=1;room<=16;room++){
        await page.locator('#levels button').nth(room-1).click();
        await page.waitForFunction(([n,room])=>state.level===room && state.players.length===n &&
          state.ui.page===0 && state.phase==='playing',[n,room]);
      }
      console.log('PASS 16 level starts with',n,'players');
    }
    assert.deepEqual(problems,[]);
    console.log('PASS no network requests or browser errors');
  }finally{await browser.close()}
}
check(process.argv[2]).catch(error=>{console.error(error);process.exitCode=1});

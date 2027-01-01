// SPDX-License-Identifier: Apache-2.0
// Run with Node and Playwright. The approved design is the source of the
// separate layers and poses. The game animates them on its own 60 Hz clock.
'use strict';
const {chromium} = require('playwright');
const fs = require('node:fs');
const path = require('node:path');
const {pathToFileURL} = require('node:url');
const root = path.resolve(__dirname, '../..');

async function bake() {
  const browser = await chromium.launch(process.platform === 'win32' ? {channel:'msedge'} : {});
  try {
    const page = await browser.newPage({viewport:{width:480,height:480}});
    await page.addInitScript(() => { window.requestAnimationFrame = () => 0; });
    await page.goto(pathToFileURL(path.join(root,'docs/concepts/title.html')).href);
    const art = await page.evaluate(async () => {
      await document.fonts.ready;
      const out = document.createElement('canvas');
      out.width=out.height=480;
      const ctx=out.getContext('2d',{willReadFrequently:true});
      const sprites=[], labels={}, words=[];
      function mark(name) { labels['TITLE_'+name]=sprites.length; }
      function sprite(w,h,draw) {
        c.clearRect(0,0,480,480);
        draw();
        ctx.clearRect(0,0,w,h);
        ctx.drawImage(screenCanvas,0,0,w*2,h*2,0,0,w,h);
        const rgba=ctx.getImageData(0,0,w,h).data;
        sprites.push([w,h,words.length]);
        for(let y=0;y<h;y++){
          let last=-1,n=0;
          const flush=()=>{
            if(n)words.push(((last>>>16)<<12)|n,last&65535);
          };
          for(let x=0;x<w;x++){
            const k=4*(y*w+x), a=Math.round(rgba[k+3]/17);
            const color=a ? (a<<16)|((rgba[k]>>3)<<11)|((rgba[k+1]>>2)<<5)|(rgba[k+2]>>3) : 0;
            if(last!==color){flush();n=0;last=color}
            n++;
          }
          flush();
        }
      }
      mark('SKY');sprite(480,480,()=>{landscape(0,0,true);ground(0)});
      mark('LOGO');
      for(let j=0;j<=4;j++)sprite(480,182,()=>logo(0,j/4,j/4,j?0.1:-1,true));
      mark('BELL');
      for(let j=-4;j<=4;j++)sprite(116,72,()=>local(-181,-15,0,1,()=>bell(0,j*.12,abs(j)/4)));
      mark('KEY');
      for(let j=0;j<4;j++)sprite(408,106,()=>local(-36,-372,0,1,()=>startKey(0,j&1,j>=2)));
      mark('WIPE');
      for(let j=1;j<=6;j++)sprite(480,480,()=>local(240,240,.9,ease(j/6)*80,
        ()=>path(sparkle,yellow,navy,.2)));
      mark('FAN');
      for(let j=0;j<21;j++)sprite(120,120,()=>local(60,60,0,.87,()=>sails(j/15)));
      mark('BURST');
      for(let j=0;j<20;j++)sprite(480,320,()=>burst(j/20));
      const motion=[[],[]],actors=[[],[]];
      for(let who=0;who<2;who++)for(let tick=0;tick<336;tick++){
        const row=[],t=tick/60,age=t-impact;
        scene(t,who,false,(id,x,y,...pose)=>{
          const slot=row.length;
          row.push(Math.round(x),Math.round(y),0);
          actors[id].push({row,slot,pose});
        });
        const swing=sin(t*tau/2.8)*.14+(age>=0?.58*sin(age*31)*Math.exp(-3*age):0);
        row.push(Math.round(4*curve((age+.025)/.30)),4+Math.round(swing/.12));
        motion[who].push(row);
      }
      // Select representative arm, eye, tilt and compression poses. Positions
      // and feet stay on the original arcs, independent of pose quantisation.
      const weights=[45,61,14,3,12,12,6];
      const distance=(a,b)=>a.reduce((sum,v,i)=>sum+((v-b[i])*weights[i])**2,0);
      actors.forEach((all,id)=>{
        let next=all[0];
        for(let j=0;j<28;j++){
          const pose=next.pose;
          const index=sprites.length;
          sprite(126,106,()=>robot(id,63,95,...pose));
          for(const sample of all){
            const d=distance(sample.pose,pose);
            if(j===0||d<sample.err){sample.err=d;sample.row[sample.slot+2]=index}
          }
          next=all.reduce((a,b)=>a.err>b.err?a:b);
          if(next.err<2)break;
        }
      });
      return {labels,sprites,motion,words};
    });
    const rows = [
      '// Generated from docs/concepts/title.html by tools/art/bake_title.cjs.',
      'enum { '+Object.entries(art.labels).map(([k,v])=>k+'='+v).join(', ')+' };',
      'static const sprite_t title_sprites[]={',
      ...art.sprites.map(s=>'{'+s+'},'),'};',
      'static const sj_title_pose_t title_motion[2][SJ_TITLE_TICKS]={',
      ...art.motion.map(frames=>'{\n'+frames.map(([x,y,i,a,b,j,m,n])=>
        '{{'+x+','+y+','+i+'},{'+a+','+b+','+j+'},'+m+','+n+'},').join('\n')+'\n},'),
      '};','static const uint16_t title_runs[]={'
    ];
    for(let k=0;k<art.words.length;k+=32) rows.push(art.words.slice(k,k+32).join(',')+',');
    rows.push('};','');
    fs.writeFileSync(path.join(root,'components/app_game_runtime/private/title_art.inc'),rows.join('\n'));
    console.log(art.sprites.length+' sprites, '+art.words.length*2+' bytes of RGB565 runs');
  } finally { await browser.close(); }
}
bake().catch(error=>{console.error(error);process.exitCode=1});

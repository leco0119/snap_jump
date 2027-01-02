// SPDX-License-Identifier: Apache-2.0
// Share the gameplay SVGs and the original title study’s lettering and arcs.
// The actual landscape, interaction, animation and controls run in native C.
'use strict';
const {assets, ink, paper, yellow:gold} = require('./bake.cjs');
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
    const pieces=assets.filter(a=>/^(hero[01]_[012]|eyes|blink|smile|foot|bell1)$/.test(a.name));
    const art = await page.evaluate(async ({pieces,ink,gold,paper}) => {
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
      // Re-rasterize the actual meadow sprites at title size. Faces, hats and
      // boots remain separate in the source so an edit to a level carries over.
      const sheet={};
      await Promise.all(pieces.map(async ({name,w,h,source})=>{
        const image=new Image();
        image.src='data:image/svg+xml;charset=utf-8,'+encodeURIComponent(
          source.replace('width="'+w+'" height="'+h+'"','width="'+w*3+'" height="'+h*3+'"'));
        await image.decode();
        sheet[name]=image;
      }));
      const place=(name,x,y)=>c.drawImage(sheet[name],x,y,sheet[name].width/2,sheet[name].height/2);
      mark('LOGO');
      sprite(480,144,()=>{
        // The original hand-drawn lettering, in the same two solid fills and
        // dark keyline as the wooden jump signs. Leave the middle for the bell.
        c.save();
        c.font='900 18px "Segoe UI Black", "Arial Black", sans-serif';
        c.letterSpacing='2px';
        c.textAlign='center';c.textBaseline='middle';c.fillStyle=ink;
        c.fillText('SNAP & JUMP',241,22);
        for(const dir of [-1,1]) local(240,22,0,1,()=>{
          c.scale(dir,1);
          line('M86 0h22',ink,3);
          oval(117,0,2.2,2.2,ink);
        });
        c.restore();
        const xy=[[63,90,-.09],[151,82,-.04],[240,78,0],[320,82,.045],[411,91,.095]];
        for(const [dy,extra] of [[3,9],[0,9],[0,0]])xy.forEach(([x,y,angle],i)=>{
          local(x,y,angle,.92,()=>{
            c.translate(-41,-41);
            line(glyphs[i],extra?ink:i<2?gold:paper,letters[i][5]+extra);
            if(!extra && i<2)box(i?10:11,23,i?5:7,31,1,ink);
          });
        });
      });
      mark('BELL');
      for(let j=-4;j<=4;j++)sprite(84,72,()=>local(42,10,j*.12,1,()=>place('bell1',-19.5,-6)));
      mark('WIPE');
      for(let j=1;j<=6;j++)sprite(480,480,()=>local(240,240,.9,ease(j/6)*80,
        ()=>path(sparkle,gold,ink,.2)));
      const frames=[];
      for (let id=0;id<2;id++) {
        frames[id]={};
        for(const name of ['stand','blink','left','right','bend','air','happy','cheer']){
          frames[id][name]=sprites.length;
          const air=name==='air'||name==='cheer',run=name==='left'||name==='right';
          const face=name==='blink'?'blink':name==='happy'||name==='cheer'?'smile':'eyes';
          sprite(78,86,()=>{
            place('foot',16-(air?5:0),67-(air?4:name==='left'?7:0));
            place('foot',42+(air?5:0),67-(name==='right'?7:0));
            const lift=air||run?-2:name==='bend'?3:0;
            place('hero'+id+'_'+(air?1:run?2:0),1.5,1+lift);
            place(face,39-(face==='smile'?15:face==='eyes'?12:14)+(id?-1:1),45+lift);
          });
        }
      }
      const motion=[[],[]];
      for(let who=0;who<2;who++)for(let tick=0;tick<336;tick++){
        const row=[],t=tick/60,age=t-impact;
        scene(t,who,false,(id,x,y,_lean,bend,_lift,_look,grin,blink,stride)=>{
          const perched=id===who && tick>=88 && tick<120;
          const flying=y<349 && !perched;
          const state=flying ? (grin?'cheer':'air') : blink?'blink' : bend>.055?'bend' :
            abs(stride)>.10 ? (stride>0?'right':'left') : grin?'happy':'stand';
          const feet=perched ? min(y+2,277) : y;
          row.push(Math.round(x),Math.round(feet),frames[id][state]);
        });
        const swing=sin(t*tau/2.8)*.09+(age>=0?.52*sin(age*31)*Math.exp(-3*age):0);
        row.push(Math.round(4*curve((age+.025)/.30)),4+Math.round(swing/.12));
        motion[who].push(row);
      }
      return {labels,sprites,motion,words};
    }, {pieces,ink,gold,paper});
    const rows = [
      '// Generated by tools/art/bake_title.cjs from the meadow art and title study.',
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

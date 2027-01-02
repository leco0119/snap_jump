// SPDX-License-Identifier: Apache-2.0
// Original meadow illustrations. Bake static sprites only; all composition,
// character poses, animation and gameplay are native C.
const fs = require('node:fs');
const path = require('node:path');
const ink='#202f4a', paper='#fff6da', yellow='#ffcf52', mint='#75e5be';
const coats=['#56bcff','#ff994c','#89dc71','#ff8fa8','#bc9aff','#3aded0'];
const box=(x,y,w,h,c,r=0,b='none',t=0)=>'<rect x="'+x+'" y="'+y+'" width="'+w+'" height="'+h+'" fill="'+c+'" rx="'+r+'" stroke="'+b+'" stroke-width="'+t+'"/>';
const dot=(x,y,r,c,b='none',t=0)=>'<circle cx="'+x+'" cy="'+y+'" r="'+r+'" fill="'+c+'" stroke="'+b+'" stroke-width="'+t+'"/>';
const draw=(d,c=ink,t=3,f='none')=>'<path d="'+d+'" stroke="'+c+'" stroke-width="'+t+'" fill="'+f+'"/>';
const at=(x,y,a,s=1,r=0)=>'<g transform="translate('+x+' '+y+') rotate('+r+') scale('+s+')">'+a+'</g>';
const times=(n,fn)=>Array.from({length:n},(_,i)=>fn(i)).join('');
const assets=[];
function asset(name,w,h,x,y,graphic) {
    assets.push({name,w,h,source:'<svg xmlns="http://www.w3.org/2000/svg" width="'+w+'" height="'+h+'" viewBox="'+x+' '+y+' '+w+' '+h+'"><g stroke-linejoin="round" stroke-linecap="round">'+graphic+'</g></svg>'});
}

const hills=draw('M-2 280Q50 157 117 225T228 226Q338 99 412 190T570 202V480H0Z','none',0,'#6bcabd')
    +draw('M0 281Q62 203 160 283T339 244Q384 195 550 281V480H0Z','none',0,'#48b29f');
const trees=times(24,i=>at(5+i*24,318-(i*13%48),draw('M0 0v36','#398983',6)+draw('M-14 16L0-27 14 16Z','none',0,i%2?'#409f8c':'#47a58f'),.7+i%3*.14));
asset('hills',552,480,0,0,box(0,0,552,480,'#91dfeb')+dot(396,68,34,'#ffe08c')+hills+trees+
    draw('M0 358Q76 312 140 344T380 326L552 313V480H0Z','none',0,'#62bb78'));
asset('cloud',116,56,-58,-34,dot(-30,1,17,paper)+dot(-7,-8,24,paper)+dot(20,-3,16,paper)+box(-55,1,110,17,paper,9));
asset('puff',74,34,-37,-20,dot(-11,-4,13,paper)+dot(8,-1,10,paper)+box(-33,0,66,9,paper,5));
asset('tower',72,117,-36,-23,draw('M-30 92L-18-3H18L30 92Z','#5baab1',3,'#c9e3c8')+
    draw('M-25 0L-6-18Q0-22 6-18L25 0Z','#5baab1',3,'#f0a084')+
    box(-6,30,12,19,'#78b7b0',6)+box(-8,67,16,25,'#79b4a9',7));
const blade=draw('M0-2V-53','#52a7ac',3)+draw('M0-17H11L13-53H0Z','#52a7ac',2,'#ffe9bd')+draw('M1-44h11M1-29h10','#ef9d6c',2);
for(let i=0;i<16;i++)asset('mill'+i,114,114,-57,-57,times(4,j=>at(0,0,blade,1,j*90+i*90/16))+dot(0,0,7,'#e8a15c','#5baab1',3));
const soil='<defs><pattern id="dirt" width="61" height="51" patternUnits="userSpaceOnUse">'+box(0,0,61,51,'#e9a967')+
    draw('M3 9h13m13 16h15M12 42h6','#d08752',5)+dot(52,4,2,'#ffd58b')+dot(4,25,3,'#ffcf81')+'</pattern></defs>';
function grass(w,h) {
    return soil+box(3,6,w-3,h,'url(#dirt)')+box(3,19,w-3,16,'#c77e53')+
      draw('M4 20V'+h,ink,4)+box(2,2,w-2,23,'#67bb61',7,ink,4)+
      times(Math.floor((w-12)/29),i=>dot(18+i*29,18,8,'#67bb61'))+
      box(5,5,w-5,7,'#c6f176',3);
}
asset('bank',230,118,0,0,grass(230,118));
asset('ridge',486,246,0,0,grass(486,246));
asset('flowers',74,39,-37,-38,times(3,i=>at(-21+i*22,0,draw('M0 0v-18M0-5l-8-7','#32855e',3)+times(5,j=>at(0,-18,dot(0,-5,4,i===1?'#ff9063':paper),1,j*72))+dot(0,-18,4,yellow),[.65,1,.78][i])));
asset('tuft',76,37,-38,-36,draw('M-33 0L-36-18-20-10-17-27-8-14 3-31 11-10 26-24 23-9 35-13 31 0Z','#358951',3,'#9cdb5c')+draw('M-29-9l12 6m20-16-3 11m20-6-4 9','#d2f578',3));
asset('plate',220,48,0,0,box(2,2,216,13,'#a96945',5,ink,3)+box(4,3,212,5,'#ffd784',2)+box(7,12,206,32,ink,8)+
    times(2,i=>dot(17+186*i,27,3,'#b3af9a')));
asset('off',24,24,-12,-12,dot(0,0,10,'#495269','#fad38a',2.5)+dot(-2,-2,4,'#596680'));
asset('on',24,24,-12,-12,dot(0,0,10,mint,'#d6ffdf',2)+draw('M-5-1l4 5 7-9','#157657',2.5));
asset('gate',36,64,-18,-63,box(-6,-42,12,43,'#986341',3,ink,3)+box(-16,-43,32,30,yellow,6,ink,3)+
    draw('M-9-42v-8a9 9 0 0 1 18 0v8',ink,5)+dot(0,-31,4,ink)+draw('M0-30v8',ink,3));
asset('step',82,48,0,0,draw('M77 15L45 42 5 15',ink,5,'#52bfaa')+draw('M18 21l26 9 23-9','#ffefb2',4)+box(2,2,78,15,yellow,4,ink,4)+box(7,5,67,4,'#fff2b9',2));
asset('arrow',38,24,-19,-12,draw('M-15-8H15L0 9Z',ink,3,yellow));
asset('beside',24,38,-12,-19,draw('M-8-15V15L9 0Z',ink,3,yellow));
asset('chevron',33,32,-16,-16,draw('M-11-8L0 3 11-8v9L0 12-11 1Z',ink,2.5,paper));
asset('star',26,26,-13,-13,draw('M0-12Q2-2 12 0Q2 2 0 12Q-2 2-12 0Q-2-2 0-12','none',0,'#fffde7'));
asset('foot',13,10,0,0,box(0,0,13,10,ink,4));
asset('dust',13,13,0,0,dot(6,6,5.3,paper));
asset('pad',62,17,-31,-8,box(-29,-6,58,11,yellow,5,ink,3)+draw('M-21-2h42',paper,2));
asset('help',44,34,-22,-17,box(-19,-15,38,29,mint,8,ink,3)+draw('M-8 2l8-8 8 8M0-4v11',ink,4));
asset('trail',47,29,0,0,draw('M4 14h33M28 4l11 10-11 10','#bf794a',7)+draw('M4 13h33M28 3l11 10-11 10','#ffdb92',5));
asset('shadow',44,10,0,0,'<ellipse cx="22" cy="5" rx="21" ry="4" fill="#192738" opacity=".28"/>');
asset('brim',50,10,0,0,box(1,1,48,8,mint,4,ink,2)+box(5,3,40,2,paper,1));
asset('fold',14,47,0,0,box(2,2,11,43,yellow,4,ink,3)+draw('M7 9v24',paper,2));
asset('finish',215,60,0,0,box(0,0,215,24,yellow,4,ink,3)+times(17,i=>box(5+12*i,4+i%2*8,12,8,ink))+
  draw('M4 25Q110 65 213 25',ink,2)+times(9,i=>at(18+i*22,31+13*Math.sin(i*Math.PI/8),draw('M-7 0h14L0 12Z',ink,1.5,[mint,yellow,'#ff8f76'][i%3]),1,(4-i)*-4)));
asset('flagpole',20,115,-10,-114,draw('M0-4V-105',ink,5)+dot(0,-105,6,yellow,ink,3)+box(-8,-7,16,8,ink,2));
for(let j=0;j<3;j++) asset('flag'+j,64,44,-62,0,draw('M0 4Q-14 '+(j*5-5)+'-31 5T-59 5L-43 21-59 37Q-43 '+(40-j*4)+'-29 37T0 36Z',ink,3,yellow)+draw('M-32 19l8 7 12-13',ink,4));
// Use all the space between the shoulder support strip and the visor.
// The same high-contrast numbers appear on mine carts even when ducking.
const hats=[
  'M-18-27Q-18-52 0-52T18-27Z',
  'M-17-27V-43Q-17-51-9-51H9Q17-51 17-43V-27Z',
  'M-18-27L-14-45 0-52 14-45 18-27Z',
  'M-17-27L-18-52-9-48Q0-53 9-48L18-52 17-27Z',
  'M-18-27L-18-43-9-51H9L18-43 18-27Z',
  'M-17-27L-13-51H13L17-27Z'
];
const digits=[
  'M-4-41L1-44V-31M-4-31H5',
  'M-5-41C-3-46 5-45 5-41C5-37 0-37-5-31H5',
  'M-4-44H4L-1-38Q5-39 5-35C5-30 0-30-5-32',
  'M3-31V-44L-6-35H6',
  'M4-44H-4L-5-38C1-40 5-39 5-35Q5-29-5-32',
  'M3-44Q-5-44-5-35C-5-29 5-29 5-35C5-40-2-40-5-36'
].map(d=>draw(d,'#181731',3.6));
for(const [i,c] of coats.entries()){
  for(const [j,arms] of ['M-14-19l-5 6m33-6 5 6','M-14-19l-7-7m35 7 7-7','M-14-19l-6 6m34-6 7-6'].entries()){
    const robot=draw(arms,ink,5)+box(-15,-34,30,26,c,9,ink,3)+box(-11,-26,22,13,ink,6)+
      draw(hats[i],ink,3,c)+draw('M-18-27H18',ink,3)+digits[i];
    asset('hero'+i+'_'+j,50,56,-25,-54,robot);
  }
}
digits.forEach((d,i)=>asset('number'+i,16,18,-8,-46,d));
asset('eyes',17,9,-8,-5,draw('M-5-1v3M5-1v3',paper,3.6));
asset('blink',19,7,-9,-4,draw('M-7 0h4M3 0h4',paper,2));
asset('smile',20,8,-10,-4,draw('M-8 1q3-5 6 0M2 1q3-5 6 0',paper,2));
// The brook tiles exactly at x=0 and x=64. Move its foam by a quarter wave per frame.
{
  const pool='#39c9c3', deep='#268fa9';
  asset('water',64,150,0,0,
    box(0,0,64,150,pool)+
    draw('M0 33q16 7 32 0t32 0v117H0Z','none',0,'#32b4bc')+
    draw('M0 74q16-8 32 0t32 0v76H0Z','none',0,'#2ba2b6')+
    draw('M0 113q16 9 32 0t32 0v37H0Z','none',0,deep)+
    draw('M9 18h18m9 7h5M17 57h7m10 3h15M6 90h7m39-4h4','#5dd7cf',3)+
    draw('M42 43h12M9 68h7M28 98h16','#2399ad',4)+
    dot(13,43,3,'none','#7bdfd5',1.7)+dot(19,36,1.5,'#9cedd9')+
    dot(51,96,2.5,'none','#5ecacb',1.6)+dot(47,104,1.5,'#76d7d2')+
    draw('M18 148q-20-18-9-39 1 15 8 18-1-11 9-23-5 21-2 26 2-7 11-10-11 14-10 28Z','none',0,'#247e98')+
    draw('M0 140q16-7 32 0t32 0v10H0Z','none',0,'#217892')+
    draw('M36 139q9-17 21 0Z','none',0,'#267f96')+draw('M44 134h4','#44acb7',2));
  for(let i=0;i<4;i++){
    const crest=draw('M0 6q8-5 16 0t16 0 16 0 16 0v14H0Z','none',0,pool)+
      draw('M0 6q8-5 16 0t16 0 16 0 16 0','#aaffea',4)+
      draw('M3 5q5-3 10 0M35 5q5-3 10 0',paper,2.5)+
      draw('M19 14h8M51 14h8','#69ead4',2.5);
    asset('wave'+i,64,18,0,0,at(i*8-64,0,crest)+at(i*8,0,crest));
  }
}

// The top of each crossing is the walkable surface.
asset('plank',21,30,0,0,
  box(0,12,21,13,ink)+box(0,16,21,6,'#c98750')+
  draw('M3 21l5-5m5 5 5-5','#f3bc71',2.5)+
  box(1.5,1.5,18,17,'#c27a43',3,ink,3)+box(3,3,15,9,'#eeaf61',1.5)+
  draw('M5 5h11','#ffe29c',3)+dot(10.5,11,2,'#82543b')+
  draw('M9 19v6m4-6v6',ink,6)+draw('M9 19v6m4-6v6','#ffdf9b',3));
asset('deck',21,24,0,0,
  box(0,6,21,16,ink)+box(0,10,21,9,'#398b87')+
  draw('M1 12l9 6 10-6',mint,3)+box(0,0,21,13,ink)+
  box(0,3,21,7,yellow)+box(0,3,21,3,'#fff0a0')+draw('M1 3v7','#d98b3f',2));
asset('post',16,57,0,0,
  box(2,2,12,53,'#b67245',3,ink,3)+draw('M6 8v40','#f3b768',3)+
  draw('M10 22v6m0 8v8','#8c543c',2)+
  box(1.5,4,13,12,'#d28a4b',2,ink,3)+draw('M4 8h8m-8 4h8','#ffe297',2.5));

// Enamel wind bells share the six hat colors. The clapper lights up when rung.
for(let n=0;n<=coats.length;n++){
  const lit=n<coats.length;
  asset(lit?'bell'+n:'bellOff',26,32,0,0,
    dot(13,5,3.4,'none',ink,2.6)+
    dot(13,25.5,4.5,lit?yellow:'#8498a1',ink,2.5)+
    draw('M4 19C7 16 3 6 13 6S19 16 22 19Q27 24 20 24H6Q-1 24 4 19Z',ink,2.8,lit?coats[n]:'#94aab2')+
    draw('M6 20h14',lit?paper:'#c7d7d2',2.5)+
    draw('M9 14q0-4 3-4',lit?'#fffdef':'#c7d7d2',2.5));
}
asset('bellArch',78,126,0,0,
  times(2,i=>at(i*54,0,
    box(6,17,12,108,'#b87b50',3,'#6a5361',2.5)+draw('M10 24v87','#edb578',3)+
    box(3,107,18,18,'#9a7962',3,'#6a5361',2.5)+box(4,107,16,5,'#f3cc88',2)+
    draw('M7 41h10M7 46h10','#815d4e',4)+draw('M7 40h10M7 45h10','#ffe4a8',2.5)))+
  draw('M13 36L31 18M65 36L47 18','#6a5361',9)+
  draw('M13 36L31 18M65 36L47 18','#d7925d',4)+
  box(2,12,74,13,'#b8734b',4,'#6a5361',3)+draw('M6 16h66','#ffcc82',4)+
  draw('M4 13L34 4Q39 2 44 4L74 13Z','#6a5361',3,'#ee8561')+
  dot(39,13,6,yellow,'#6a5361',2.5)+dot(37,11,1.8,paper)+
  dot(12,19,2.3,'#715862')+dot(66,19,2.3,'#715862')+
  draw('M39 26v11','#735257',3));
asset('signJump',54,51,0,0,
  box(21,23,12,27,'#b5754c',2,ink,3)+draw('M25 36v11','#f7bd75',3)+
  box(2,2,50,34,'#de8d43',6,ink,3.5)+box(4,4,46,27,yellow,4)+draw('M8 6h37','#ffedac',2.5)+
  dot(9,18,2,'#ab693f')+dot(45,18,2,'#ab693f')+
  draw('M17 26Q17 13 36 12M28 7l8 5-5 8',ink,4)+draw('M13 27h8',ink,3));

// Meadow post mill. The existing rotating assembly mounts at (75,56).
{
  const line='#82585a', timber='#b86a45', clay='#d67554', mortar='#eabc85';
  const brick=(x,y,w,c=mortar)=>box(x,y,w,6,c,2);
  const stonework=
    draw('M32 62H118L139 209H11Z',line,3.5,'#ffe4b2')+
    draw('M98 65H116L137 207H116Z','none',0,'#efbe87')+
    draw('M32 67H117L119 83H30Z','none',0,'#d39568')+
    draw('M35 86L19 199','#fff1c8',5)+
    brick(36,90,12)+brick(40,98,16)+brick(98,92,14)+brick(109,100,10,'#d5996e')+
    brick(28,120,13)+brick(92,133,15)+brick(112,133,10,'#cd8966')+
    brick(36,141,10)+brick(27,149,16)+brick(20,177,12)+brick(33,185,11)+
    brick(101,170,12)+brick(114,178,14,'#d5996e')+brick(110,196,12,'#d5996e')+
    box(6,200,138,13,'#bd7f62',4,line,3)+draw('M11 204h128','#efb480',3);
  const roof=
    box(97,20,18,43,'#cd7453',2,line,3)+box(94,14,24,11,'#ed9e64',3,line,3)+
    draw('M99 18h13','#ffcf86',2.5)+
    draw('M13 68Q43 28 69 12Q75 8 81 12Q107 28 137 68Z',line,3.5,'#ef8562')+
    draw('M78 13Q106 39 107 68H135Q108 33 78 13Z','none',0,'#c05e50')+
    draw('M56 24L41 44M35 51l-8 11','#ffb16e',4)+
    draw('M48 31q8 6 17 0 9 6 18 0 9 6 18 0M34 46q10 7 20 0 10 7 20 0 10 7 20 0 10 7 20 0M23 59q9 6 17 0 8 6 17 0 8 6 17 0 8 6 17 0 8 6 17 0 8 6 17 0','#af5547',2.6)+
    box(9,64,132,12,clay,5,line,3)+draw('M14 68h122','#ffb679',3)+
    dot(75,10,6.5,yellow,line,3)+dot(75,56,14,'#ffcb7d',line,3)+dot(75,56,9,timber);
  const windowBox=
    draw('M59 125V104a16 16 0 0 1 32 0v21Z',line,3,'#63bcc2')+
    draw('M62 107H88M75 91v32','#fff0c5',3)+draw('M66 101l3-4m12 21 4-5','#a2e7d2',2.5)+
    times(2,i=>at(44+50*i,0,box(0,103,12,21,'#4dad9e',2,line,2.5)+
      draw('M3 108h6M3 114h6M3 120h6','#94e2be',2)))+
    draw('M53 126q4-11 14-4 9-10 16 1 6-10 16 3Z','#448a62',3,'#81bf61')+
    times(5,i=>dot(58+i*9,121-(i%3)*2,3.8,[paper,yellow,'#ff8959'][i%3]))+
    draw('M51 126H99L95 136H55Z',line,2.6,'#d77650')+draw('M56 129h38','#ffbb79',3);
  const door=
    draw('M50 207V170a25 25 0 0 1 50 0v37Z',line,3.5,'#c78356')+
    draw('M56 208V171a19 19 0 0 1 38 0v37Z',line,3,'#56b7a3')+
    draw('M60 168h30M65 174v30m10-30v30m10-30v30','#33857d',3)+
    draw('M64 164q11-16 22 0Z','none',0,'#ffdf83')+
    box(63,177,24,9,'#ffcc69',2,line,2.4)+draw('M68 181h14',line,2.4)+
    dot(87,194,3,yellow,line,2)+box(46,206,58,8,'#ffd596',2,line,2.5);
  asset('millHouse',150,216,0,0,stonework+roof+windowBox+door);
}
asset('letter',45,36,0,0,
  box(2,3,41,30,'#ffcf80',4,ink,3)+draw('M4 30L21 16H24L41 30','#b57956',2,paper)+
  draw('M4 6L20 20Q22 22 25 20L41 6',ink,2.5,'#fff3c9')+
  dot(22.5,20,7.4,'#fd855c',ink,2.4)+draw('M19 20l2 2 5-5',paper,2.4));
asset('turf',216,160,0,0,grass(216,160)+draw('M214 15v145',ink,4));
asset('slope',258,154,0,0,soil+
  draw('M3 34H159L256 2V159H3Z',ink,4,'url(#dirt)')+
  draw('M3 34H159L256 2v24L162 58H3Z',ink,4,'#67bb61')+
  draw('M8 40H159L251 10','#c6f176',7));
asset('shortPlate',110,45,0,0,box(1,1,108,15,'#a96945',5,ink,3)+box(4,3,102,6,'#ffd784',3)+box(4,11,102,32,ink,8));
asset('danger',28,28,0,0,draw('M14 2L26 25H2Z',ink,3,'#ff9056')+draw('M14 10v5m0 5v.1',ink,3));
asset('drop',11,17,0,0,draw('M6 1Q-4 16 6 16Q16 16 6 1','#2e97b1',1.5,'#adfff6'));
asset('mailPost',38,62,0,0,box(16,25,7,40,'#d78e57',1,ink,3)+box(2,10,34,26,'#ff7d59',6,ink,3)+draw('M9 21h18M30 21V3h-8',ink,3));
asset('rim',16,14,0,0,box(2,2,12,12,yellow,3,ink,3));
asset('knoll',212,76,0,0,draw('M0 63Q90-43 212 60Q94 101 0 63','none',0,'#48b29f')+
  draw('M43 31Q85 1 143 15','none',0,'#6bcabd'));
function encode(raw,width){
  const words=[];
  for(let i=0;i<raw.length;){
    const end=i+width*4;
    let last=-1,alpha=-1,len=0;
    const flush=()=>{if(len)words.push((alpha<<12)|len,last)};
    for(;i<end;i+=4){
      const a=Math.round(raw[i+3]/17);
      const color=a?((raw[i]>>3)<<11)|((raw[i+1]>>2)<<5)|(raw[i+2]>>3):0;
      if(color!==last || a!==alpha){flush();alpha=a;last=color;len=0}
      len++;
    }
    flush();
  }
  return words;
}
// The title uses these same outlines at a larger scale. Importing them
// must not regenerate the world atlas or require the Sharp rasterizer.
module.exports = {assets, ink, paper, yellow, mint, coats};
if (require.main === module) (async()=>{
 const sharp = require('sharp');
 const pixels=[],entries=[];
 for(const a of assets){
   const raw=await sharp(Buffer.from(a.source)).ensureAlpha().raw().toBuffer();
   entries.push('    [ART_'+a.name+'] = {'+a.w+','+a.h+','+pixels.length+'},');
   for(const word of encode(raw,a.w))pixels.push(word);
 }
 const lines=['/* Generated by tools/art/bake.cjs. SPDX-License-Identifier: Apache-2.0 */',
    'enum {',...assets.map(a=>'    ART_'+a.name+','),'};',
    'static const sprite_t sprites[] = {',...entries,'};','static const uint16_t runs[] = {'];
 for(let i=0;i<pixels.length;i+=100)lines.push(pixels.slice(i,i+100).join(',')+',');
 lines.push('};','');
 fs.writeFileSync(path.join(__dirname,'../../components/app_game_runtime/private/art.inc'), lines.join('\n'));
 console.log(assets.length+' sprites, '+pixels.length*2+' bytes');
})().catch(e=>{console.error(e);process.exitCode=1});

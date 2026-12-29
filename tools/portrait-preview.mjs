// Bundle only the metadata required for offline playback. Run from field-forge.
import {readFileSync,writeFileSync} from 'node:fs';
const dir='previews/portraits';
const roster=['sword','mage','ranger','brute'].map(role=>{
  const [m]=JSON.parse(readFileSync(dir+'/'+role+'/wx_'+role+'_meta.json')).mobs;
  const height=m.foot_anchor_px[1]-m.animations.idle.records[0].sockets_px.head[1];
  return {role,label:m.display_zh,height,sheet:m.sheet,pixel:m.pixel_sheet,hd:m.frame_size[0],px:m.pixel_size[0],
    anchor:m.foot_anchor_px,pixelAnchor:m.pixel_foot_anchor_px,
    actions:Object.fromEntries(Object.entries(m.animations).map(([key,{row,frames,fps}])=>[key,{row,frames,fps}]))};
});
writeFileSync(dir+'/index.html',`<!doctype html><html lang="zh-CN"><meta charset="utf-8">
<meta name="viewport" content="width=device-width,initial-scale=1">
<title>万象 · 人物动作</title>
<style>
*{box-sizing:border-box}body{background:#101522;color:#f6ebd5;margin:0;font:15px system-ui}
main{max-width:1320px;margin:6vh auto;padding:0 3vw}h1{font:600 clamp(23px,4vw,40px) serif;letter-spacing:.09em}
nav{display:flex;gap:6px;flex-wrap:wrap}button{font:inherit;border:1px solid #495367;background:#1c2335;color:#dedfea;padding:8px 15px;border-radius:6px;cursor:pointer}
[aria-pressed=true]{background:#e8c791;color:#201b14}section{display:grid;grid-template-columns:repeat(4,1fr);margin-top:26px;background:linear-gradient(#202942,#303c52 74%,#1c2334);border-radius:14px;padding-bottom:22px}
a{color:inherit;text-align:center;text-decoration:none;letter-spacing:.09em;min-width:0}a:hover{text-decoration:underline}canvas{display:block;width:100%}
@media(max-width:820px){section{grid-template-columns:repeat(2,1fr);row-gap:12px;margin-top:14px}button{padding:7px 10px;font-size:14px}main{margin:3vh auto}}
</style>
<main><h1>万象 · 人物动作</h1><nav></nav><section></section></main>
<script>
const roster=${JSON.stringify(roster)},nav=document.querySelector('nav'),stage=document.querySelector('section');
let mode='idle',pixel=false,start=performance.now();
function control(text,fn){
 const button=document.createElement('button');button.textContent=text;button.onclick=fn;nav.append(button);return button;
}
const actions=['idle','walk','attack','hit','death'].map((key,i)=>control(['待机','行走','攻击','受击','倒地'][i],()=>{
 mode=key;start=performance.now();actions.forEach((b,j)=>b.setAttribute('aria-pressed',i===j));
}));
actions[0].click();
const styleButton=control('像素版',()=>{pixel=!pixel;styleButton.setAttribute('aria-pressed',pixel)});
for(const m of roster){
 const link=document.createElement('a'),canvas=document.createElement('canvas');
 canvas.width=704;canvas.height=710;m.ctx=canvas.getContext('2d');
 link.href=m.role+'/preview.html';link.append(canvas,m.label+' ↗');stage.append(link);
 m.images=[m.sheet,m.pixel].map(file=>{const img=new Image();img.src=m.role+'/'+file;return img});
}
function draw(now){
 for(const m of roster){
  const c=m.ctx,a=m.actions[mode],img=m.images[+pixel];if(!img.naturalWidth)continue;
  const frame=Math.floor((now-start)*a.fps/1000)%a.frames;
  const n=pixel?m.px:m.hd,[x,y]=pixel?m.pixelAnchor:m.anchor;
  const size=268*m.hd/m.height;
  c.clearRect(0,0,704,710);c.fillStyle='#151a2b88';c.beginPath();c.ellipse(352,554,116,24,0,0,Math.PI*2);c.fill();
  c.imageSmoothingEnabled=!pixel;c.imageSmoothingQuality='high';c.drawImage(img,n*frame,n*a.row,n,n,Math.round(352-x*size/n),Math.round(554-y*size/n),size,size);
 }
 requestAnimationFrame(draw);
}
requestAnimationFrame(draw);
</script></html>`);

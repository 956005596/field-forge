import {spawnSync} from 'node:child_process';
import {fileURLToPath} from 'node:url';
import {mkdirSync,readFileSync,writeFileSync} from 'node:fs';
import {actor} from './actor.mjs';
import {palette,W,H,ground,canvas} from './ink.mjs';
const root=fileURLToPath(new URL('../../',import.meta.url)),out=root+'previews/frostblade/';
mkdirSync(out,{recursive:true});
function png(path,rows){
 const r=spawnSync(root+(process.platform === 'win32' ? 'ff.exe' : 'ff'),['sprite','-','--out',out+path+'.png'],{input:JSON.stringify({palette,rows}),encoding:'utf8',maxBuffer:8<<20});
 if(r.status)throw Error(r.stdout+r.stderr);
}
const rest={x:96,y:101,lean:7,grip:[10,44],angle:26,off:[17,39],front:124,back:73,wind:1,wave:0};
png('idle',actor(rest).ctx.rows());

// Hip, torso pitch, sword wrist relative to shoulder, blade angle, free hand,
// planted toes and wind.
function key(x,y,lean,gx,gy,angle,ox,oy,front,back,wind,wave=0){
 return {x,y,lean,grip:[gx,gy],angle,off:[ox,oy],front,back,wind,wave}
}
const low=key(113,117,35,19,34,47,-36,16,146,73,19);
const high=key(104,102,-3,35,13,-51,-5,37,146,73,9);
const clips=[
 {name:'idle',label:'待机',fps:10,poses:Array.from({length:12},(_,i)=>{
  const wave=Math.sin(i*Math.PI/6),s=Math.round(wave*1.4);
  return {...rest,y:101-s,angle:26+wave*1.6,grip:[10,44+s],wind:1+Math.round(2*wave),wave:Math.round(2*wave),blink:i===9}
 })},
 {name:'cut',label:'斜斩',fps:25,impact:7,poses:[
 rest,
 key(95,102,5,15,39,15,18,36,124,73,0),
 key(93,104,2,22,32,-6,21,30,124,73,-1),
 key(91,106,0,29,24,-32,24,26,124,73,-2),
 key(90,108,-3,35,15,-56,26,23,126,73,-2),
 key(91,109,-3,36,13,-62,24,24,131,73,-1),
 key(99,110,10,43,8,-45,4,34,140,73,4),
 key(111,112,26,45,9,-2,-21,29,146,73,13),
 key(113,113,29,43,11,5,-28,26,146,73,17),
 key(115,116,34,35,24,31,-34,18,146,73,20),
 key(115,117,36,25,31,45,-37,15,146,73,21),
 low]},
 {name:'rise',label:'反撩',fps:28,impact:5,poses:[
 low,
 key(109,118,32,13,36,46,-31,20,146,73,14),
 key(106,119,30,8,37,43,-21,28,146,73,11),
 key(104,119,28,8,37,42,-15,32,146,73,8),
 key(109,117,28,26,33,35,-19,31,146,73,11),
 key(114,111,24,44,19,9,-30,22,146,73,16),
 key(115,107,19,46,12,-8,-34,20,146,73,19),
 key(114,102,11,44,4,-36,-36,18,146,73,20),
 key(111,99,3,40,11,-49,-33,23,146,73,18),
 key(108,99,-2,38,14,-54,-26,30,146,73,15),
 key(106,100,-4,37,15,-55,-19,35,146,73,12),
 high]},
 {name:'pierce',label:'贯刺',fps:21,impact:6,poses:[
 high,
 key(100,106,2,28,19,-31,16,32,146,73,6),
 key(96,111,7,11,22,-9,30,21,146,73,2),
 key(93,115,11,-6,21,2,38,9,146,73,0),
 key(92,116,12,-11,20,4,39,6,146,73,-1),
 key(101,117,21,7,16,4,13,27,149,73,3),
 key(114,116,35,42,8,4,-34,12,158,73,16),
 key(114,117,38,41,7,4,-39,6,158,73,23),
 key(114,117,38,41,7,4,-39,6,158,73,25,2),
 key(114,117,38,41,7,4,-39,6,158,73,22,4),
 key(114,116,37,41,8,5,-37,8,158,73,17,4),
 key(115,114,32,40,12,8,-31,20,158,73,13,3),
 key(109,111,24,31,21,15,-16,32,151,73,10,3),
 key(102,107,15,20,33,24,4,37,138,73,7,2),
 key(98,103,9,13,41,28,14,38,127,73,4),rest]}
];
// Lift the lead foot while advancing or withdrawing, then plant through contact.
for(const [row,lifts] of [[1,{4:3,5:6,6:4}],[3,{5:3,12:4,13:6,14:2}]]){
 for(const [i,lift] of Object.entries(lifts))clips[row].poses[i].lift=lift;
}
const frames=clips.map(clip=>clip.poses.map((pose,i)=>{
 try{return actor(pose)}catch(e){throw Error(clip.name+' '+i+' '+e.stack)}
}));
function sheet(name,planes){
 const rows=[];
 for(const row of planes)for(let y=0;y<H;y++)
  rows.push(row.map(a=>a.grid[y].join('')).join('').padEnd(16*W,'.'));
 png(name,rows);
}
sheet('fighter',frames.map(row=>row.map(f=>f.ctx)));

// Draw the cutting plane as a tapered crescent. The leading end follows the
// actual point of the blade. The inside of the sweep empties first on decay.
function ribbon(ctx,fn,width,color,start=0,end=1){
 const a=[],b=[];
 for(let j=0;j<=52;j++){
  const t=start+(end-start)*j/52;
  a.push(fn(t,0));b.push(fn(t,width(t)));
 }
 ctx.fill(color,[...a,...b.reverse()]);
}
// Interpolate the recorded blade positions, keeping both ends on their sockets.
function sample(row,time,socket){
 const j=Math.floor(time),u=time-j;
 const [a,b,c,d]=[-1,0,1,2].map(k=>row[Math.max(0,Math.min(row.length-1,j+k))][socket]);
 return b.map((v,k)=>v+.5*u*((c[k]-a[k])+u*((2*a[k]-5*v+4*c[k]-d[k])+u*(3*(v-c[k])+d[k]-a[k]))));
}
function edge(clip,i,frame,row){
 const c=canvas(),t=i-clip.impact,tip=frame.tip;
 if(clip.name==='idle'||t< -1||t>4)return c;
 const strength=[.32,1,1,.8,.43,.16][t+1];
 const white=t===0?'w':'Q';
 if(clip.name!=='pierce'){
  if(t<0)return c;
  // Interpolate past the contact hold using the next moving pose.
  const sweep=row.slice(clip.impact-2,clip.impact+5);
  if(clip.name==='cut')sweep.splice(2,1);
  const end=i-clip.impact+2-(clip.name==='cut'&&t>0?1:0);
  if(clip.name==='cut'&&t===0)sweep[2]=frame;
  const start=[0,0,.14,1.1,2.6][t];
  function arc(s,d){
   const time=start+s*(end-start);
   const point=sample(sweep,time,'tip'),hand=sample(sweep,time,'hand');
   return point.map((v,k)=>v+(hand[k]-v)*d/83);
  }
  const peak=clip.name==='cut'?28:33;
  for(const [color,size] of [['z',peak],['Z',peak*.72],['q',12],[white,5]]){
   ribbon(c,arc,s=>size*strength*Math.pow(Math.sin(Math.PI*s),.74)*(.55+s)+size*strength*.72*s**6,color);
  }
  ribbon(c,(s,d)=>arc(s,d+peak*strength*(Math.sin(Math.PI*s)*(.55+s)+.72*s**6)+5),
   s=>2*strength*Math.sin(Math.PI*s),'Q',.12,.84);
  ribbon(c,(s,d)=>arc(s,d-3),s=>strength*1.5*Math.sin(Math.PI*s),'q',.22,.89);
 }else{
  // Keep the entire tip and guard clear. Short streaks follow the blade flats.
  const {hand}=frame;
  for(const [side,offset,length] of [[-1,24,39],[1,32,27]]){
   const point=u=>[hand[0]+(tip[0]-hand[0])*u,hand[1]+(tip[1]-hand[1])*u+3+side*10];
   const end=(offset+length)/85;
   c.stroke(t<=1?'Q':'q',point(end-length*strength/85),point(end));
  }
 }
 return c;
}
const fx=frames.map((row,r)=>row.map((f,i)=>{
 try{return edge(clips[r],i,f,row)}catch(e){throw Error([r,i,e.stack])}
}));
sheet('edge',fx);
const meta={size:[W,H],anchor:[rest.x,ground],layers:['fighter.png','edge.png'],
 combo:['cut','rise','pierce'],clips:clips.map(({poses,...clip},row)=>({
 ...clip,row,frames:poses.length,sockets:frames[row].map(({hand,tip})=>({hand,tip}))
 }))};
writeFileSync(out+'atlas.json',JSON.stringify(meta,null,2));
writeFileSync(out+'index.html',readFileSync(new URL('preview.html',import.meta.url),'utf8').replace('/*DATA*/',JSON.stringify(meta)));
import {practice} from './practice.mjs'; practice(out,png,meta,rest,low,high);

import {trail} from './trails.mjs';
import {draw,save,unit} from './build.mjs';
import {count,fps,clips,comboPose,skeleton} from './combo.mjs';
import {fileURLToPath} from 'node:url';
import {writeFileSync} from 'node:fs';
import assert from 'node:assert/strict';
const out=fileURLToPath(new URL('../../previews/ivory-blade/',import.meta.url));
const w=488,h=400,cols=6,origin=[80,145];
const frames=Array.from({length:count},(_,f)=>draw(f,count,{w,h,origin,motion:comboPose(f)}));
const point=v=>v.map((n,i)=>origin[i]+unit*n);
const rows=[],sockets=[],poses=[];
const bones=skeleton.map(([name,parent,position])=>({name,parent,bind:position}));
const links=bones.filter(b=>b.parent&&b.name!=='chest'&&b.name!=='sword');
const lengths={};
function distance(a,b){return Math.hypot(...a.map((n,i)=>n-b[i]))}
function validateRig(motion){
 const {bind,world,local}=motion.rig;
 const joints={};
 for(const b of bones){
  const {name,parent}=b;
  joints[name]=point(world[name].position);
  if(!parent)continue;
  const expected=distance(bind[name].position,bind[parent].position);
  const actual=distance(world[name].position,world[parent].position);
  assert.ok(Math.abs(actual-expected)<1e-6,name+' changed length');
  lengths[name]=expected*unit;
 }
 assert.ok(distance(world.rearAnkle.position,bind.rearAnkle.position)<1e-5,'rear foot slipped');
 assert.ok(distance(world.leadAnkle.position,bind.leadAnkle.position.map((n,i)=>n+motion.foot[i]))<1e-5,'front foot missed target');
 assert.ok(distance(world.sword.position,world.wrist.position)<1e-6,'weapon detached');
 poses.push({local,joints});
}
for(let f=0;f<count;f+=cols){
 for(let y=0;y<h;y++)rows.push(frames.slice(f,f+cols).map(frame=>frame.rows[y]).join(''));
}
for(const {motion,rows} of frames){
 const {guard,grip,tip,foot}=motion;
 validateRig(motion);
 assert.ok(Math.abs(Math.hypot(...tip.map((v,i)=>v-guard[i]))-743)<1e-6);
 assert.ok(Math.abs(Math.hypot(...guard.map((v,i)=>v-grip[i]))-Math.hypot(66,49))<1e-6);
 assert.ok(!rows.some(r=>r[0]!=='.'||r[w-1]!=='.'));
 const end=point(tip).map(Math.round);
 assert.ok(rows[end[1]][end[0]]!=='.','missing tip');
 const center=point(grip).map(Math.round);
 assert.ok(rows[center[1]][center[0]]!=='.','missing grip');
 sockets.push({grip:point(grip),tip:point(tip),guard:point(guard),leadFoot:point([920+foot[0],1201+foot[1]])});
}
assert.deepEqual(frames[0].rows,frames.at(-1).rows);
const rig={units:'design',angle:'radians',origin,unit,bones,lengths,poses};
writeFileSync(out+'combo-rig.json',JSON.stringify(rig));
save('combo',rows);
const trails=frames.map((_,f)=>trail(f,sockets,w,h));
const fx=[];
for(let f=0;f<count;f+=cols){
 for(let y=0;y<h;y++)fx.push(trails.slice(f,f+cols).map(s=>s[y]).join(''));
}
save('combo-trail',fx);
writeFileSync(out+'combo.json',JSON.stringify({size:[w,h],anchor:point([600,1236]),cols,frames:count,fps,clips,sockets},null,2));
import {readFileSync} from 'node:fs';
const encode=name=>'data:image/png;base64,'+readFileSync(out+name+'.png').toString('base64');
const html=readFileSync(new URL('combo.html',import.meta.url),'utf8')
 .replace('/*DATA*/',readFileSync(out+'combo.json','utf8'))
 .replace('/*RIG*/',JSON.stringify({links,poses:poses.map(p=>p.joints)}))
 .replace('/*TRAIL*/',encode('combo-trail')).replace('/*SHEET*/',encode('combo'));
writeFileSync(out+'combo.html',html);

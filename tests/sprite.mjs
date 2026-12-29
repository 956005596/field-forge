import {test} from 'node:test';
import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import {mkdtempSync,readFileSync,rmSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {fileURLToPath} from 'node:url';
import {decodeAtlas} from './support/atlas.mjs';

const root=fileURLToPath(new URL('../',import.meta.url));
test('sprite compiles exact palette colors and rejects invalid cells',t=>{
 const dir=mkdtempSync(join(tmpdir(),'ff-sprite-'));
 t.after(()=>rmSync(dir,{recursive:true,force:true}));
 const png=join(dir,'test.png');
 const run=(rows,palette={a:'#ed9341'})=>spawnSync(join(root,process.platform === 'win32' ? 'ff.exe' : 'ff'),['sprite','-','--out',png],{
  input:JSON.stringify({rows,palette}),encoding:'utf8',cwd:dir
 });
 const ok=run(['.a','a.']);
 assert.equal(ok.status,0,ok.stdout);
 for(const r of [run(['a','aa']),run(['ab']),run(['.'],{'.':'#000000'}),run(['a'],{a:'#gg0000'}),run([])]){
  assert.equal(r.status,1);
  assert.equal(JSON.parse(r.stdout).ok,false);
 }
 assert.deepEqual([...decodeAtlas(png).rgba],[0,0,0,0,237,147,65,255,237,147,65,255,0,0,0,0]);
});
test('original party has clear borders, hard alpha, a stable ground line and distinct animation frames',()=>{
 const dir=join(root,'previews/pixel-party');
 const {roster,frame:[width,height],animations,foot}=JSON.parse(readFileSync(join(dir,'party.json')));
 for(const {sheet} of roster){
  const {w,h,rgba}=decodeAtlas(join(dir,sheet));
  assert.equal(h,height*Object.keys(animations).length);
  for(const [name,{row,frames}] of Object.entries(animations)){
   assert.equal(w,frames*width);
   const poses=new Set();
   for(let f=0;f<frames;f++){
    let bottom=0,mask='';
    for(let y=0;y<height;y++)for(let x=0;x<width;x++){
     const a=rgba[((row*height+y)*w+f*width+x)*4+3];
     if(!a)continue;
     assert.equal(a,255);
     assert.ok(x>0&&x<width-1&&y>0&&y<height-1,[sheet,name,f,x,y].join(' '));
     bottom=y;mask+=String.fromCharCode(y*width+x);
    }
    assert.ok(bottom>0);
    if(name==='idle'||name==='walk')assert.equal(bottom,foot[1],sheet+' '+name+' '+f);
    poses.add(mask);
   }
   assert.ok(poses.size>=4,sheet+' '+name);
  }
 }
});

test('all three attacks have distinct release poses and matching handoffs',()=>{
 const dir=join(root,'previews/pixel-party');
 const {roster,frame:[width,height],animations,combo}=JSON.parse(readFileSync(join(dir,'party.json')));
 assert.deepEqual(combo,['attack','attack2','attack3']);
 assert.deepEqual(['idle','walk','attack','hit','kneel'].map(k=>animations[k].row),[0,1,2,3,4]);
 for(const {sheet,moves} of roster){
  const {w,rgba}=decodeAtlas(join(dir,sheet));
  const frame=(key,i)=>Buffer.concat(Array.from({length:height},(_,y)=>{
   const start=((animations[key].row*height+y)*w+i*width)*4;
   return rgba.subarray(start,start+width*4);
  }));
  assert.equal(moves.length,3);
  const strikes=new Set();
  combo.forEach((key,i)=>{
   const {impactFrame,frames,fps}=animations[key];
   assert.ok(Number.isInteger(impactFrame)&&impactFrame>0&&impactFrame<frames-1&&fps>0);
   strikes.add(frame(key,impactFrame).toString('base64'));
   assert.deepEqual(frame(key,frames-1),frame(combo[(i+1)%3],0),sheet+' '+key);
  });
  assert.equal(strikes.size,3,sheet);
 }
});

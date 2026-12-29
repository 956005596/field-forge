// From field-forge: make && node --test tests/membrane.mjs
import {test} from 'node:test';
import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import {mkdtempSync, readFileSync, rmSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {fileURLToPath} from 'node:url';
import {inflateSync} from 'node:zlib';

const root=fileURLToPath(new URL('../',import.meta.url));
function cli(t) {
  const cwd=mkdtempSync(join(tmpdir(),'ff-membrane-test-'));
  t.after(()=>rmSync(cwd,{recursive:true,force:true}));
  function run(command, bp, args=[], expected=0) {
    const result=spawnSync(process.env.FF_BIN || join(root,process.platform === 'win32' ? 'ff.exe' : 'ff'),[command,'-',...args],
      {cwd,input:JSON.stringify(bp),encoding:'utf8'});
    assert.equal(result.status,expected,result.error?.message || result.stdout || result.stderr);
    return JSON.parse(result.stdout);
  }
  return {cwd,run};
}
const tri=(id,a,b,c)=>({id,type:'membrane_tri',a,b,c,half_thickness:.05});
function alphaAt(png,x,y) {
  const w=png.readUInt32BE(16), idat=[];
  for(let p=8;p<png.length;) {
    const n=png.readUInt32BE(p);
    if(png.toString('ascii',p+4,p+8)==='IDAT') idat.push(png.subarray(p+8,p+8+n));
    p+=12+n;
  }
  const rows=inflateSync(Buffer.concat(idat)), row=y*(1+4*w);
  assert.equal(rows[row],1);
  let a=0;
  for(let i=0;i<=x;i++) a=(a+rows[row+4+4*i])&255;
  return a;
}
test('two triangles joined at the diagonal render a continuous sheet with alpha outside', t=>{
  const {run,cwd}=cli(t);
  const bp={name:'tile',rig:'static',camera:{azimuth_deg:0,elevation_deg:0,ortho_height:4,target:[0,0,0]},
    parts:[tri('left',[-1,-1,0],[1,-1,0],[1,1,0]),tri('right',[1,1,0],[-1,1,0],[-1,-1,0])]};
  const j=run('render',bp,['--out','tile.png','--size','128x128']);
  assert.deepEqual(j.bounds,[[-1.05,-1.05,-.05],[1.05,1.05,.05]]);
  assert.equal(j.touches_edge,false);
  const png=readFileSync(join(cwd,'tile.png'));
  for(const x of [44,63,64,82]) for(const y of [44,63,64,82]) assert.equal(alphaAt(png,x,y),255);
  assert.equal(alphaAt(png,0,0),0);
});
test('moving joint changes triangle bounds without changing the fixed projection anchor',t=>{
  const {run}=cli(t);
  const bp={name:'animated',rig:'declarative',camera:{ortho_height:12,target:[0,0,0]},
    skeleton:{bones:[{name:'tip',pos:[2,0,0],rot:[0,0,0]}]},
    tracks:{fold:[{target:'bone:tip.pos.y',keys:[[0,0],[1,2]]}]},
    parts:[tri('membrane',[0,0,0],'@tip',[0,1,1])]};
  const args=phase=>['--anim','fold','--phase',phase];
  const a=run('inspect',bp,args('0')), b=run('inspect',bp,args('0.75'));
  assert.deepEqual(a.origin_px,b.origin_px);
  assert.ok(b.bounds[1][1]>a.bounds[1][1]);
});
test('invalid membrane fails loudly instead of silently rendering part of a wing',t=>{
  const {run}=cli(t);
  const bp={name:'bad',rig:'static',parts:[tri('bad',[0,0,0],[1,1,1],[2,2,2])]};
  assert.match(run('inspect',bp,[],1).error,/collinear/);
  bp.parts[0].b='@missing';
  assert.match(run('inspect',bp,[],1).error,/point or joint/);
});

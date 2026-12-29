// From field-forge: make && FF_THREADS=1 node --test tests/custom_animations.mjs
import {test} from 'node:test';
import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import {existsSync,mkdtempSync,readFileSync,rmSync,writeFileSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {fileURLToPath} from 'node:url';
import {decodeAtlas,hasAlpha,tile} from './support/atlas.mjs';

const root = fileURLToPath(new URL('../', import.meta.url));
const blueprint = {
  name:'membrane_joint', category:'prop', rig:'declarative', grounded:false,
  camera:{ortho_height:4,target:[0,0,0],azimuth_deg:10,elevation_deg:6},
  animations:{'fold-wing':{frames:6,fps:12},idle:{frames:1,fps:6}},
  skeleton:{bones:[{name:'tip',pos:[1,.4,.1],rot:[0,0,0]}]},
  tracks:{'fold-wing':[{target:'bone:tip.pos.y',keys:[[0,.4],[1,-.9]]}]},
  materials:{membrane:{base:'#ff7ba2',roughness:.8}},
  parts:[
    {id:'body',type:'sphere',center:[0,0,0],r:.35,mat:'dark_steel'},
    {id:'sail',type:'membrane_tri',a:[0,.1,0],b:[0,-.6,0],c:'@tip',
     half_thickness:.018,mat:'membrane'},
  ],
};

function workspace(t) {
  const cwd = mkdtempSync(join(tmpdir(),'ff-custom-clip-'));
  t.after(() => rmSync(cwd,{recursive:true,force:true}));
  const path = f => join(cwd,f);
  const write = (bp = blueprint) => writeFileSync(path('probe.ff.json'),JSON.stringify(bp));
  const run = (verb,args,status = 0) => {
    const q = spawnSync(join(root,process.platform === 'win32' ? 'ff.exe' : 'ff'),[verb,'probe.ff.json','--no-gpu',...args],{cwd,encoding:'utf8'});
    assert.equal(q.status,status,q.error?.message || q.stderr || q.stdout);
    return q;
  };
  const meta = dir => JSON.parse(readFileSync(path(dir+'/membrane_joint_meta.json'))).mobs[0];
  return {path,write,run,meta};
}

test('joint-driven membrane clip exists and moves in all four HD, pixel and ID sheets',t => {
  const {write,run,meta,path} = workspace(t);
  write();
  const a = JSON.parse(run('render',['--anim','fold-wing','--phase','0','--size','96x96','--out','s0.png']).stdout);
  const b = JSON.parse(run('render',['--anim','fold-wing','--phase','0.75','--size','96x96','--out','s1.png']).stdout);
  assert.deepEqual(a.origin_px,b.origin_px);
  assert.notDeepEqual(a.parts[1].bounds,b.parts[1].bounds);
  run('build',['--dirs','4','--no-combat','--channels','id','--out','build']);
  const m = meta('build');
  assert.deepEqual(Object.keys(m.animations),['idle','fold-wing']);
  const spec = m.animations['fold-wing'];
  assert.equal(spec.row,1);
  assert.equal(spec.frames,6);
  assert.equal(spec.fps,12);
  assert.equal(m.critic.checked_frames,56);
  for (const d of m.directions) {
    assert.equal(spec.records_by_direction[d.name].length,6);
    for (const [f,cell] of [[d.sheet,128],[d.pixel_sheet,48],[d.channels.id,128]]) {
      const sheet = decodeAtlas(path('build/'+f));
      assert.deepEqual([sheet.w,sheet.h],[cell*6,cell*2]);
      const frames = Array.from({length:6},(_,i)=>tile(sheet,cell,i,spec.row));
      assert.ok(frames.every(hasAlpha), f);
      assert.notDeepEqual(frames[0],frames[5], f);
      assert.ok(new Set(frames.map(f=>f.toString('hex'))).size >= 5, f);
    }
  }
  assert.match(readFileSync(path('build/membrane_joint_manifest.lua'),'utf8'),
    /\["fold-wing"\] = \{ row = 1, frames = 6, fps = 12/);
});

test('custom animation rows append to the standard rows and can use default idle',t => {
  const {write,run,meta} = workspace(t);
  write({...blueprint,animations:{...blueprint.animations,walk:{frames:2,fps:10},
    attack:{frames:2,fps:8},glide:{frames:1,fps:9}}});
  run('build',['--out','combat']);
  const k = ['idle','walk','attack','hit','death','fold-wing','glide'];
  const a = meta('combat').animations;
  assert.deepEqual(Object.keys(a),k);
  assert.deepEqual(k.map(x=>a[x].row),[0,1,2,3,4,5,6]);

  write({...blueprint,animations:{'fold-wing':{frames:6,fps:12}}});
  run('build',['--out','no-idle','--no-combat']);
  const b = meta('no-idle').animations;
  assert.equal(b.idle.frames,1);
  assert.equal(b['fold-wing'].row,1);
});

test('bad custom clip declarations fail explicitly',t => {
  const {write,run,path} = workspace(t);
  for (const [i, animations, expect] of [
    [0,{'fold-wing':{frames:25}},/fold-wing.*1–24/],
    [1,{'fold-wing':{frames:3,fps:0}},/fold-wing.*positive/],
    [2,{'fold wing':{frames:2}},/invalid animation id/],
    [3,Object.fromEntries(Array.from({length:16},(_,i)=>['clip'+i,{frames:1}])),/exceeds 16 animation rows/],
  ]) {
    const out = `bad${i}`;
    write({...blueprint,animations});
    const bad = run('build',['--no-combat','--out',out],1);
    assert.match(bad.stderr,expect);
    assert.equal(existsSync(path(out+'/membrane_joint_meta.json')),false);
  }
});

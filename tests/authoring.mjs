import {test} from 'node:test';
import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import {mkdtempSync,readFileSync,rmSync,writeFileSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {fileURLToPath} from 'node:url';

const root=fileURLToPath(new URL('../',import.meta.url));
function workspace(t) {
  const cwd=mkdtempSync(join(tmpdir(),'ff-author-'));
  t.after(()=>rmSync(cwd,{recursive:true,force:true}));
  function run(args,bp,status=0) {
    const input=typeof bp==='string'?bp:JSON.stringify(bp);
    const r=spawnSync(join(root,process.platform === 'win32' ? 'ff.exe' : 'ff'),args,{cwd,input,encoding:'utf8'});
    assert.equal(r.status,status,r.error?.message || r.stderr || r.stdout);
    if(args[0]==='build') return;
    const report=JSON.parse(r.stdout);
    assert.equal(report.ok,status===0);
    return report;
  }
  return {cwd,run};
}

test('the discoverable example can be piped to either command and exported beyond the old grid',t=>{
  const {cwd,run}=workspace(t);
  const {example}=run(['describe']);
  const result=run(['inspect','-'],example);
  assert.deepEqual(result.bounds,[[-8,0,-2.5],[8,9,2.5]]);
  const draft=run(['render','-','--out','hall.png','--draft'],example);
  assert.equal(draft.size[0],256);
  assert.equal(draft.touches_edge,false);
  assert.ok(draft.parts.every(p=>p.visible_px>0));
  assert.ok(draft.anchors_px.entry[1]>draft.size[1]/2);
  writeFileSync(join(cwd,'hall.json'),JSON.stringify(example));
  run(['build','hall.json','--out','pack']);
  const [hall]=JSON.parse(readFileSync(join(cwd,'pack/hall_meta.json'))).mobs;
  assert.equal(hall.critic.empty_frames+hall.critic.edge_frames,0);
  assert.ok(hall.voxel_count>0);
});

test('local transforms apply to scaled definitions and repeated geometry before subtraction',t=>{
  const {run}=workspace(t);
  const b={params:{span:2},defs:{unit:{type:'box',size:['$span',4,6]}},parts:[
    {id:'wall',use:'unit',rot_deg:[0,90,0],scale:2,at:[80,8,0],repeat:{count:2,step:[16,0,0]}},
    {type:'sphere',op:'sub',r:4,at:[80,8,2]}
  ]};
  assert.deepEqual(run(['inspect','-'],b).bounds,[[74,4,-2],[102,12,2]]);
  const r=run(['render','-','--out','wall.png','--size','240x120'],b);
  assert.equal(r.touches_edge,false);
  assert.ok(r.content_xywh[2]>130);
});

test('isolation retains placement dependencies and diagnoses occlusion',t=>{
  const {run}=workspace(t);
  const post={type:'box',size:[2,5,2]};
  const b={parts:[
    {type:'box',id:'base',size:[10,2,2]},
    {...post,id:'first',constraint:{place_on:'base'}},
    {...post,id:'second',constraint:{place_on:'base',clear_of:['first'],min_gap:1}},
    {type:'sphere',r:0.4,id:'inside'}
  ]};
  const args=['render','-','--size','128x128','--out','parts.png'];
  const full=run(args,b);
  assert.equal(full.parts[3].visible_px,0);
  assert.ok(run([...args,'--part','inside'],b).parts[0].visible_px>0);
  const [placed]=run(['inspect','-','--part','second'],b).parts;
  assert.deepEqual(placed.bounds,full.parts[2].bounds);
  assert.equal(placed.bounds[0][1],1);
  assert.ok(placed.bounds[1][0]<=-2 || placed.bounds[0][0]>=2);
  b.parts[0].size[0]=3;
  assert.match(run(['inspect','-'],b,1).error,/no free footprint/);
});

test('bad input returns actionable JSON instead of silently using placeholder geometry',t=>{
  const {run}=workspace(t);
  for(const [node,pattern] of [
    [{use:'missing'},/unknown definition/],[{use:'loop'},/cyclic/],
    [{type:'sphere',at:['$missing',0,0]},/point or joint/],
    [{type:'sphere',r:['*',2,'$missing']},/number/],
    [{type:'sphere',op:'subtract'},/CSG/],[{type:'sphere',repeat:{count:257}},/repeat/],
    [{type:'roof',size:[1,2,1],top:[2,0]},/top must fit/]
  ]) {
    const r=run(['inspect','-'],{defs:{loop:{use:'loop'}},parts:[node]},1);
    assert.match(r.error,pattern);
  }
  for(const text of ['{"parts":[{"type":"sphere"}]', '{"parts":null,"parts":[{"type":"sphere"}]}','{} trailing'])
    assert.match(run(['inspect','-'],text,1).error,/invalid JSON/);
  const bp={parts:[{type:'sphere'}]};
  assert.match(run(['inspect','-','--anim','typo'],bp,1).error,/unknown animation/);
  assert.match(run(['render','-','--out','a.png.json'],bp,1).error,/path.png/);
});

test('legacy rigs have distinct poses and the skyworks generator matches editable examples',t=>{
  const {run}=workspace(t);
  for (const file of ['abyss_golem','ember_knight']) {
    const path=join(root,'blueprints',file+'.ff.json');
    const a=run(['inspect',path]),b=run(['inspect',path,'--anim','walk','--phase','0.25']);
    assert.notDeepEqual(a.parts,b.parts);
    assert.ok(a.bounds[1][1]>1);
  }
  for(const name of ['observatory','whale']) {
    const p=spawnSync(process.execPath,[join(root,'tools/skyworks.mjs'),name],{encoding:'utf8'});
    const path=join(root,'previews/skyworks',name+'.ff.json');
    assert.deepEqual(JSON.parse(p.stdout),JSON.parse(readFileSync(path)));
    assert.deepEqual(run(['inspect','-'],p.stdout),run(['inspect',path]));
  }
});

test('ground locking probes the actual surface below a large rotated body',t=>{
  const {cwd,run}=workspace(t);
  const body={name:'ground',parts:[{type:'ellipsoid',rot_deg:[0,0,45],radii:[8,3,4]}]};
  writeFileSync(join(cwd,'ground.json'),JSON.stringify(body));
  run(['build','ground.json','--out','pack']);
  const [result]=JSON.parse(readFileSync(join(cwd,'pack/ground_meta.json'))).mobs;
  assert.ok(result.critic.ground_err_px<1);
});

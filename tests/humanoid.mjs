import {test} from 'node:test';
import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import {mkdtempSync,readFileSync,rmSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {fileURLToPath} from 'node:url';
import {decodeAtlas} from './support/atlas.mjs';

const root=fileURLToPath(new URL('../',import.meta.url));
const hero=name=>JSON.parse(readFileSync(join(root,'blueprints/wanxiang_heroes/wx_'+name+'.ff.json')));
function run(bp,args=[],status=0,cmd='inspect'){
  const result=spawnSync(join(root,process.platform === 'win32' ? 'ff.exe' : 'ff'),[cmd,'-','--no-gpu',...args],{input:JSON.stringify(bp),encoding:'utf8'});
  assert.equal(result.status,status,result.stdout+result.stderr);
  return JSON.parse(result.stdout);
}

test('animated eyelids change the face without changing its silhouette or moving the head',t=>{
  const dir=mkdtempSync(join(tmpdir(),'ff-head-'));
  t.after(()=>rmSync(dir,{recursive:true,force:true}));
  const bp=hero('sword');
  bp.parts=[{...bp.parts.find(p=>p.id==='head_and_hair').children[0],scale:1}];
  delete bp.skeleton.motion;
  const png=join(dir,'head.png');
  const eyes=anim=>{
    const r=run(bp,['--anim',anim,'--size','160x160','--az','0','--el','0','--out',png],0,'render');
    assert.equal(r.touches_edge,false);
    return decodeAtlas(png).rgba;
  };
  const open=eyes('idle'), closed=eyes('hit');
  let changed=0;
  for(let i=0;i<open.length;i+=4){
    assert.equal(open[i+3],closed[i+3]);
    if(Math.abs(open[i]-closed[i])>25) changed++;
  }
  assert.ok(changed>60);
  bp.parts[0].eye_open='@missing';
  assert.match(run(bp,[],1).error,/eye_open/);
  bp.parts[0].iris='missing';
  assert.match(run(bp,[],1).error,/material/);
});

test('bowstring follows draw hand at full draw and returns to the bow after release',()=>{
  const bp=hero('ranger');
  for(const [phase,point] of [[.5,'@draw_hand'],[.67,'@rest']]){
    const args=['--anim','attack','--phase',String(phase),'--part','bowstring'];
    const actual=run(bp,args).bounds;
    const expected=structuredClone(bp);
    for(const line of expected.parts.find(p=>p.id==='bowstring').children) line.b=point;
    assert.deepEqual(actual,run(expected,args).bounds);
  }
});

test('a staff child bone remains aligned with the equivalent local joint after IK',()=>{
  const bp=hero('mage');
  const tip={parent:'weapon',pos:[0,.68,.09]};
  bp.skeleton.bones.push({...tip,name:'tip'});
  bp.skeleton.joints={focus:tip};
  bp.parts=['tip','focus'].map(id=>({type:'sphere',id,center:'@'+id,r:.02}));
  for(const anim of ['idle','walk','attack']){
    const [a,b]=run(bp,['--anim',anim,'--phase','0.62']).parts;
    assert.deepEqual(a.bounds,b.bounds);
  }
});

test('boots stay level through stance and clear the floor in swing',()=>{
  for(const role of ['sword','mage','ranger','brute']){
    const bp=hero(role);
    bp.parts=bp.parts.flatMap(p=>p.children??[]).filter(p=>p.attach_bone?.endsWith('_foot'))
      .map(p=>({...p,id:p.attach_bone,op:'union'}));
    assert.equal(bp.parts.length,2);
    const sample=phase=>run(bp,['--anim','walk','--phase',String(phase)]).parts;
    const rest=sample(0);
    for(const phase of [.125,.25,.375,.5,.625,.75,.875]){
      const pose=sample(phase);
      for(const [i,boot] of pose.entries()){
        const delta=boot.bounds[0][1]-rest[i].bounds[0][1];
        const left=boot.id==='l_foot';
        if(phase===.5 || left===(phase<.5)){
          assert.ok(Math.abs(delta)<1e-5,role+' stance '+phase+' '+delta);
        }else assert.ok(delta>.015,role+' swing '+phase+' '+delta);
      }
    }
  }
});

test('spline control points support joints and tracked scalars and reject missing references',()=>{
  const bp=hero('sword');
  bp.parts=[{type:'spline_tube',points:[[0,0,0,.02],[1,'@sway',0,.02]],mat:'robe_white',subdiv:1}];
  const y=phase=>run(bp,['--anim','walk','--phase',phase]).bounds[1][1];
  assert.ok(y('0.25')>y('0.75')+.02);
  bp.parts[0].points=['@ribbon_0',['+','@ribbon_tip',[0,.1,0]]];
  assert.ok(run(bp).bounds[0][1]>.5);
  bp.parts[0].points[0]='@missing';
  assert.match(run(bp,[],1).error,/spline_tube/);
});

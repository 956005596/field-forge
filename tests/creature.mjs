import {test} from 'node:test';
import {roster} from '../tools/bestiary/roster.mjs';
import {keys} from '../tools/dragon-battle/poses.mjs';
import daylight from '../previews/creatures/dragon/daylight.js';
import assert from 'node:assert/strict';
import {copyFileSync, mkdtempSync, readFileSync, rmSync, writeFileSync} from 'node:fs';
import {spawnSync} from 'node:child_process';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {fileURLToPath} from 'node:url';
import {decodeAtlas} from './support/atlas.mjs';

const root=fileURLToPath(new URL('../',import.meta.url));
const blueprint=JSON.parse(readFileSync(join(root,'blueprints/creatures/silver_moon.ff.json')));

function isolated(t){
  const cwd=mkdtempSync(join(tmpdir(),'ff-creature-'));
  t.after(()=>rmSync(cwd,{recursive:true,force:true}));
  const bin=join(cwd,process.platform === 'win32' ? 'ff.exe' : 'ff');
  copyFileSync(join(root,process.platform === 'win32' ? 'ff.exe' : 'ff'),bin);
  return (args=[],bp=blueprint,threads=2,invalid=false)=>{
    writeFileSync(join(cwd,'input.json'),JSON.stringify(bp));
    const out=join(cwd,'test.png');
    rmSync(out,{force:true});
    const r=spawnSync(bin,['creature','input.json','--out',out,...args],
      {cwd,env:{...process.env,FF_THREADS:String(threads)},encoding:'utf8'});
    if(invalid){assert.equal(r.status,1);return;}
    assert.equal(r.status,0,r.stderr);
    const report=JSON.parse(r.stdout);
    assert.ok(report.ok&&report.render_ms>0&&report.png_ms>0);
    const {w,h,rgba}=decodeAtlas(out);
    assert.equal(report.width,w);
    assert.equal(report.height,h);
    const surface=args.includes('--surface')?decodeAtlas(join(cwd,args[args.indexOf('--surface')+1])):null;
    const wear=args.includes('--wear')?decodeAtlas(join(cwd,args[args.indexOf('--wear')+1])):null;
    return {report,w,h,rgba,surface,wear};
  };
}
test('native wolf renders from just the executable and joint blueprint, no clipped coat',t=>{
  const run=isolated(t);
  for(const args of [[],['--size','256','--pixel']]){
    const {report,w,h,rgba}=run(args);
    assert.equal(report.touches_edge,false);
    assert.deepEqual([w,h],args.length?[256,205]:[640,512]);
    const [x,y,bw,bh]=report.content_xywh;
    assert.ok(x>0&&y>0&&bw>w*.85&&bh>h*.85);
    let count=0;
    for(let i=3;i<rgba.length;i+=4){
      if(args.length)assert.ok(rgba[i]===255||rgba[i]===0);
      if(rgba[i])count++;
    }
    assert.ok(count>w*h*.4&&count<w*h*.8);
    for(const [mode,n] of [[['--reference'],1],[[],1],[[],4]]){
      assert.ok(rgba.equals(run([...args,...mode],blueprint,n).rgba),'mismatched pixels');
    }
  }
});
test('proportions, fur flow, material and seed change the result',t=>{
  const run=isolated(t),args=['--size','192'];
  const original=run(args).rgba;
  for(const adjust of [
    b=>b.seed++, b=>b.skeleton.head[1]-=8, b=>b.skeleton.near_paw[0]+=25,
    b=>b.antlers.spread=.65, b=>b.fur.density=0, b=>b.fur.length=.7,
    b=>b.materials.aura='#ee7744'
  ]){
    const bp=structuredClone(blueprint);
    adjust(bp);
    assert.ok(!run(args,bp).rgba.equals(original));
  }
});
test('invalid creature inputs and unsupported tracks fail clearly',t=>{
  const run=isolated(t);
  for(const change of [{seed:-1},{seed:1.5},{creature:'hawk'},{rows:['a']},
    {skeleton:{}},{materials:{fur:[]}},{fur:{density:1e3}},{tracks:{idle:[]}}]){
    run([],{...blueprint,...change},1,true);
  }
  for(const size of ['1','640x512','1281'])run(['--size',size],blueprint,1,true);
});

function cell(image,frame){
  const {report:{frame_width:w,frame_height:h,columns},rgba}=image;
  const bytes=Buffer.alloc(w*h*4);
  for(let row=0;row<h;row++){
    const offset=((Math.floor(frame/columns)*h+row)*image.w+frame%columns*w)*4;
    rgba.copy(bytes,row*w*4,offset,offset+w*4);
  }
  return bytes;
}
test('motion sheets preserve stance, stable attachment points and exact indexed frame reads',t=>{
  const run=isolated(t);
  let anchor,rest;
  for(const name of ['idle','attack','hit']){
    const args=['--anim',name,'--size','152','--pixel'];
    const image=run(args);
    const {report:r}=image;
    const clip=blueprint.animations[name];
    assert.equal(r.frames,clip.frames);
    assert.equal(r.poses.length,r.frames);
    assert.equal(r.fps,clip.fps);
    assert.equal(r.loop,clip.loop);
    assert.equal(r.touches_edge,false);
    assert.equal(r.impact_frame,clip.impact_frame??-1);
    anchor??=r.foot_anchor_px;
    rest??=cell(image,0);
    assert.deepEqual(r.foot_anchor_px,anchor);
    assert.ok(rest.equals(cell(image,0)));
    if(!clip.loop)assert.ok(rest.equals(cell(image,r.frames-1)));
    for(const [index,pose] of r.poses.entries()){
      assert.equal(pose.index,index);
      const [x,y,w,h]=pose.content_xywh;
      assert.ok(x>0&&y>0&&x+w<r.frame_width&&y+h<r.frame_height);
      if(name!=='attack')assert.deepEqual(pose.sockets.paw,r.poses[0].sockets.paw);
      if(index)assert.ok(!cell(image,index).equals(cell(image,index-1)));
    }
    const at=clip.impact_frame??Math.floor(r.frames/2);
    const one=run([...args,'--frame',String(at),'--reference']);
    assert.ok(cell(image,at).equals(one.rgba));
    assert.deepEqual(one.report.poses,[r.poses[at]]);
    if(name==='attack'){
      const [start,impact]=[r.poses[0].sockets,r.poses[at].sockets];
      assert.ok(impact.paw[0]<start.paw[0]-10&&impact.jaw[1]>start.jaw[1]+6);
      assert.ok(image.rgba.equals(run(args,blueprint,1).rgba));
    }
  }
});
test('an external motion source can animate a second blueprint with its own colors',t=>{
  const run=isolated(t);
  const variant=structuredClone(blueprint);
  variant.materials.aura='#ff6633';
  const args=['--size','128','--anim','attack','--frame','11'];
  const expected=run(args,variant);
  delete variant.tracks;delete variant.animations;delete variant.motion_scale;
  const actual=run([...args,'--motion',join(root,'blueprints/creatures/silver_moon.ff.json')],variant);
  assert.ok(actual.rgba.equals(expected.rgba));
  assert.ok(!actual.rgba.equals(run(args).rgba));
});
test('bad motion keys, unmatched loops and oversized sheets fail cleanly',t=>{
  const run=isolated(t);
  for(const edit of [
    b=>b.tracks.idle.tail[0][1]=8, b=>b.tracks.idle.unknown=[[0,1],[40,1]],
    b=>b.tracks.attack.jaw[1][0]=0,b=>b.animations.attack.impact_frame=24,
    b=>b.tracks.attack.jaw[1][1]=2,b=>b.tracks.hit.head[0].pop(),
    b=>b.animations.attack.fps=0,b=>b.motion_scale=-1
  ]){
    const bp=structuredClone(blueprint);
    edit(bp);
    run(['--anim','idle'],bp,1,true);
  }
  for(const args of [['--frame','2'],['--anim','cast'],['--anim','attack','--frame','24'],
    ['--anim','idle','--size','1280'],['--motion','input.json']]){
    run(args,blueprint,1,true);
  }
});

const dragonPath=join(root,'blueprints/creatures/ember_dragon.ff.json');
const dragon=JSON.parse(readFileSync(dragonPath));
test('native dragon material, wings and crest render without source art',t=>{
  const run=isolated(t);
  const still=run([],dragon);
  assert.ok(!still.report.touches_edge);
  assert.ok(still.rgba.equals(run(['--reference'],dragon).rgba));
  const args=['--size','176','--pixel'];
  const base=run(args,dragon).rgba;
  for(const edit of [
    b=>b.seed++,b=>b.scales.density=0,b=>b.scales.length=.6,
    b=>b.crest.height=.6,b=>b.wings.span=.7,b=>b.wings.depth=.7,
    b=>b.materials.membrane='#3388aa',b=>b.materials.metal='#ff7799'
  ]){
    const variant=structuredClone(dragon);
    edit(variant);
    assert.ok(!run(args,variant).rgba.equals(base));
  }
});
test('dragon wing, tail and jaw move independently and all clips return to a common stance',t=>{
  const run=isolated(t);
  let start;
  for(const [name,clip] of Object.entries(dragon.animations)){
    const args=['--size','192','--anim',name];
    const atlas=run(args,dragon,4);
    const {poses,touches_edge,frames}=atlas.report;
    assert.equal(frames,clip.frames);
    assert.ok(!touches_edge);
    start??=cell(atlas,0);
    assert.ok(cell(atlas,0).equals(start));
    if(!clip.loop)assert.ok(cell(atlas,frames-1).equals(start));
    for(const {index,sockets} of poses){
      assert.deepEqual(Object.keys(sockets).sort(),['head','jaw','paw','tail','wrist']);
      for(const [x,y] of Object.values(sockets))assert.ok(x>0&&x<192&&y>0&&y<154);
      if(index)assert.ok(!cell(atlas,index-1).equals(cell(atlas,index)));
    }
    const at=clip.impact_frame??Math.floor(frames/3);
    const one=run([...args,'--frame',String(at),'--reference'],dragon);
    assert.ok(cell(atlas,at).equals(one.rgba));
    assert.deepEqual(one.report.poses,[poses[at]]);
    if(name==='attack'){
      const a=poses[0].sockets,b=poses[at].sockets;
      assert.ok(b.jaw[0]<a.jaw[0]-15&&b.paw[0]<a.paw[0]-20);
      assert.ok(b.wrist[1]>a.wrist[1]+8&&b.tail[1]<a.tail[1]-6);
      const variant=structuredClone(dragon);
      delete variant.tracks;delete variant.animations;delete variant.motion_scale;
      const reused=run([...args,'--motion',dragonPath],variant);
      assert.ok(atlas.rgba.equals(reused.rgba));
    }
  }
});
test('dragon-only motion channels work individually and incompatible inputs fail',t=>{
  const run=isolated(t);
  const args=['--anim','idle','--size','192','--frame','20'];
  const base=run(args,dragon);
  for(const key of ['wing','fan','neck']){
    const bp=structuredClone(dragon);
    delete bp.tracks.idle[key];
    const art=run(args,bp);
    assert.ok(!art.rgba.equals(base.rgba));
    assert.deepEqual(art.report.poses[0].sockets.head,base.report.poses[0].sockets.head);
    const wolf=structuredClone(blueprint);
    wolf.tracks.idle[key]=dragon.tracks.idle[key];
    run(args,wolf,1,true);
  }
  for(const edit of [
    b=>b.wings.depth=0,b=>b.wings.span=2,b=>b.materials.membrane='bad',
    b=>b.image='base.png',b=>b.tracks.idle.fan[1][1]=1,b=>b.tracks.idle.wing[2].pop(),
    b=>b.tracks.idle.mane=blueprint.tracks.idle.mane
  ]){
    const bp=structuredClone(dragon);
    edit(bp);run(args,bp,1,true);
  }
});

test('surface pass follows posed sweep rails without modifying color or alpha',t=>{
  const run=isolated(t);
  for(const [bp,flags] of [[dragon,[]],[blueprint,['--pixel']]]){
    const args=['--size','256','--anim','attack',...flags];
    const map=['--surface','surface.png'];
    const sheet=run([...args,...map],bp);
    const {report,surface,rgba,w,h}=sheet;
    assert.equal(report.surface_format,'normal_xy_finish_v1');
    assert.deepEqual([surface.w,surface.h],[w,h]);
    assert.ok(rgba.equals(run(args,bp).rgba));
    const types=new Set();
    for(let i=0;i<rgba.length;i+=4){
      assert.equal(surface.rgba[i+3],rgba[i+3]);
      if(!rgba[i+3])continue;
      const x=surface.rgba[i]-128,y=surface.rgba[i+1]-128;
      assert.ok(x*x+y*y<=128*128);
      types.add(surface.rgba[i+2]);
    }
    if(bp===dragon)for(const finish of [8,104,160,255])assert.ok(types.has(finish));
    const one=run([...args,...map,'--frame','12','--reference'],bp);
    const frame=n=>cell({...surface,report},n);
    assert.ok(one.surface.rgba.equals(frame(12)));
    assert.ok(!frame(0).equals(frame(12)));
    assert.ok(frame(0).equals(frame(23)));
  }
  run(['--out','bad.png','--surface','bad.png'],dragon,1,true);
});

test('daylight follows local wall time, travels east to west and wraps smoothly',()=>{
  const {sample,localMinutes}=daylight;
  assert.equal(localMinutes(new Date(2026,0,3,17,5,30)),1025.5);
  assert.deepEqual(sample(1440),sample(0));
  assert.deepEqual(sample(-1),sample(1439));
  assert.equal(sample(720).day,1);
  assert.equal(sample(0).day,0);
  assert.ok(sample(390).x<-.9&&sample(1060).x>.9);
  assert.ok(sample(720).sun.height>.99&&sample(0).moon.height>.99);
  for(let i=0;i<1440;i++){
    const a=sample(i),b=sample(i+1);
    for(const prop of ['direction','key','ambient','sky','ground','haze'])
      assert.ok(a[prop].every((v,j)=>Math.abs(v-b[prop][j])<.06));
  }
});

test('wear maps preserve original atlases, pose binding, frame lookup and alpha',t=>{
  const run=isolated(t);
  for(const [bp,clip,frame] of [[dragon,'idle',26],[dragon,'attack',12],[blueprint,'attack',8]]){
    const args=['--anim',clip,'--size','144','--surface','lighting.png'];
    const extra=['--wear','wear.png'];
    const old=run(args,bp);
    const atlas=run([...args,...extra],bp,3);
    const {wear,report}=atlas;
    assert.equal(report.wear_format,'fracture_erosion_order_v1');
    assert.ok(old.rgba.equals(atlas.rgba)&&old.surface.rgba.equals(atlas.surface.rgba));
    assert.deepEqual([atlas.w,atlas.h],[wear.w,wear.h]);
    let wing=0,cracks=0;
    for(let i=0;i<wear.rgba.length;i+=4){
      assert.equal(wear.rgba[i+3],atlas.rgba[i+3]);
      if(wear.rgba[i]>192)cracks++;
      if(wear.rgba[i+1]>160)wing++;
    }
    assert.ok(cracks>10);
    assert.equal(wing>0,bp===dragon);
    const one=run([...args,...extra,'--frame',String(frame),'--reference'],bp,1);
    const at=n=>cell({...wear,report},n);
    assert.ok(at(frame).equals(one.wear.rgba));
    assert.ok(!at(0).equals(at(frame)));
    if(!report.loop)assert.ok(at(0).equals(at(report.frames-1)));
  }
  run(['--wear','a.png','--surface','a.png'],dragon,1,true);
  run(['--wear','a.png','--out','a.png'],dragon,1,true);
});

const forestBosses=['crag_titan','blood_bat','storm_roc','ancient_tree'];
const otherRigs=roster.map(b=>b.id).filter(id=>!['ember_dragon','silver_moon'].includes(id));
for(const id of [...otherRigs,...forestBosses]){
  test(id+' has aligned native poses, damage maps and a recoverable attack',t=>{
    const run=isolated(t);
    const bp=JSON.parse(readFileSync(join(root,'blueprints/creatures',id+'.ff.json')));
    let rest;
    for(const action of ['idle','attack']){
      const args=['--anim',action,'--size','144','--surface','lighting.png','--wear','wear.png'];
      const atlas=run(args,bp);
      const {report:r,rgba,wear,surface}=atlas;
      assert.equal(r.touches_edge,false);
      assert.equal(r.frames,action==='idle'?40:24);
      assert.equal(r.fps,action==='idle'?20:24);
      assert.equal(r.loop,action==='idle');
      assert.ok(keys[action].every(i=>r.poses[i]?.index===i));
      for(const {sockets} of r.poses){
        for(const joint of ['chest','hip','head','paw','jaw']){
          const [x,y]=sockets[joint];
          assert.ok(x>0&&x<r.frame_width&&y>0&&y<r.frame_height,joint);
        }
      }
      for(let i=3;i<rgba.length;i+=4){
        assert.equal(rgba[i],wear.rgba[i]);
        assert.equal(rgba[i],surface.rgba[i]);
      }
      assert.ok(wear.rgba.some((v,i)=>i%4===1&&v>160),'missing erosion zones');
      rest??=cell(atlas,0);
      assert.ok(rest.equals(cell(atlas,0)));
      assert.ok(!rest.equals(cell(atlas,action==='idle'?5:12)));
      if(action==='attack'){
        assert.equal(r.impact_frame,12);
        assert.ok(rest.equals(cell(atlas,23)));
        const impact=run([...args,'--frame','12','--reference'],bp,1);
        for(const pass of ['surface','wear'])
          assert.ok(impact[pass].rgba.equals(cell({...atlas[pass],report:r},12)),pass);
        assert.ok(impact.rgba.equals(cell(atlas,12)));
      }
    }
  });
}

test('forest mobs are small native loops and wind up to a distinct attack pose',t=>{
  const run=isolated(t);
  for(const id of ['dew_slime','frost_fox','lamp_mushroom','amber_beetle','red_bat','briar_sprout']){
    const bp=JSON.parse(readFileSync(join(root,'blueprints/creatures',id+'.ff.json')));
    const args=['--size','256','--surface','lighting.png','--wear','wear.png'];
    const idle=run([...args,'--anim','idle'],bp);
    const strike=run([...args,'--anim','attack'],bp);
    for(const image of [idle,strike]){
      const {report:r,rgba,surface,wear}=image;
      assert.equal(r.touches_edge,false,id);
      assert.equal(r.columns,8);
      assert.equal(r.loop,image===idle);
      assert.equal(r.frames,image===idle?12:8);
      assert.equal(r.fps,image===idle?8:12);
      for(let i=3;i<rgba.length;i+=4){
        assert.equal(rgba[i],wear.rgba[i]);
        assert.equal(rgba[i],surface.rgba[i]);
      }
    }
    const rest=cell(idle,0);
    assert.equal(strike.report.impact_frame,4);
    assert.ok(!rest.equals(cell(idle,3)),id);
    assert.ok(!rest.equals(cell(strike,4)),id);
    for(const i of [0,7])assert.ok(rest.equals(cell(strike,i)),id);
  }
});

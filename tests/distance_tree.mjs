// make && FF_THREADS=1 node --test tests/distance_tree.mjs
import {test} from 'node:test';
import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import {mkdtempSync,readFileSync,rmSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {fileURLToPath} from 'node:url';

const root=fileURLToPath(new URL('../',import.meta.url));
const bin=process.env.FF_BIN || join(root,process.platform === 'win32' ? 'ff.exe' : 'ff');
function workspace(t){
  const cwd=mkdtempSync(join(tmpdir(),'ff-distance-'));
  t.after(()=>rmSync(cwd,{recursive:true,force:true}));
  return cwd;
}
function check(cmd,args,opts){
  const r=spawnSync(cmd,args,{encoding:'utf8',...opts});
  assert.equal(r.status,0,r.error?.message || r.stderr || r.stdout);
  return r.stdout;
}

test('accelerated distance, voxel and depth APIs match the interpreter byte for byte',t=>{
  const cwd=workspace(t);
  const exe=join(cwd,'probe');
  check('cc',['-O3','-ffast-math','-pthread','-Inative_cli','tests/distance_tree.c',
    'native_cli/ff_kernel.c','native_cli/ff_bounds.c','native_cli/ff_accel.c','-lm','-o',exe],{cwd:root});
  check(exe,[],{cwd});
});

test('matte dragon and repeated buildings retain pixels, ownership and anchors',t=>{
  const cwd=workspace(t);
  function render(path,args,enabled){
    const env={...process.env,FF_THREADS:'1',FF_ACCEL:enabled?'1':'0'};
    const report=check(bin,['render',join(root,path),'--size','80x60','--out','probe.png',...args],{cwd,env});
    return {report,png:readFileSync(join(cwd,'probe.png'))};
  }
  for(const [path,args] of [
    ['previews/ashridge-elder/scale-study/威胁正面.ff.json',['--draft']],
    ['previews/ashridge-elder/scale-study/战斗视角.ff.json',['--pixel']],
    ['previews/skyworks/observatory.ff.json',[]]
  ]) assert.deepEqual(render(path,args,true),render(path,args,false),path);
});

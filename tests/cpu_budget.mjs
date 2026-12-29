// From field-forge: make && node --test tests/cpu_budget.mjs
import {test} from 'node:test';
import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import {mkdtempSync,readFileSync,rmSync,writeFileSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {fileURLToPath} from 'node:url';
const root=fileURLToPath(new URL('../',import.meta.url));

test('FF defaults to at most three workers, opt-in is bounded, thread count preserves pixels',t=>{
  const cwd=mkdtempSync(join(tmpdir(),'ff-thread-budget-'));
  t.after(()=>rmSync(cwd,{recursive:true,force:true}));
  writeFileSync(join(cwd,'budget.c'), '#include "ff_parallel.h"\n#include <stdio.h>\nint main(void){ printf("%d",ff_thread_budget(10)); }');
  const cc=spawnSync('cc',['-I',join(root,'native_cli'),'budget.c','-o','budget'],{cwd,encoding:'utf8'});
  assert.equal(cc.status,0,cc.stderr);
  const base={...process.env};
  delete base.FF_THREADS;
  const budget=value=>{
    const env=value===undefined?base:{...base,FF_THREADS:value};
    const res=spawnSync(join(cwd,'budget'),[],{cwd,env,encoding:'utf8'});
    assert.equal(res.status,0,res.stderr);
    return Number(res.stdout);
  };
  assert.ok(budget()>=1 && budget()<=3);
  assert.equal(budget('99'),budget());
  assert.equal(budget('1'),1);
  const bp={name:'fixture',rig:'static',parts:[{type:'box',size:[2,1,1],at:[.2,0,.15],rot_deg:[21,19,34]}]};
  function run(out,FF_THREADS){
    const r=spawnSync(process.env.FF_BIN || join(root,process.platform === 'win32' ? 'ff.exe' : 'ff'),['render','-','--size','96x96','--out',out],
      {cwd,env:{...base,FF_THREADS},encoding:'utf8',input:JSON.stringify(bp)});
    assert.equal(r.status,0,r.stderr||r.stdout);
    return readFileSync(join(cwd,out));
  }
  assert.deepEqual(run('one.png','1'),run('three.png','3'));
});

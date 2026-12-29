// From field-forge: make && node --test tests/material.mjs
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';

const root=fileURLToPath(new URL('../',import.meta.url));
test('specular gain is opt-in and changes shading, not geometry, in both render styles',t=>{
  const cwd=mkdtempSync(join(tmpdir(),'ff-material-'));
  t.after(()=>rmSync(cwd,{recursive:true,force:true}));
  function render(name,spec,opts) {
    const mat={base:'#62564A',metallic:0.65,roughness:0.73,rim:'#A09586'};
    if(spec!==undefined) mat.specular_gain=spec;
    const input={name:'test',rig:'static',materials:{mat},parts:[{type:'sphere',r:1,mat:'mat'}]};
    const r=spawnSync(process.env.FF_BIN || join(root,process.platform === 'win32' ? 'ff.exe' : 'ff'),
      ['render','-','--size','128x128','--out',name, ...opts],
      {cwd,input:JSON.stringify(input),encoding:'utf8'});
    assert.equal(r.status,0,r.error?.message || r.stderr || r.stdout);
    return {meta:JSON.parse(r.stdout),png:readFileSync(join(cwd,name))};
  }
  for(const opts of [[],['--pixel']]){
    const legacy=render('legacy.png',undefined,opts), full=render('full.png',1,opts), matte=render('matte.png',0,opts);
    assert.deepEqual(legacy.png,full.png);
    assert.notDeepEqual(legacy.png,matte.png);
    assert.deepEqual(legacy.meta.content_xywh,matte.meta.content_xywh);
    assert.deepEqual(legacy.meta.origin_px,matte.meta.origin_px);
  }
});

// Run after make. Includes file encoding but not process startup in the phase timings.
import assert from 'node:assert/strict';
import {execFileSync} from 'node:child_process';
import {mkdtempSync,rmSync,statSync} from 'node:fs';
import {tmpdir,cpus} from 'node:os';
import {join} from 'node:path';
import {fileURLToPath} from 'node:url';
import {decodeAtlas} from '../tests/support/atlas.mjs';

const root=fileURLToPath(new URL('../',import.meta.url));
const cwd=mkdtempSync(join(tmpdir(),'ff-compare-'));
const rounds=11;
const modes={reference:{flags:['--reference'],threads:1},single:{flags:[],threads:1},fast:{flags:[],threads:2}};
const median=s=>s.sort((a,b)=>a-b)[s.length>>1];
function measure(args){
  const samples=Object.fromEntries(Object.keys(modes).map(k=>[k,[]]));
  let expected;
  for(let i=-2;i<rounds;i++){
    const order=Object.entries(modes);
    if(i%2)order.reverse();
    for(const [name,{flags,threads}] of order){
      const path=join(cwd,name+'.png');
      const start=performance.now();
      const out=execFileSync(join(root,process.platform === 'win32' ? 'ff.exe' : 'ff'),['creature',join(root,'blueprints/creatures/silver_moon.ff.json'),
        '--out',path,...args,...flags],{cwd,encoding:'utf8',env:{...process.env,FF_THREADS:String(threads)}});
      const wall=performance.now()-start;
      const {render_ms, png_ms}=JSON.parse(out);
      const rgba=decodeAtlas(path).rgba;
      expected??=rgba;
      assert.ok(expected.equals(rgba),'render output changed');
      if(i>=0)samples[name].push({render_ms,png_ms,combined_ms:render_ms+png_ms,cli_ms:wall,bytes:statSync(path).size});
    }
  }
  for(const [mode,rows] of Object.entries(samples))
    samples[mode]=Object.fromEntries(Object.keys(rows[0]).map(key=>[key,+median(rows.map(r=>r[key])).toFixed(3)]));
  return samples;
}
try {
  console.log(JSON.stringify({cpu:cpus()[0].model,rounds,warmup:2,unit:'median',
    hd:measure(['--size','640']),pixel:measure(['--size','256','--pixel'])},null,2));
}finally{rmSync(cwd,{recursive:true,force:true});}

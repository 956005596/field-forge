// From field-forge: make && node --test tests/render_cache.mjs
import {test} from 'node:test';
import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import {mkdtempSync, readFileSync, rmSync, writeFileSync, readdirSync, realpathSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {fileURLToPath} from 'node:url';
import {decodeAtlas} from './support/atlas.mjs';


const root=fileURLToPath(new URL('../',import.meta.url));
test('render cache restores exact pixels and invalidates on all render dependencies',t=>{
  const cwd=mkdtempSync(join(tmpdir(),'ff-cache-test-'));
  t.after(()=>rmSync(cwd,{recursive:true,force:true}));
  const bp={name:'fixture',rig:'static',parts:[{id:'orb',type:'sphere',center:[0,0,0],r:1}]};
  function run(name,flags=[],status=0) {
    const r=spawnSync('python3',[join(root,'tools/render_cached.py'),'input.json','--out',name,
      '--cache-dir','cache','--','--size','64x64',...flags],{cwd,encoding:'utf8'});
    assert.equal(r.status,status,r.error?.message || r.stdout || r.stderr);
    return JSON.parse(r.stdout);
  }
  const write=()=>writeFileSync(join(cwd,'input.json'),JSON.stringify(bp));
  write();
  assert.equal(run('first.png').cache,'miss');
  assert.equal(run('second.png').cache,'hit');
  assert.deepEqual(readFileSync(join(cwd,'first.png')),readFileSync(join(cwd,'second.png')));
  assert.equal(run('shifted.png',['--az','45']).cache,'miss');
  bp.parts[0].r=2;
  write();
  assert.equal(run('changed.png').cache,'miss');
  const entries=readdirSync(join(cwd,'cache')).length;
  bp.parts[0].type='no_such_shape';
  write();
  assert.match(run('broken.png',[],1).error,/unknown primitive/);
  assert.equal(readdirSync(join(cwd,'cache')).length,entries);
});

test('cold, warm, and rebuilt cache publish the full render bundle to requested names', t => {
  const cwd = mkdtempSync(join(tmpdir(),'ff-cache-bundle-'));
  t.after(() => rmSync(cwd, {recursive: true, force: true}));
  const bp = join(root, 'previews/ashridge-elder/scale-study/威胁正面.ff.json');
  const names = ['albedo','depth','emissive','id','mask','normal'];
  const flags = ['--size','96x72','--draft','--no-gpu','--channels','all'];
  const cache = (out, renderFlags = flags) => {
    const r = spawnSync('python3', [join(root,'tools/render_cached.py'), bp,
      '--out', out,'--cache-dir','bundle','--',...renderFlags], {cwd, encoding:'utf8'});
    assert.equal(r.status, 0, r.stderr || r.stdout);
    return JSON.parse(r.stdout);
  };
  const direct = spawnSync(join(root, process.platform === 'win32' ? 'ff.exe' : 'ff'),['render', bp, '--out','direct.png',...flags],{cwd,encoding:'utf8'});
  assert.equal(direct.status, 0, direct.stderr || direct.stdout);
  const directReport = JSON.parse(direct.stdout);
  const reference = Object.fromEntries(['png', ...names].map(ch =>
    [ch, readFileSync(join(cwd,ch === 'png' ? 'direct.png' : directReport.channels[ch]))]));
  const verify = (j, subpath, expected) => {
    assert.equal(j.cache, expected);
    assert.deepEqual(Object.keys(j.channels).sort(), names);
    assert.deepEqual(j.depth_range, directReport.depth_range);
    const out = join(realpathSync(cwd), subpath);
    assert.equal(j.png, out);
    for (const [ch, path] of Object.entries({png: j.png, ...j.channels})) {
      assert.equal(path, ch === 'png' ? out : out.replace(/\.png$/, `_${ch}.png`));
      assert.deepEqual(readFileSync(path), reference[ch], ch);
      const {w,h} = decodeAtlas(path);
      assert.deepEqual([w,h], [96,72]);
    }
  };
  verify(cache('first/dragon.png'), 'first/dragon.png', 'miss');
  // Same output must be restored, even if one delivered channel was deleted.
  rmSync(join(cwd,'first/dragon_normal.png'));
  verify(cache('first/dragon.png'), 'first/dragon.png', 'hit');
  verify(cache('new dir/relabel.png'), 'new dir/relabel.png', 'hit');
  const [entry] = readdirSync(join(cwd,'bundle'));
  rmSync(join(cwd,'bundle',entry,'image_id.png'));
  verify(cache('repaired/dragon.png'), 'repaired/dragon.png', 'miss');
  writeFileSync(join(cwd,'bundle',entry,'image_depth.png'), 'corrupted cached PNG');
  verify(cache('corrupt/dragon.png'), 'corrupt/dragon.png', 'miss');
  verify(cache('repaired-again/dragon.png'), 'repaired-again/dragon.png', 'hit');

  const subsetFlags = [...flags.slice(0,-2), '--channels', 'normal, id'];
  const subset = cache('subset/b.png', subsetFlags);
  assert.equal(subset.cache, 'miss');
  assert.deepEqual(Object.keys(subset.channels).sort(), ['id','normal']);
  const subsetWarm = cache('subset-copy/d.png', subsetFlags);
  assert.equal(subsetWarm.cache, 'hit');
  for (const ch of ['id','normal'])
    assert.deepEqual(readFileSync(subsetWarm.channels[ch]), reference[ch]);
});

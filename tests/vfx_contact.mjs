// From field-forge: make && FF_THREADS=1 node --test tests/vfx_contact.mjs
import {test} from 'node:test';
import assert from 'node:assert/strict';
import {spawnSync} from 'node:child_process';
import {existsSync,mkdtempSync,readFileSync,rmSync,writeFileSync} from 'node:fs';
import {tmpdir} from 'node:os';
import {join} from 'node:path';
import {fileURLToPath} from 'node:url';
import {decodeAtlas,hasAlpha,tile} from './support/atlas.mjs';

const root = fileURLToPath(new URL('../', import.meta.url));
function workspace(t) {
  const cwd = mkdtempSync(join(tmpdir(), 'ff-contact-'));
  t.after(() => rmSync(cwd, {recursive:true, force:true}));
  const run = (args, status = 0) => {
    const r = spawnSync(join(root,process.platform === 'win32' ? 'ff.exe' : 'ff'), args, {cwd, encoding:'utf8', env:{...process.env,FF_THREADS:'1'}});
    assert.equal(r.status,status,r.error?.message || r.stderr || r.stdout);
    return r;
  };
  const fx = (dir, name) => {
    const path = key => join(cwd, dir, name + key);
    const meta = JSON.parse(readFileSync(path('_fx.json')));
    const atlas = decodeAtlas(join(cwd, dir, meta.sheet));
    return {meta, atlas, contact: tile(atlas, meta.cell,
      meta.contact_frame % meta.cols, Math.floor(meta.contact_frame / meta.cols)),
      lua: readFileSync(path('_manifest.lua'),'utf8')};
  };
  const write = (name, j) => writeFileSync(join(cwd,name), JSON.stringify(j));
  return {run,fx,write,cwd};
}

for (const [name, sourceContact, destContact] of [
  ['vfx_arcane_nova',5,1], ['vfx_crimson_slash',4,1], ['vfx_thunder_strike',3,0],
]) test(`reduced ${name} preserves the actual impact texels`,t => {
  const {run,fx} = workspace(t);
  const bp = join(root,'blueprints','vfx',name+'.ff.json');
  run(['build-fx',bp,'--out','full']);
  const full = fx('full',name);
  run(['build',bp,'--grid','2x2','--frames','4','--out','reduced','--no-gpu']);
  const reduced = fx('reduced',name);
  run(['build-fx',bp,'--grid','2x2','--out','grid-only']);
  const implicit = fx('grid-only',name);
  assert.equal(full.meta.frames,18);
  assert.equal(full.meta.contact_frame,sourceContact);
  assert.equal(reduced.meta.frames,4);
  assert.equal(reduced.meta.contact_frame,destContact);
  assert.equal(reduced.meta.fps,full.meta.fps);
  assert.equal(reduced.meta.cols * reduced.meta.rows,4);
  assert.match(reduced.lua,new RegExp(`contact_frame = ${destContact + 1},`));
  assert.deepEqual(implicit.meta,reduced.meta);
  assert.ok(hasAlpha(reduced.contact), 'the marked frame cannot just be an empty tile');
  assert.deepEqual(reduced.contact,full.contact);
  assert.deepEqual(implicit.contact,full.contact);
});

test('the event is still in the single output tile and cyclic retiming keeps a late hit',t => {
  const {run,fx,write} = workspace(t);
  const name = 'vfx_arcane_nova';
  const bp = join(root,'blueprints','vfx',name+'.ff.json');
  run(['build-fx',bp,'--out','full']);
  run(['build-fx',bp,'--frames','1','--grid','1x1','--out','one']);
  const single = fx('one',name);
  assert.equal(single.meta.contact_frame,0);
  assert.deepEqual(single.contact,fx('full',name).contact);

  write('loop.json', {
    name:'loop',category:'vfx',cell:32,frames:12,contact_frame:11,loop:true,
    vfx_layers:[{type:'rune',color:'#ff5588',spin:0.75}],
  });
  run(['build-fx','loop.json','--out','loop-full']);
  run(['build-fx','loop.json','--frames','3','--out','loop-few']);
  const few = fx('loop-few','loop');
  assert.equal(few.meta.contact_frame,2);
  assert.ok(hasAlpha(few.contact));
  assert.deepEqual(few.contact,fx('loop-full','loop').contact);
});

test('Sakuga beat remains the same when lowering frame count',t => {
  const {run,fx} = workspace(t);
  const style = ['--style','sakuga','--size','32'];
  run(['build-fx','slash',...style,'--out','full']);
  run(['build-fx','slash',...style,'--frames','4','--out','short']);
  const full = fx('full','fx_slash'), short = fx('short','fx_slash');
  assert.equal(full.meta.frames,14);
  assert.equal(full.meta.contact_frame,2);
  assert.ok(short.meta.contact_frame >= 0 && short.meta.contact_frame < short.meta.frames);
  assert.deepEqual(short.contact,full.contact);
  assert.ok(hasAlpha(short.contact));
});

test('invalid source hit indices are rejected instead of publishing a false claim',t => {
  const {run,write,cwd} = workspace(t);
  for (const [i, contact_frame] of [18,-2,'5',5.5].entries()) {
    write('invalid.json', {name:'invalid',category:'vfx',frames:18,contact_frame,
      vfx_layers:[{type:'ring'}]});
    const r = run(['build-fx','invalid.json','--frames','4','--out','invalid'+i],1);
    assert.match(r.stderr,/contact_frame.*zero-based/);
    assert.equal(existsSync(join(cwd,'invalid'+i,'invalid_fx.json')),false);
    assert.equal(existsSync(join(cwd,'invalid'+i,'invalid.png')),false);
  }
});

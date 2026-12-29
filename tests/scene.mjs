// From field-forge: make && node --test tests/scene.mjs
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { inflateSync } from 'node:zlib';

const root = fileURLToPath(new URL('../', import.meta.url));
const heaven = join(root, 'blueprints', 'heaven_sanctuary.ff.json');
const recipe = JSON.parse(readFileSync(heaven, 'utf8'));
function workspace(t) {
  const cwd = mkdtempSync(join(tmpdir(), 'ff-scene-test-'));
  t.after(() => rmSync(cwd, {recursive: true, force: true}));
  function run(args, {input, status = 0} = {}) {
    const r = spawnSync(process.env.FF_BIN || join(root, process.platform === 'win32' ? 'ff.exe' : 'ff'), args, {
      cwd, encoding: 'utf8', input: input && JSON.stringify(input)
    });
    assert.equal(r.status, status, r.error?.message || r.stdout || r.stderr);
    return JSON.parse(r.stdout);
  }
  return {cwd, run};
}

test('legacy sanctuary inspects from its existing file and from stdin', t => {
  const {run} = workspace(t);
  const result = run(['inspect', heaven]);
  assert.deepEqual(run(['inspect', '-'], {input: recipe}), result);
  assert.equal(result.recipe, 'heaven_sanctuary');
  assert.equal(result.bounds_kind, 'render_volume');
  assert.equal(result.part_inspection, false);
  assert.deepEqual(result.size, [1280, 720]);
  assert.equal(result.params.plaza_half_w, 11.4);
});

test('legacy sanctuary renders with real alpha and reports a non-clipped content rectangle', t => {
  const {cwd, run} = workspace(t);
  const result = run(['render', heaven, '--out', 'heaven.png', '--size', '384x216']);
  assert.equal(result.touches_edge, false);
  assert.ok(result.content_xywh[2] > 200);
  const png = readFileSync(join(cwd, 'heaven.png'));
  assert.equal(png.readUInt32BE(16), 384);
  assert.equal(png.readUInt32BE(20), 216);
  assert.equal(png[25], 6); // RGBA
  const idat = [];
  for (let p = 8; p < png.length;) {
    const size = png.readUInt32BE(p);
    if (png.toString('ascii', p + 4, p + 8) === 'IDAT') idat.push(png.subarray(p + 8, p + 8 + size));
    p += 12 + size;
  }
  const rows = inflateSync(Buffer.concat(idat));
  let count = 0;
  for (let y = 0; y < 216; y++) {
    const row = y * (1 + 384 * 4);
    const filter = rows[row];
    assert.ok(filter === 0 || filter === 1);
    let alpha = 0;
    for (let x = 0; x < 384; x++) {
      const delta = rows[row + 1 + 4 * x + 3];
      alpha = filter === 1 ? (alpha + delta) & 255 : delta;
      if (alpha) count++;
    }
  }
  assert.equal(rows[4], 0);
  assert.equal(count, result.visible_px);
  assert.ok(count > 0 && count < 384 * 216);
});

test('unsupported legacy operations and invalid parameters report usable JSON errors', t => {
  const {run} = workspace(t);
  assert.match(run(['inspect', heaven, '--part', 'plaza'], {status: 1}).error, /omit --part/);
  const input = {...recipe, params: {...recipe.params, plaza_half_w: 999}};
  assert.match(run(['inspect', '-'], {input, status: 1}).error, /params.plaza_half_w/);
  assert.match(run(['inspect', '-'], {input: {...recipe, name: 'other'}, status: 1}).error, /nonempty parts array/);
  assert.match(run(['render', heaven, '--out', 'missing/heaven.png', '--draft'], {status: 1}).error, /could not write PNG/);
});

test('declarative large architecture and existing assets still render without clipping', t => {
  const {run} = workspace(t);
  const input = {name: 'large', category: 'scene', parts: [
    {id: 'plaza', type: 'box', center: [0, -0.5, 0], size: [28, 1, 16]},
    {id: 'pillars', type: 'cylinder', center: [-12, 3, -5], height: 6, r: 0.5,
      repeat: {count: 7, step: [4, 0, 0]}},
  ]};
  const result = run(['render', '-', '--out', 'large.png', '--draft'], {input});
  assert.equal(result.touches_edge, false);
  assert.equal(result.bounds[1][0] - result.bounds[0][0], 28);
  assert.ok(result.parts.find(p => p.id === 'pillars').visible_px > 100);
  for (const name of ['ember_forge', 'abyss_golem']) {
    const asset = run(['render', join(root, 'blueprints', name+'.ff.json'), '--out', name+'.png', '--draft']);
    assert.equal(asset.touches_edge, false);
    assert.ok(asset.parts.length > 1);
  }
});

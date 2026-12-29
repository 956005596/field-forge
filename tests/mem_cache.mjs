// From field-forge: make && FF_THREADS=1 node --test tests/mem_cache.mjs
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { existsSync, mkdtempSync, readFileSync, rmSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';
import { inflateSync } from 'node:zlib';

const root = fileURLToPath(new URL('../', import.meta.url));
const ff = process.env.FF_BIN || join(root, process.platform === 'win32' ? 'ff.exe' : 'ff');

function workspace(t) {
  const cwd = mkdtempSync(join(tmpdir(), 'ff-mc-test-'));
  t.after(() => rmSync(cwd, { recursive: true, force: true }));
  function run(args, extraEnv = {}, status = 0) {
    const r = spawnSync(ff, args, {
      cwd,
      encoding: 'utf8',
      env: { ...process.env, ...extraEnv }
    });
    assert.equal(r.status, status, r.stderr || r.stdout);
    return r;
  }
  return { cwd, run };
}

function decodeRgba(path) {
  const buf = readFileSync(path);
  const w = buf.readUInt32BE(16);
  const h = buf.readUInt32BE(20);
  const idat = [];
  for (let p = 8; p < buf.length;) {
    const len = buf.readUInt32BE(p);
    if (buf.toString('ascii', p + 4, p + 8) === 'IDAT') idat.push(buf.subarray(p + 8, p + 8 + len));
    p += 12 + len;
  }
  const raw = inflateSync(Buffer.concat(idat));
  const stride = 1 + w * 4;
  const px = new Uint8Array(w * h * 4);
  for (let y = 0; y < h; y++) {
    const row = y * stride;
    const filter = raw[row];
    for (let i = 0; i < w * 4; i++) {
      const val = raw[row + 1 + i];
      const left = (filter === 1 && i >= 4) ? px[y * w * 4 + i - 4] : 0;
      px[y * w * 4 + i] = (val + left) & 255;
    }
  }
  return { w, h, px };
}

test('full BVH + 8x8 tile culling matches FF_ACCEL=0 byte for byte on cape/blade/rigged mobs', t => {
  const { cwd, run } = workspace(t);
  for (const bpRel of [
    'blueprints/hd_showcase/solar_archmage.ff.json',
    'blueprints/mobs/ember_imp.ff.json',
    'blueprints/mobs/bone_skirmisher.ff.json'
  ]) {
    const bp = join(root, bpRel);
    run(['render', bp, '--size', '128x128', '--out', 'off.png'], { FF_ACCEL: '0', FF_THREADS: '1' });
    run(['render', bp, '--size', '128x128', '--out', 'on.png'],  { FF_ACCEL: '1', FF_THREADS: '1' });
    assert.deepEqual(readFileSync(join(cwd, 'on.png')), readFileSync(join(cwd, 'off.png')), bpRel);
  }
});

test('render --mem-cache matches exact silhouette & shading within tight tolerance and exports all channels', t => {
  const { cwd, run } = workspace(t);
  const bp = join(root, 'blueprints/hd_showcase/solar_archmage.ff.json');
  run(['render', bp, '--size', '256x256', '--out', 'exact.png'], { FF_MEM_CACHE: '0', FF_GPU: '0', FF_THREADS: '2' });
  const mr = run(['render', bp, '--size', '256x256', '--channels', 'all', '--mem-cache', '--out', 'mem.png'], { FF_GPU: '0', FF_THREADS: '2' });
  const rep = JSON.parse(mr.stdout);
  assert.equal(rep.mem_cache, true);
  for (const ch of ['normal', 'depth', 'mask', 'id', 'albedo']) {
    assert.ok(existsSync(join(cwd, rep.channels[ch])), `missing ${ch}`);
  }

  const a = decodeRgba(join(cwd, 'exact.png'));
  const b = decodeRgba(join(cwd, 'mem.png'));
  assert.equal(a.w, b.w);
  assert.equal(a.h, b.h);

  let unionFg = 0, interFg = 0, rgbDiffSum = 0, fgBoth = 0;
  for (let i = 0; i < a.px.length; i += 4) {
    const fa = a.px[i + 3] > 16;
    const fb = b.px[i + 3] > 16;
    if (fa || fb) unionFg++;
    if (fa && fb) {
      interFg++;
      fgBoth++;
      rgbDiffSum += (Math.abs(a.px[i] - b.px[i]) + Math.abs(a.px[i + 1] - b.px[i + 1]) + Math.abs(a.px[i + 2] - b.px[i + 2])) / 3;
    }
  }
  const iou = interFg / unionFg;
  const meanDiff = rgbDiffSum / fgBoth;
  assert.ok(iou >= 0.995, `silhouette IoU too low: ${iou}`);
  assert.ok(meanDiff < 4.0, `foreground RGB drift too high: ${meanDiff}`);
});

test('build --dirs 4 with default low-CPU mem-cache matches reference framing and emits clean sheets', t => {
  const { cwd, run } = workspace(t);
  const bp = join(root, 'blueprints/hd_showcase/solar_archmage.ff.json');
  run(['build', bp, '--dirs', '4', '--hd-size', '128', '--channels', 'normal,depth', '--no-combat', '--out', 'mc'], { FF_THREADS: '2' });
  const meta = JSON.parse(readFileSync(join(cwd, 'mc/solar_archmage_meta.json'), 'utf8'));
  const [m] = meta.mobs;
  assert.deepEqual(m.frame_size, [128, 128]);
  assert.equal(m.directions.length, 4);
  assert.equal(m.critic.edge_frames, 0);
  assert.equal(m.critic.empty_frames, 0);
  assert.ok(m.depth_range[0] < m.depth_range[1]);
});

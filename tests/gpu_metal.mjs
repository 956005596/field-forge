// From field-forge: make && node --test tests/gpu_metal.mjs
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
  const cwd = mkdtempSync(join(tmpdir(), 'ff-gpu-test-'));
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

function compareImages(p1, p2) {
  const a = decodeRgba(p1);
  const b = decodeRgba(p2);
  assert.equal(a.w, b.w);
  assert.equal(a.h, b.h);
  let unionFg = 0, interFg = 0, diffSum = 0, fgBoth = 0;
  for (let i = 0; i < a.px.length; i += 4) {
    const fa = a.px[i + 3] > 16;
    const fb = b.px[i + 3] > 16;
    if (fa || fb) unionFg++;
    if (fa && fb) {
      interFg++;
      fgBoth++;
      diffSum += (Math.abs(a.px[i] - b.px[i]) + Math.abs(a.px[i + 1] - b.px[i + 1]) + Math.abs(a.px[i + 2] - b.px[i + 2])) / 3;
    }
  }
  return { iou: unionFg ? interFg / unionFg : 1, meanDiff: fgBoth ? diffSum / fgBoth : 0 };
}

test('Metal GPU matches CPU exact renderer on mobs, hero, and matte dragon', t => {
  const { cwd, run } = workspace(t);
  for (const [bpRel, extra] of [
    ['blueprints/hd_showcase/solar_archmage.ff.json', []],
    ['blueprints/mobs/ember_imp.ff.json', []],
    ['blueprints/mobs/bone_skirmisher.ff.json', ['--pixel']],
    ['previews/ashridge-elder/scale-study/威胁正面.ff.json', ['--draft']]
  ]) {
    const bp = join(root, bpRel);
    const gr = run(['render', bp, '--size', '192x192', '--gpu', '--out', 'gpu.png', ...extra]);
    const grep = JSON.parse(gr.stdout);
    assert.equal(grep.gpu, true, bpRel);

    const cr = run(['render', bp, '--size', '192x192', '--no-gpu', '--out', 'cpu.png', ...extra]);
    const crep = JSON.parse(cr.stdout);
    assert.equal(crep.gpu, undefined, bpRel);

    const { iou, meanDiff } = compareImages(join(cwd, 'gpu.png'), join(cwd, 'cpu.png'));
    assert.ok(iou >= 0.998, `${bpRel} GPU/CPU silhouette IoU ${iou}`);
    assert.ok(meanDiff < 1.5, `${bpRel} GPU/CPU RGB diff ${meanDiff}`);
  }
});

test('Metal GPU render --channels all exports aligned multi-channel guides matching CPU', t => {
  const { cwd, run } = workspace(t);
  const bp = join(root, 'blueprints/hd_showcase/solar_archmage.ff.json');
  const gr = run(['render', bp, '--size', '256x256', '--channels', 'all', '--gpu', '--out', 'gpu.png']);
  const grep = JSON.parse(gr.stdout);
  assert.equal(grep.gpu, true);

  run(['render', bp, '--size', '256x256', '--channels', 'all', '--no-gpu', '--out', 'cpu.png']);
  for (const ch of ['normal', 'depth', 'mask', 'id', 'albedo']) {
    const gp = join(cwd, `gpu_${ch}.png`);
    const cp = join(cwd, `cpu_${ch}.png`);
    assert.ok(existsSync(gp), `missing ${gp}`);
    const { iou, meanDiff } = compareImages(gp, cp);
    assert.ok(iou >= 0.998, `${ch} IoU ${iou}`);
    assert.ok(meanDiff < 2.0, `${ch} meanDiff ${meanDiff}`);
  }
});

test('Metal GPU accelerates 256px 4-dir build with clean sheets and zero clipping', t => {
  const { cwd, run } = workspace(t);
  const bp = join(root, 'blueprints/hd_showcase/solar_archmage.ff.json');
  run(['build', bp, '--hd-size', '256', '--dirs', '4', '--channels', 'normal,depth', '--gpu', '--out', 'gpu256']);
  const meta = JSON.parse(readFileSync(join(cwd, 'gpu256/solar_archmage_meta.json'), 'utf8'));
  const [m] = meta.mobs;
  assert.deepEqual(m.frame_size, [256, 256]);
  assert.equal(m.directions.length, 4);
  assert.equal(m.critic.edge_frames, 0);
  assert.equal(m.critic.empty_frames, 0);
});

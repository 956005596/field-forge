// From field-forge: make && FF_THREADS=1 node --test tests/channels_hd.mjs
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
  const cwd = mkdtempSync(join(tmpdir(), 'ff-ch-test-'));
  t.after(() => rmSync(cwd, { recursive: true, force: true }));
  function run(args, { input, status = 0 } = {}) {
    const r = spawnSync(ff, args, {
      cwd,
      encoding: 'utf8',
      input: input ? JSON.stringify(input) : undefined,
      env: { ...process.env, FF_THREADS: process.env.FF_THREADS || '1' }
    });
    assert.equal(r.status, status, r.stderr || r.stdout);
    return r;
  }
  return { cwd, run };
}

function readPngInfo(path) {
  const buf = readFileSync(path);
  assert.equal(buf.subarray(0, 8).toString('hex'), '89504e470d0a1a0a');
  const w = buf.readUInt32BE(16);
  const h = buf.readUInt32BE(20);
  const colorType = buf[25];
  assert.equal(colorType, 6, `${path} should be RGBA`);
  const idat = [];
  for (let p = 8; p < buf.length;) {
    const len = buf.readUInt32BE(p);
    const typ = buf.toString('ascii', p + 4, p + 8);
    if (typ === 'IDAT') idat.push(buf.subarray(p + 8, p + 8 + len));
    p += 12 + len;
  }
  const raw = inflateSync(Buffer.concat(idat));
  const stride = 1 + w * 4;
  const pixels = new Uint8Array(w * h * 4);
  for (let y = 0; y < h; y++) {
    const row = y * stride;
    const filter = raw[row];
    assert.ok(filter === 0 || filter === 1);
    for (let i = 0; i < w * 4; i++) {
      const val = raw[row + 1 + i];
      const left = (filter === 1 && i >= 4) ? pixels[y * w * 4 + i - 4] : 0;
      pixels[y * w * 4 + i] = (val + left) & 255;
    }
  }
  return { w, h, pixels };
}

test('render --channels all exports aligned normal, depth, mask, id and albedo sibling PNGs', t => {
  const { cwd, run } = workspace(t);
  const scene = {
    name: 'ch_probe',
    category: 'scene',
    parts: [
      { id: 'pedestal', type: 'box', center: [0, 0.2, 0], size: [1.8, 0.4, 1.8], mat: 'obsidian' },
      { id: 'orb', type: 'sphere', center: [0, 1.1, 0], r: 0.55, mat: 'trim_gold' }
    ]
  };
  const r = run(['render', '-', '--out', 'probe.png', '--size', '192x192', '--channels', 'all'], { input: scene });
  const rep = JSON.parse(r.stdout);
  assert.equal(rep.ok, true);
  assert.equal(rep.touches_edge, false);
  assert.ok(rep.depth_range && rep.depth_range[0] < rep.depth_range[1]);
  assert.deepEqual(Object.keys(rep.channels).sort(), ['albedo', 'depth', 'emissive', 'id', 'mask', 'normal']);

  const emissive = readPngInfo(join(cwd, rep.channels.emissive));
  assert.deepEqual([emissive.w, emissive.h], [192, 192]);
  assert.ok(emissive.pixels.some((v, i) => i % 4 === 3 && v > 0));
  const mainInfo = readPngInfo(join(cwd, 'probe.png'));
  assert.equal(mainInfo.w, 192);
  assert.equal(mainInfo.h, 192);

  for (const ch of ['normal', 'depth', 'mask', 'id', 'albedo']) {
    const p = join(cwd, rep.channels[ch]);
    assert.ok(existsSync(p), `missing channel ${p}`);
    const info = readPngInfo(p);
    assert.equal(info.w, 192);
    assert.equal(info.h, 192);
    const colors = new Set();
    let nonZeroAlpha = 0;
    for (let i = 0; i < info.pixels.length; i += 4) {
      if (info.pixels[i + 3] > 0) {
        nonZeroAlpha++;
        colors.add((info.pixels[i] << 16) | (info.pixels[i + 1] << 8) | info.pixels[i + 2]);
      }
    }
    assert.ok(nonZeroAlpha > 100, `${ch} empty`);
    assert.ok(colors.size >= 2, `${ch} lacks variation`);
  }
});

test('render rejects unknown --channels names with JSON error', t => {
  const { run } = workspace(t);
  const bp = join(root, 'blueprints/ember_forge.ff.json');
  const r = run(['render', bp, '--out', 'bad.png', '--channels', 'bogus'], { status: 1 });
  const rep = JSON.parse(r.stdout);
  assert.equal(rep.ok, false);
  assert.match(rep.error, /invalid option/i);
});

test('build --hd-size 256 --dirs 4 --channels all builds scaled sheets, channel sheets, metadata and Lua manifest', t => {
  const { cwd, run } = workspace(t);
  const bp = join(root, 'blueprints/mobs/ember_imp.ff.json');
  run(['build', bp, '--out', 'imp256', '--dirs', '4', '--hd-size', '256', '--channels', 'normal,depth,mask,id,albedo', '--no-combat']);

  const meta = JSON.parse(readFileSync(join(cwd, 'imp256/ember_imp_meta.json'), 'utf8'));
  const [m] = meta.mobs;
  assert.deepEqual(m.frame_size, [256, 256]);
  assert.equal(m.directions.length, 4);
  assert.equal(m.critic.edge_frames, 0);
  assert.equal(m.critic.empty_frames, 0);
  assert.ok(m.depth_range && m.depth_range[0] < m.depth_range[1]);
  assert.ok(Math.abs(m.foot_anchor_px[0] - 128) < 1.0);
  assert.ok(m.foot_anchor_px[1] > 180 && m.foot_anchor_px[1] < 256);

  const cols = Math.max(...Object.values(m.animations).map(a => a.frames));
  const rows = Object.keys(m.animations).length;
  const expectW = 256 * cols;
  const expectH = 256 * rows;

  const chKeys = ['normal', 'depth', 'mask', 'id', 'albedo'];
  assert.deepEqual(Object.keys(m.channels).sort(), [...chKeys].sort());
  for (const ch of chKeys) {
    const topInfo = readPngInfo(join(cwd, 'imp256', m.channels[ch]));
    assert.equal(topInfo.w, expectW);
    assert.equal(topInfo.h, expectH);
  }
  for (const d of m.directions) {
    const sInfo = readPngInfo(join(cwd, 'imp256', d.sheet));
    assert.equal(sInfo.w, expectW);
    assert.equal(sInfo.h, expectH);
    for (const ch of chKeys) {
      const cInfo = readPngInfo(join(cwd, 'imp256', d.channels[ch]));
      assert.equal(cInfo.w, expectW);
      assert.equal(cInfo.h, expectH);
    }
  }

  const lua = readFileSync(join(cwd, 'imp256/ember_imp_manifest.lua'), 'utf8');
  assert.match(lua, /frame_size = \{ 256, 256 \}/);
  assert.match(lua, /channels = \{/);
  assert.match(lua, /normal = "image\/ember_imp_normal_sheet\.png"/);

  const html = readFileSync(join(cwd, 'imp256/preview.html'), 'utf8');
  assert.match(html, /2\.5D 实时打光/);
});

test('default build retains 128px frame_size and omits channels field', t => {
  const { cwd, run } = workspace(t);
  const bp = join(root, 'blueprints/hd_showcase/solar_staff.ff.json');
  run(['build', bp, '--out', 'staff']);
  const meta = JSON.parse(readFileSync(join(cwd, 'staff/solar_staff_meta.json'), 'utf8'));
  const [m] = meta.mobs;
  assert.deepEqual(m.frame_size, [128, 128]);
  assert.equal(m.channels, undefined);
  assert.equal(existsSync(join(cwd, 'staff/solar_staff_normal_sheet.png')), false);
});

// From field-forge: make && node --test tests/export.mjs
import { test } from 'node:test';
import assert from 'node:assert/strict';
import { spawnSync } from 'node:child_process';
import { mkdtempSync, mkdirSync, readFileSync, rmSync, writeFileSync } from 'node:fs';
import { tmpdir } from 'node:os';
import { join } from 'node:path';
import { fileURLToPath } from 'node:url';

const root = fileURLToPath(new URL('../', import.meta.url));
function workspace(t) {
  const cwd = mkdtempSync(join(tmpdir(), 'ff-test-'));
  t.after(() => rmSync(cwd, {recursive: true, force: true}));
  function run(args, status = 0) {
    const result = spawnSync(join(root, process.platform === 'win32' ? 'ff.exe' : 'ff'), args, {cwd, encoding: 'utf8'});
    assert.equal(result.status, status, result.stderr || result.stdout);
    return result;
  }
  const read = file => JSON.parse(readFileSync(join(cwd, file), 'utf8'));
  return {cwd, run, read};
}

test('pack resolves bundled sources outside the project and checks both sheets', t => {
  const {run, read} = workspace(t);
  run(['build-mobs', '--out', 'pack']);
  const pack = read('pack/mobs_meta.json');
  assert.equal(pack.mobs.length, 6);
  for (const {critic} of pack.mobs) {
    assert.equal(critic.checked_frames, 56);
    assert.equal(critic.edge_frames + critic.empty_frames, 0);
  }
});

test('eight directions share a foot anchor and use their own projected boxes', t => {
  const {run, read} = workspace(t);
  run(['build', join(root, 'blueprints/mobs/ember_imp.ff.json'), '--dirs', '8', '--out', 'imp']);
  const [m] = read('imp/ember_imp_meta.json').mobs;
  assert.equal(m.critic.checked_frames, 448);
  assert.equal(m.critic.edge_frames + m.critic.empty_frames, 0);
  const records = m.animations.idle.records_by_direction;
  assert.equal(Object.keys(records).length, 8);
  assert.notDeepEqual(records.s, records.sw);
  for (const {name} of m.directions) {
    // The imp's box is symmetric about x=z=0, with its base at y=0.
    const [x, y, w, h] = records[name][0].hurtbox_px;
    assert.ok(Math.abs(x + w / 2 - m.foot_anchor_px[0]) < 0.02);
    const scale = records.s[0].hurtbox_px[2] / 0.68;
    const originY = y + h / 2 + 0.66 * scale * Math.cos(22 * Math.PI / 180);
    assert.ok(Math.abs(originY - m.foot_anchor_px[1]) < 0.03);
  }
});

test('fixed framing reports clipping, automatic framing clears it', t => {
  const {cwd, run, read} = workspace(t);
  for (const auto_frame of [false, true]) {
    writeFileSync(join(cwd, 'probe.json'), JSON.stringify({
      name: 'probe', rig: 'static', critic: {ground_lock: false, auto_frame},
      parts: [{type: 'sphere', center: [2, 1, -0.55], r: 0.4}]
    }));
    run(['build', 'probe.json', '--out', 'test']);
    const [m] = read('test/probe_meta.json').mobs;
    assert.equal(m.grounded, false);
    assert.equal(m.critic.ground_err_px, 0);
    assert.equal(m.critic.edge_frames, auto_frame ? 0 : 2);
    assert.equal(m.critic.verdict, auto_frame ? 'PASS' : 'WARN');
  }
});

test('invalid directory and failed file writes exit unsuccessfully', t => {
  const {cwd, run} = workspace(t);
  const bp = join(root, 'blueprints/hd_showcase/solar_staff.ff.json');
  writeFileSync(join(cwd, 'blocked'), '');
  run(['build', bp, '--out', 'blocked'], 1);
  for (const file of ['solar_staff_sheet.png', 'solar_staff_voxel.json', 'solar_staff_meta.json',
                      'solar_staff_manifest.lua', 'preview.html']) {
    const dir = file + '-out';
    mkdirSync(join(cwd, dir, file), {recursive: true});
    const result = run(['build', bp, '--out', dir], 1);
    assert.ok(result.stderr.includes(file));
    assert.doesNotMatch(result.stdout, /\[SINGLE\]/);
  }
});

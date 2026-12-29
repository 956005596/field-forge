import {test} from 'node:test';
import assert from 'node:assert/strict';
import {spawn, spawnSync} from 'node:child_process';
import {copyFileSync, mkdirSync, mkdtempSync, readFileSync, rmSync} from 'node:fs';
import {createServer} from 'node:net';
import {tmpdir} from 'node:os';
import {join, resolve} from 'node:path';
import {fileURLToPath} from 'node:url';
import {setTimeout as delay} from 'node:timers/promises';
import {decodeAtlas} from './support/atlas.mjs';

const root = process.argv[2] ? resolve(process.argv[2]) : fileURLToPath(new URL('../', import.meta.url));
const binary = process.platform === 'win32' ? 'ff.exe' : 'ff';

test('portable CLI with Unicode paths, stdin and local preview', async t => {
  const cwd = mkdtempSync(join(tmpdir(), 'FF 测试 '));
  const app = join(cwd, '工具 包');
  const exe = join(app, binary);
  const assets = join(app, 'native_cli');
  const output = join(cwd, '输出 目录');
  mkdirSync(assets, {recursive: true});
  mkdirSync(output);
  copyFileSync(join(root, binary), exe);
  copyFileSync(join(root, 'native_cli', 'scene_api.json'), join(assets, 'scene_api.json'));
  const run = (args, input) => {
    const result = spawnSync(exe, args, {cwd, input, encoding: 'utf8'});
    assert.equal(result.status, 0, result.error || result.stderr || result.stdout);
    return result.stdout;
  };
  let server;
  t.after(async () => {
    if (server && server.exitCode === null && server.signalCode === null) {
      const stopped = new Promise(resolve => server.once('exit', resolve));
      server.kill();
      await stopped;
    }
    rmSync(cwd, {recursive: true, force: true});
  });
  assert.ok(JSON.parse(run(['describe'])));
  const sprite = join(output, 'sprite.png');
  run(['sprite', '-', '--out', sprite], JSON.stringify({rows: ['aa', 'aa'], palette: {a: '#ffffff'}}));
  assert.equal(decodeAtlas(sprite).w, 2);
  const input = join(cwd, '石 像.ff.json');
  copyFileSync(join(root, 'blueprints', 'abyss_golem.ff.json'), input);
  const image = join(output, '石 像.png');
  run(['render', input, '--out', image, '--size', '96x96', '--no-gpu']);
  assert.equal(decodeAtlas(image).w, 96);
  if (process.platform === 'win32') {
    const gpu = JSON.parse(run(['render', input, '--out', join(output, 'gpu.png'), '--size', '96x96', '--gpu']));
    if (gpu.gpu) {
      assert.equal(gpu.gpu_backend, 'opencl');
      assert.ok(gpu.gpu_device);
      console.log('OpenCL GPU', gpu.gpu_device);
    } else {
      console.log('CPU fallback');
      assert.deepEqual(readFileSync(join(output, 'gpu.png')), readFileSync(image));
    }
  }
  run(['build-fx', 'slash', '--style', 'pixel', '--out', join(output, '特效', '斩击')]);
  run(['build', join(root, 'blueprints/mobs/ember_imp.ff.json'), '--out', join(output, '角色', '小鬼'),
    '--no-combat', '--no-gpu', '--dirs', '1', '--pixel-size', '48']);

  const probe = createServer();
  await new Promise(resolve => probe.listen(0, '127.0.0.1', resolve));
  const port = probe.address().port;
  await new Promise(resolve => probe.close(resolve));
  server = spawn(exe, ['serve', output, String(port)], {cwd, stdio: 'ignore'});
  const url = 'http://127.0.0.1:' + port + '/sprite.png';
  let response;
  for (let i = 0; i < 50 && !response; i++) {
    try { response = await fetch(url); }
    catch { await delay(100); }
  }
  assert.equal(response?.status, 200);
  assert.deepEqual(Buffer.from(await response.arrayBuffer()), readFileSync(sprite));
});

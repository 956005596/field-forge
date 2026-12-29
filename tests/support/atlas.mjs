import assert from 'node:assert/strict';
import {readFileSync} from 'node:fs';
import {inflateSync} from 'node:zlib';

// FF writes 8-bit RGBA PNGs with the Sub filter. Compare decoded texels, not just metadata.
export function decodeAtlas(path) {
  const png = readFileSync(path);
  assert.equal(png.toString('hex', 0, 8), '89504e470d0a1a0a');
  assert.equal(png[24], 8, path);
  assert.equal(png[25], 6, path);
  const w = png.readUInt32BE(16), h = png.readUInt32BE(20);
  const chunks = [];
  for (let i = 8; i < png.length;) {
    const len = png.readUInt32BE(i);
    if (png.toString('ascii', i + 4, i + 8) === 'IDAT')
      chunks.push(png.subarray(i + 8, i + 8 + len));
    i += len + 12;
  }
  const scan = inflateSync(Buffer.concat(chunks));
  const stride = w * 4 + 1;
  assert.equal(scan.length, stride * h);
  const rgba = Buffer.alloc(w * h * 4);
  for (let y = 0; y < h; y++) {
    const filter = scan[y * stride];
    assert.ok(filter === 0 || filter === 1, 'unknown PNG filter');
    for (let x = 0; x < w * 4; x++) {
      const j = y * w * 4 + x;
      rgba[j] = (scan[y * stride + 1 + x] + (filter === 1 && x >= 4 ? rgba[j - 4] : 0)) & 255;
    }
  }
  return {w, h, rgba};
}

export function tile({w,h,rgba}, size, col, row) {
  assert.ok((col + 1) * size <= w && (row + 1) * size <= h, 'tile outside atlas');
  const pixels = Buffer.alloc(size * size * 4);
  for (let dy = 0; dy < size; dy++) {
    const start = ((row * size + dy) * w + col * size) * 4;
    rgba.copy(pixels, dy * size * 4, start, start + size * 4);
  }
  return pixels;
}

export function hasAlpha(rgba) {
  return rgba.some((v, i) => i % 4 === 3 && v > 0);
}

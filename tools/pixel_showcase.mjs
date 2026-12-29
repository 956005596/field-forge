#!/usr/bin/env node
// Zero-dependency crisp nearest-neighbor pixel showcase compositor with dark-sanctuary glow

import fs from "node:fs";
import zlib from "node:zlib";

// ---------------------------------------------------------------------------
// Minimal Zero-Dependency PNG Codec (RGBA / RGB input -> RGBA output)
// ---------------------------------------------------------------------------
const CRC_TABLE = (() => {
  const t = new Uint32Array(256);
  for (let n = 0; n < 256; n++) {
    let c = n;
    for (let k = 0; k < 8; k++) c = (c & 1) ? (0xedb88320 ^ (c >>> 1)) : (c >>> 1);
    t[n] = c >>> 0;
  }
  return t;
})();

function crc32(buf) {
  let c = 0xffffffff;
  for (let i = 0; i < buf.length; i++) c = CRC_TABLE[(c ^ buf[i]) & 0xff] ^ (c >>> 8);
  return (c ^ 0xffffffff) >>> 0;
}

function paeth(a, b, c) {
  const p = a + b - c;
  const pa = Math.abs(p - a);
  const pb = Math.abs(p - b);
  const pc = Math.abs(p - c);
  if (pa <= pb && pa <= pc) return a;
  if (pb <= pc) return b;
  return c;
}

function decodePng(filePath) {
  const buf = fs.readFileSync(filePath);
  const sig = [137, 80, 78, 71, 13, 10, 26, 10];
  for (let i = 0; i < 8; i++) {
    if (buf[i] !== sig[i]) throw new Error(`Invalid PNG signature: ${filePath}`);
  }

  let pos = 8;
  let w = 0, h = 0, bitDepth = 0, colorType = 0;
  const idats = [];

  while (pos < buf.length) {
    const len = buf.readUInt32BE(pos);
    const type = buf.toString("ascii", pos + 4, pos + 8);
    const data = buf.subarray(pos + 8, pos + 8 + len);
    pos += 12 + len;
    if (type === "IHDR") {
      w = data.readUInt32BE(0);
      h = data.readUInt32BE(4);
      bitDepth = data[8];
      colorType = data[9];
    } else if (type === "IDAT") {
      idats.push(data);
    } else if (type === "IEND") {
      break;
    }
  }

  if (bitDepth !== 8 || (colorType !== 6 && colorType !== 2)) {
    throw new Error(`Unsupported PNG format (bit=${bitDepth}, type=${colorType}) in ${filePath}`);
  }

  const bpp = colorType === 6 ? 4 : 3;
  const raw = zlib.inflateSync(Buffer.concat(idats));
  const stride = w * bpp;
  const prev = new Uint8Array(stride);
  const rgba = new Uint8Array(w * h * 4);

  let rpos = 0;
  for (let y = 0; y < h; y++) {
    const ftype = raw[rpos++];
    const row = new Uint8Array(stride);
    for (let x = 0; x < stride; x++) {
      const val = raw[rpos++];
      const a = x >= bpp ? row[x - bpp] : 0;
      const b = prev[x];
      const c = x >= bpp ? prev[x - bpp] : 0;
      if (ftype === 0) row[x] = val;
      else if (ftype === 1) row[x] = (val + a) & 0xff;
      else if (ftype === 2) row[x] = (val + b) & 0xff;
      else if (ftype === 3) row[x] = (val + ((a + b) >> 1)) & 0xff;
      else if (ftype === 4) row[x] = (val + paeth(a, b, c)) & 0xff;
      else throw new Error(`Unsupported PNG filter ${ftype}`);
    }
    prev.set(row);

    for (let x = 0; x < w; x++) {
      const di = (y * w + x) * 4;
      const si = x * bpp;
      rgba[di + 0] = row[si + 0];
      rgba[di + 1] = row[si + 1];
      rgba[di + 2] = row[si + 2];
      rgba[di + 3] = bpp === 4 ? row[si + 3] : 255;
    }
  }
  return { w, h, rgba };
}

function makeChunk(type, data) {
  const lenBuf = Buffer.alloc(4);
  lenBuf.writeUInt32BE(data.length, 0);
  const typeBuf = Buffer.from(type, "ascii");
  const crcBuf = Buffer.alloc(4);
  crcBuf.writeUInt32BE(crc32(Buffer.concat([typeBuf, data])), 0);
  return Buffer.concat([lenBuf, typeBuf, data, crcBuf]);
}

function encodePngRgba(w, h, rgba) {
  const stride = w * 4;
  const raw = Buffer.alloc((stride + 1) * h);
  for (let y = 0; y < h; y++) {
    const rowStart = y * (stride + 1);
    raw[rowStart] = 0; // filter None
    Buffer.from(rgba.buffer, rgba.byteOffset + y * stride, stride).copy(raw, rowStart + 1);
  }
  const ihdr = Buffer.alloc(13);
  ihdr.writeUInt32BE(w, 0);
  ihdr.writeUInt32BE(h, 4);
  ihdr[8] = 8;
  ihdr[9] = 6; // RGBA
  ihdr[10] = 0;
  ihdr[11] = 0;
  ihdr[12] = 0;

  const compressed = zlib.deflateSync(raw, { level: 6 });
  return Buffer.concat([
    Buffer.from([137, 80, 78, 71, 13, 10, 26, 10]),
    makeChunk("IHDR", ihdr),
    makeChunk("IDAT", compressed),
    makeChunk("IEND", Buffer.alloc(0)),
  ]);
}

// ---------------------------------------------------------------------------
// Showcase Compositor (Pixel-Grid Sanctuary Glow + Strict 4x Nearest-Neighbor)
// ---------------------------------------------------------------------------
const BAYER4 = [
  [-0.4375,  0.0625, -0.3125,  0.1875],
  [ 0.3125, -0.1875,  0.4375, -0.0625],
  [-0.2500,  0.2500, -0.3750,  0.1250],
  [ 0.5000, -0.0000,  0.3750, -0.1250],
];

const clampByte = (v) => (v < 0 ? 0 : v > 255 ? 255 : v | 0);

/**
 * Compute pixel-quantized golden sanctuary glow buffer on native sprite grid
 */
function buildPixelBloom(src) {
  const { w, h, rgba } = src;
  const em = new Float32Array(w * h);
  for (let i = 0; i < w * h; i++) {
    const a = rgba[i * 4 + 3];
    if (a < 128) continue;
    const r = rgba[i * 4 + 0];
    const g = rgba[i * 4 + 1];
    const b = rgba[i * 4 + 2];
    // Highlight warm golden/white radiant pixels + azure aura motes
    const warmLum = (r + g - b * 0.45) / 420.0;
    const isBright = (r + g + b) > 640 ? 0.55 : 0.0;
    const score = Math.max(0, warmLum - 0.55) + isBright;
    em[i] = Math.min(1.0, score);
  }

  // Two-pass separable 1D box/tent bloom on the pixel grid itself (preserves crisp pixel steps!)
  const tmp = new Float32Array(w * h);
  const out = new Float32Array(w * h);
  const rad = 5;
  for (let y = 0; y < h; y++) {
    for (let x = 0; x < w; x++) {
      let sum = 0, wt = 0;
      for (let dx = -rad; dx <= rad; dx++) {
        const nx = x + dx;
        if (nx < 0 || nx >= w) continue;
        const k = rad + 1 - Math.abs(dx);
        sum += em[y * w + nx] * k;
        wt += k;
      }
      tmp[y * w + x] = sum / wt;
    }
  }
  for (let y = 0; y < h; y++) {
    for (let x = 0; x < w; x++) {
      let sum = 0, wt = 0;
      for (let dy = -rad; dy <= rad; dy++) {
        const ny = y + dy;
        if (ny < 0 || ny >= h) continue;
        const k = rad + 1 - Math.abs(dy);
        sum += tmp[ny * w + x] * k;
        wt += k;
      }
      out[y * w + x] = sum / wt;
    }
  }
  return out;
}

function renderSpriteOnGrid(sprite, ox, oy, scale, dstW, dstH, dst) {
  const bloom = buildPixelBloom(sprite);
  const { w, h, rgba } = sprite;
  const cx = w * 0.5;
  const cy = h * 0.46;

  // Render on integer pixel grid (px, py) inside sprite box, expanded by 12px margin for bloom
  const pad = 12;
  for (let py = -pad; py < h + pad; py++) {
    for (let px = -pad; px < w + pad; px++) {
      const gx0 = ox + px * scale;
      const gy0 = oy + py * scale;
      if (gx0 + scale <= 0 || gx0 >= dstW || gy0 + scale <= 0 || gy0 >= dstH) continue;

      const sx = px;
      const sy = py;
      const inSprite = sx >= 0 && sx < w && sy >= 0 && sy < h;
      const sIdx = inSprite ? sy * w + sx : -1;
      const sa = inSprite ? rgba[sIdx * 4 + 3] : 0;

      // Pixel-stepped radial sanctuary halo around the Boss center
      const ddx = (px - cx) / (w * 0.42);
      const ddy = (py - cy) / (h * 0.45);
      const dist2 = ddx * ddx + ddy * ddy;
      const radialHalo = Math.max(0, 1.0 - Math.sqrt(dist2)) ** 1.8 * 0.42;
      const spriteBloom = inSprite ? bloom[sIdx] * 1.15 : 0;
      const dither = BAYER4[py & 3][px & 3] * 0.055;
      const glow = Math.max(0, radialHalo + spriteBloom + dither);

      // Quantize glow slightly onto 6-stop retro bands
      const qGlow = Math.round(glow * 12) / 12;

      for (let dy = 0; dy < scale; dy++) {
        const dyPos = gy0 + dy;
        if (dyPos < 0 || dyPos >= dstH) continue;
        for (let dx = 0; dx < scale; dx++) {
          const dxPos = gx0 + dx;
          if (dxPos < 0 || dxPos >= dstW) continue;
          const di = (dyPos * dstW + dxPos) * 4;

          if (sa >= 128) {
            dst[di + 0] = rgba[sIdx * 4 + 0];
            dst[di + 1] = rgba[sIdx * 4 + 1];
            dst[di + 2] = rgba[sIdx * 4 + 2];
            dst[di + 3] = 255;
          } else if (qGlow > 0.01) {
            const bgR = dst[di + 0];
            const bgG = dst[di + 1];
            const bgB = dst[di + 2];
            // Add warm sacred amber-gold luminescence over midnight backdrop
            dst[di + 0] = clampByte(bgR + qGlow * 170);
            dst[di + 1] = clampByte(bgG + qGlow * 124);
            dst[di + 2] = clampByte(bgB + qGlow * 48);
          }
        }
      }
    }
  }
}

function main() {
  const dir = process.argv[2] || "previews/seraph_boss_pixel";
  const frontPath = `${dir}/seraph_pixel_192.png`;
  const anglePath = `${dir}/seraph_pixel_angle_192.png`;
  const outPath = `${dir}/seraph_pixel_showcase.png`;

  const front = decodePng(frontPath);
  const angle = decodePng(anglePath);
  const scale = 4;
  const gap = 32;
  const margin = 48;
  const panelW = front.w * scale;
  const panelH = front.h * scale;
  const outW = margin * 2 + panelW * 2 + gap;
  const outH = margin * 2 + panelH;

  const out = new Uint8Array(outW * outH * 4);

  // Fill pixel-stepped dark midnight sanctuary backdrop (#0d0a1c -> #1e1638)
  for (let py = 0; py < Math.ceil(outH / scale); py++) {
    const t = (py * scale) / outH;
    const bayer = BAYER4[py & 3];
    for (let px = 0; px < Math.ceil(outW / scale); px++) {
      const tt = Math.min(1, Math.max(0, t + bayer[px & 3] * 0.08));
      const r = clampByte(13 + tt * (30 - 13));
      const g = clampByte(10 + tt * (22 - 10));
      const b = clampByte(28 + tt * (56 - 28));
      for (let dy = 0; dy < scale; dy++) {
        const y = py * scale + dy;
        if (y >= outH) continue;
        for (let dx = 0; dx < scale; dx++) {
          const x = px * scale + dx;
          if (x >= outW) continue;
          const idx = (y * outW + x) * 4;
          out[idx + 0] = r;
          out[idx + 1] = g;
          out[idx + 2] = b;
          out[idx + 3] = 255;
        }
      }
    }
  }

  // Subtle dark gold frame dividers around each panel (at crisp integer pixels)
  const drawBorder = (bx, by, bw, bh) => {
    const col = [68, 52, 92];
    for (let x = bx; x < bx + bw; x++) {
      for (let t = 0; t < scale; t++) {
        const iTop = ((by + t) * outW + x) * 4;
        const iBot = ((by + bh - 1 - t) * outW + x) * 4;
        out[iTop] = col[0]; out[iTop + 1] = col[1]; out[iTop + 2] = col[2];
        out[iBot] = col[0]; out[iBot + 1] = col[1]; out[iBot + 2] = col[2];
      }
    }
    for (let y = by; y < by + bh; y++) {
      for (let t = 0; t < scale; t++) {
        const iL = (y * outW + bx + t) * 4;
        const iR = (y * outW + bx + bw - 1 - t) * 4;
        out[iL] = col[0]; out[iL + 1] = col[1]; out[iL + 2] = col[2];
        out[iR] = col[0]; out[iR + 1] = col[1]; out[iR + 2] = col[2];
      }
    }
  };

  renderSpriteOnGrid(front, margin, margin, scale, outW, outH, out);
  renderSpriteOnGrid(angle, margin + panelW + gap, margin, scale, outW, outH, out);
  drawBorder(margin, margin, panelW, panelH);
  drawBorder(margin + panelW + gap, margin, panelW, panelH);

  fs.writeFileSync(outPath, encodePngRgba(outW, outH, out));
  process.stdout.write(JSON.stringify({ ok: true, out: outPath, size: [outW, outH], scale }) + "\n");
}

main();

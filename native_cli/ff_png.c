#include "ff_platform.h"
#include "ff_png.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>

static void write_be32(uint8_t* dst, uint32_t v) {
    dst[0] = (uint8_t)((v >> 24) & 0xFF);
    dst[1] = (uint8_t)((v >> 16) & 0xFF);
    dst[2] = (uint8_t)((v >> 8) & 0xFF);
    dst[3] = (uint8_t)(v & 0xFF);
}

static uint32_t read_be32(const uint8_t* src) {
    return ((uint32_t)src[0] << 24) | ((uint32_t)src[1] << 16) | ((uint32_t)src[2] << 8) | (uint32_t)src[3];
}

static int write_chunk(FILE* f, const char type[4], const uint8_t* data, uint32_t len) {
    uint8_t hdr[8];
    write_be32(hdr, len);
    memcpy(hdr + 4, type, 4);
    if (fwrite(hdr, 1, 8, f) != 8) return -1;
    if (len > 0 && fwrite(data, 1, len, f) != len) return -1;
    uLong c = crc32(0L, Z_NULL, 0);
    c = crc32(c, (const Bytef*)type, 4);
    if (len > 0) c = crc32(c, (const Bytef*)data, len);
    uint8_t crc_buf[4];
    write_be32(crc_buf, (uint32_t)c);
    if (fwrite(crc_buf, 1, 4, f) != 4) return -1;
    return 0;
}

static int write_png_common(const char* path, const uint8_t* pixels, int w, int h, int bpp, int color_type, int level) {
    if (!path || !pixels || w <= 0 || h <= 0) return -1;
    size_t row_bytes = (size_t)w * (size_t)bpp;
    size_t raw_size = (row_bytes + 1) * (size_t)h;
    uint8_t* raw = (uint8_t*)malloc(raw_size);
    if (!raw) return -1;

    // Filter type 1 (Sub) for compact PNG sizes
    for (int y = 0; y < h; ++y) {
        const uint8_t* src = pixels + (size_t)y * row_bytes;
        uint8_t* dst = raw + (size_t)y * (row_bytes + 1);
        dst[0] = 1;
        for (size_t x = 0; x < row_bytes; ++x) {
            uint8_t left = (x >= (size_t)bpp) ? src[x - (size_t)bpp] : 0;
            dst[1 + x] = (uint8_t)(src[x] - left);
        }
    }

    uLong comp_cap = compressBound((uLong)raw_size);
    uint8_t* comp = (uint8_t*)malloc((size_t)comp_cap);
    if (!comp) { free(raw); return -1; }
    uLong comp_len = comp_cap;
    int zrc = compress2(comp, &comp_len, raw, (uLong)raw_size, level);
    free(raw);
    if (zrc != Z_OK) { free(comp); return -1; }

    FILE* f = ff_open(path, "wb");
    if (!f) { free(comp); return -1; }

    const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    int failed = fwrite(sig, 1, 8, f) != 8;

    uint8_t ihdr[13];
    write_be32(ihdr, (uint32_t)w);
    write_be32(ihdr + 4, (uint32_t)h);
    ihdr[8] = 8; // bit depth
    ihdr[9] = (uint8_t)color_type;
    ihdr[10] = 0; ihdr[11] = 0; ihdr[12] = 0;
    failed |= write_chunk(f, "IHDR", ihdr, 13);
    failed |= write_chunk(f, "IDAT", comp, (uint32_t)comp_len);
    failed |= write_chunk(f, "IEND", NULL, 0);

    failed |= fclose(f) != 0;
    free(comp);
    return failed ? -1 : 0;
}

int ff_write_png_rgba(const char* path, const uint8_t* rgba, int w, int h) {
    return write_png_common(path, rgba, w, h, 4, 6, 6);
}

int ff_write_png_rgba_fast(const char* path, const uint8_t* rgba, int w, int h) {
    return write_png_common(path, rgba, w, h, 4, 6, Z_BEST_SPEED);
}

int ff_write_png_rgb(const char* path, const uint8_t* rgb, int w, int h) {
    return write_png_common(path, rgb, w, h, 3, 2, 6);
}

static uint8_t paeth_pred(uint8_t a, uint8_t b, uint8_t c) {
    int p = (int)a + (int)b - (int)c;
    int pa = abs(p - (int)a);
    int pb = abs(p - (int)b);
    int pc = abs(p - (int)c);
    if (pa <= pb && pa <= pc) return a;
    if (pb <= pc) return b;
    return c;
}

uint8_t* ff_read_png_rgba(const char* path, int* out_w, int* out_h) {
    FILE* f = ff_open(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long fsz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (fsz < 24) { fclose(f); return NULL; }

    uint8_t* buf = (uint8_t*)malloc((size_t)fsz);
    if (fread(buf, 1, (size_t)fsz, f) != (size_t)fsz) { free(buf); fclose(f); return NULL; }
    fclose(f);

    const uint8_t sig[8] = {137, 80, 78, 71, 13, 10, 26, 10};
    if (memcmp(buf, sig, 8) != 0) { free(buf); return NULL; }

    int w = 0, h = 0, bit_depth = 0, ctype = 0;
    uint8_t* idat = NULL;
    size_t idat_len = 0, idat_cap = 0;
    size_t pos = 8;

    while (pos + 12 <= (size_t)fsz) {
        uint32_t clen = read_be32(buf + pos);
        const char* ctype_str = (const char*)(buf + pos + 4);
        const uint8_t* cdata = buf + pos + 8;
        if (pos + 12 + clen > (size_t)fsz) break;

        if (memcmp(ctype_str, "IHDR", 4) == 0 && clen >= 13) {
            w = (int)read_be32(cdata);
            h = (int)read_be32(cdata + 4);
            bit_depth = cdata[8];
            ctype = cdata[9];
        } else if (memcmp(ctype_str, "IDAT", 4) == 0) {
            if (idat_len + clen > idat_cap) {
                idat_cap = (idat_len + clen) * 2 + 4096;
                idat = (uint8_t*)realloc(idat, idat_cap);
            }
            memcpy(idat + idat_len, cdata, clen);
            idat_len += clen;
        } else if (memcmp(ctype_str, "IEND", 4) == 0) {
            break;
        }
        pos += 12 + clen;
    }
    free(buf);

    if (w <= 0 || h <= 0 || bit_depth != 8 || (ctype != 2 && ctype != 6) || !idat) {
        free(idat);
        return NULL;
    }

    int bpp = (ctype == 6) ? 4 : 3;
    size_t stride = (size_t)w * (size_t)bpp;
    size_t raw_size = (stride + 1) * (size_t)h;
    uint8_t* raw = (uint8_t*)malloc(raw_size);
    uLong dest_len = (uLong)raw_size;
    int rc = uncompress(raw, &dest_len, idat, (uLong)idat_len);
    free(idat);
    if (rc != Z_OK) { free(raw); return NULL; }

    uint8_t* recon = (uint8_t*)malloc((size_t)h * stride);
    for (int y = 0; y < h; ++y) {
        uint8_t ftype = raw[(size_t)y * (stride + 1)];
        const uint8_t* src = raw + (size_t)y * (stride + 1) + 1;
        uint8_t* dst = recon + (size_t)y * stride;
        const uint8_t* prev = (y > 0) ? (recon + (size_t)(y - 1) * stride) : NULL;
        for (size_t x = 0; x < stride; ++x) {
            uint8_t a = (x >= (size_t)bpp) ? dst[x - (size_t)bpp] : 0;
            uint8_t b = prev ? prev[x] : 0;
            uint8_t c = (prev && x >= (size_t)bpp) ? prev[x - (size_t)bpp] : 0;
            uint8_t val = src[x];
            if (ftype == 1) val = (uint8_t)(val + a);
            else if (ftype == 2) val = (uint8_t)(val + b);
            else if (ftype == 3) val = (uint8_t)(val + ((int)a + (int)b) / 2);
            else if (ftype == 4) val = (uint8_t)(val + paeth_pred(a, b, c));
            dst[x] = val;
        }
    }
    free(raw);

    uint8_t* rgba = (uint8_t*)malloc((size_t)w * (size_t)h * 4);
    if (bpp == 4) {
        memcpy(rgba, recon, (size_t)w * (size_t)h * 4);
    } else {
        size_t npx = (size_t)w * (size_t)h;
        for (size_t i = 0; i < npx; ++i) {
            rgba[i*4+0] = recon[i*3+0];
            rgba[i*4+1] = recon[i*3+1];
            rgba[i*4+2] = recon[i*3+2];
            rgba[i*4+3] = 255;
        }
    }
    free(recon);
    if (out_w) *out_w = w;
    if (out_h) *out_h = h;
    return rgba;
}

static inline void blend_px(uint8_t* d, uint8_t sr, uint8_t sg, uint8_t sb, uint8_t sa) {
    if (sa == 0) return;
    if (sa == 255 && d[3] == 255) {
        d[0] = sr; d[1] = sg; d[2] = sb; d[3] = 255;
        return;
    }
    float af = (float)sa / 255.0f;
    float df = (float)d[3] / 255.0f;
    float out_a = af + df * (1.0f - af);
    if (out_a < 1e-5f) {
        d[0] = d[1] = d[2] = d[3] = 0;
        return;
    }
    float inv = 1.0f / out_a;
    d[0] = (uint8_t)fminf(255.0f, (sr * af + d[0] * df * (1.0f - af)) * inv);
    d[1] = (uint8_t)fminf(255.0f, (sg * af + d[1] * df * (1.0f - af)) * inv);
    d[2] = (uint8_t)fminf(255.0f, (sb * af + d[2] * df * (1.0f - af)) * inv);
    d[3] = (uint8_t)fminf(255.0f, out_a * 255.0f);
}

void ff_blit_rgba(uint8_t* dst, int dw, int dh, const uint8_t* src, int sw, int sh, int dx, int dy, int alpha_blend) {
    for (int y = 0; y < sh; ++y) {
        int ty = dy + y;
        if (ty < 0 || ty >= dh) continue;
        for (int x = 0; x < sw; ++x) {
            int tx = dx + x;
            if (tx < 0 || tx >= dw) continue;
            const uint8_t* sp = src + ((size_t)y * (size_t)sw + (size_t)x) * 4;
            uint8_t* dp = dst + ((size_t)ty * (size_t)dw + (size_t)tx) * 4;
            if (alpha_blend) {
                blend_px(dp, sp[0], sp[1], sp[2], sp[3]);
            } else {
                dp[0] = sp[0]; dp[1] = sp[1]; dp[2] = sp[2]; dp[3] = sp[3];
            }
        }
    }
}

uint8_t* ff_resize_rgba_bilinear(const uint8_t* src, int sw, int sh, int dw, int dh) {
    uint8_t* out = (uint8_t*)calloc((size_t)dw * (size_t)dh * 4, 1);
    for (int y = 0; y < dh; ++y) {
        float gy = ((float)y + 0.5f) * ((float)sh / (float)dh) - 0.5f;
        int y0 = (int)floorf(gy);
        int y1 = y0 + 1;
        float fy = gy - (float)y0;
        if (y0 < 0) { y0 = 0; fy = 0.0f; }
        if (y1 >= sh) y1 = sh - 1;
        for (int x = 0; x < dw; ++x) {
            float gx = ((float)x + 0.5f) * ((float)sw / (float)dw) - 0.5f;
            int x0 = (int)floorf(gx);
            int x1 = x0 + 1;
            float fx = gx - (float)x0;
            if (x0 < 0) { x0 = 0; fx = 0.0f; }
            if (x1 >= sw) x1 = sw - 1;

            const uint8_t* p00 = src + ((size_t)y0 * (size_t)sw + (size_t)x0) * 4;
            const uint8_t* p10 = src + ((size_t)y0 * (size_t)sw + (size_t)x1) * 4;
            const uint8_t* p01 = src + ((size_t)y1 * (size_t)sw + (size_t)x0) * 4;
            const uint8_t* p11 = src + ((size_t)y1 * (size_t)sw + (size_t)x1) * 4;
            float w00 = (1.0f - fx) * (1.0f - fy);
            float w10 = fx * (1.0f - fy);
            float w01 = (1.0f - fx) * fy;
            float w11 = fx * fy;

            float a00 = (float)p00[3] * w00, a10 = (float)p10[3] * w10;
            float a01 = (float)p01[3] * w01, a11 = (float)p11[3] * w11;
            float sa = a00 + a10 + a01 + a11;
            uint8_t* dp = out + ((size_t)y * (size_t)dw + (size_t)x) * 4;
            if (sa > 1e-4f) {
                dp[0] = (uint8_t)fminf(255.0f, (p00[0]*a00 + p10[0]*a10 + p01[0]*a01 + p11[0]*a11) / sa);
                dp[1] = (uint8_t)fminf(255.0f, (p00[1]*a00 + p10[1]*a10 + p01[1]*a01 + p11[1]*a11) / sa);
                dp[2] = (uint8_t)fminf(255.0f, (p00[2]*a00 + p10[2]*a10 + p01[2]*a01 + p11[2]*a11) / sa);
                dp[3] = (uint8_t)fminf(255.0f, sa);
            }
        }
    }
    return out;
}

uint8_t* ff_resize_rgba_nearest(const uint8_t* src, int sw, int sh, int dw, int dh) {
    uint8_t* out = (uint8_t*)malloc((size_t)dw * (size_t)dh * 4);
    for (int y = 0; y < dh; ++y) {
        int sy = (y * sh) / dh;
        if (sy >= sh) sy = sh - 1;
        for (int x = 0; x < dw; ++x) {
            int sx = (x * sw) / dw;
            if (sx >= sw) sx = sw - 1;
            memcpy(out + ((size_t)y * (size_t)dw + (size_t)x) * 4,
                   src + ((size_t)sy * (size_t)sw + (size_t)sx) * 4, 4);
        }
    }
    return out;
}

void ff_fill_rect(uint8_t* img, int w, int h, int x0, int y0, int x1, int y1, const uint8_t rgba[4], int blend) {
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            uint8_t* dp = img + ((size_t)y * (size_t)w + (size_t)x) * 4;
            if (blend) blend_px(dp, rgba[0], rgba[1], rgba[2], rgba[3]);
            else memcpy(dp, rgba, 4);
        }
    }
}

void ff_stroke_rect(uint8_t* img, int w, int h, int x0, int y0, int x1, int y1, int thick, const uint8_t rgba[4]) {
    ff_fill_rect(img, w, h, x0, y0, x1, y0 + thick, rgba, 1);
    ff_fill_rect(img, w, h, x0, y1 - thick, x1, y1, rgba, 1);
    ff_fill_rect(img, w, h, x0, y0, x0 + thick, y1, rgba, 1);
    ff_fill_rect(img, w, h, x1 - thick, y0, x1, y1, rgba, 1);
}

void ff_draw_line(uint8_t* img, int w, int h, float x0, float y0, float x1, float y1, const uint8_t rgba[4]) {
    float dx = x1 - x0, dy = y1 - y0;
    int steps = (int)ceilf(fmaxf(fabsf(dx), fabsf(dy))) + 1;
    for (int i = 0; i <= steps; ++i) {
        float t = (float)i / (float)(steps > 0 ? steps : 1);
        int px = (int)roundf(x0 + dx * t);
        int py = (int)roundf(y0 + dy * t);
        if (px >= 0 && px < w && py >= 0 && py < h) {
            blend_px(img + ((size_t)py * (size_t)w + (size_t)px) * 4, rgba[0], rgba[1], rgba[2], rgba[3]);
        }
    }
}

void ff_fill_convex_poly(uint8_t* img, int w, int h, const float* xs, const float* ys, int n,
                         const uint8_t fill[4], const uint8_t edge[4]) {
    float miny = 1e9f, maxy = -1e9f;
    for (int i = 0; i < n; ++i) {
        if (ys[i] < miny) miny = ys[i];
        if (ys[i] > maxy) maxy = ys[i];
    }
    int y0 = (int)floorf(miny);
    int y1 = (int)ceilf(maxy);
    if (y0 < 0) y0 = 0;
    if (y1 >= h) y1 = h - 1;
    for (int y = y0; y <= y1; ++y) {
        float cy = (float)y + 0.5f;
        float xints[16];
        int ni = 0;
        for (int i = 0; i < n; ++i) {
            int j = (i + 1) % n;
            float yi = ys[i], yj = ys[j];
            if ((yi <= cy && yj > cy) || (yj <= cy && yi > cy)) {
                float t = (cy - yi) / (yj - yi);
                if (ni < 16) xints[ni++] = xs[i] + t * (xs[j] - xs[i]);
            }
        }
        if (ni >= 2) {
            float xmin = xints[0], xmax = xints[0];
            for (int k = 1; k < ni; ++k) {
                if (xints[k] < xmin) xmin = xints[k];
                if (xints[k] > xmax) xmax = xints[k];
            }
            int ix0 = (int)ceilf(xmin - 0.5f);
            int ix1 = (int)floorf(xmax + 0.5f);
            if (ix0 < 0) ix0 = 0;
            if (ix1 >= w) ix1 = w - 1;
            for (int x = ix0; x <= ix1; ++x) {
                blend_px(img + ((size_t)y * (size_t)w + (size_t)x) * 4, fill[0], fill[1], fill[2], fill[3]);
            }
        }
    }
    if (edge) {
        for (int i = 0; i < n; ++i) {
            int j = (i + 1) % n;
            ff_draw_line(img, w, h, xs[i], ys[i], xs[j], ys[j], edge);
        }
    }
}

// Compact 5x7 ASCII glyph bitmap font (ASCII 32..126)
static void get_glyph_5x7(char c, uint8_t rows[7]) {
    memset(rows, 0, 7);
    switch (c) {
        case ' ': break;
        case '!': { uint8_t r[7]={0x04,0x04,0x04,0x04,0x04,0x00,0x04}; memcpy(rows,r,7); break; }
        case '%': { uint8_t r[7]={0x19,0x1A,0x04,0x04,0x0B,0x13,0x00}; memcpy(rows,r,7); break; }
        case '&': { uint8_t r[7]={0x0C,0x12,0x14,0x08,0x15,0x12,0x0D}; memcpy(rows,r,7); break; }
        case '(': { uint8_t r[7]={0x02,0x04,0x08,0x08,0x08,0x04,0x02}; memcpy(rows,r,7); break; }
        case ')': { uint8_t r[7]={0x08,0x04,0x02,0x02,0x02,0x04,0x08}; memcpy(rows,r,7); break; }
        case '+': { uint8_t r[7]={0x00,0x04,0x04,0x1F,0x04,0x04,0x00}; memcpy(rows,r,7); break; }
        case ',': { uint8_t r[7]={0x00,0x00,0x00,0x00,0x04,0x04,0x08}; memcpy(rows,r,7); break; }
        case '-': { uint8_t r[7]={0x00,0x00,0x00,0x1F,0x00,0x00,0x00}; memcpy(rows,r,7); break; }
        case '.': { uint8_t r[7]={0x00,0x00,0x00,0x00,0x00,0x00,0x04}; memcpy(rows,r,7); break; }
        case '/': { uint8_t r[7]={0x01,0x02,0x04,0x04,0x08,0x10,0x00}; memcpy(rows,r,7); break; }
        case ':': { uint8_t r[7]={0x00,0x04,0x00,0x00,0x00,0x04,0x00}; memcpy(rows,r,7); break; }
        case '=': { uint8_t r[7]={0x00,0x00,0x1F,0x00,0x1F,0x00,0x00}; memcpy(rows,r,7); break; }
        case '[': { uint8_t r[7]={0x0E,0x08,0x08,0x08,0x08,0x08,0x0E}; memcpy(rows,r,7); break; }
        case ']': { uint8_t r[7]={0x0E,0x02,0x02,0x02,0x02,0x02,0x0E}; memcpy(rows,r,7); break; }
        case '_': { uint8_t r[7]={0x00,0x00,0x00,0x00,0x00,0x00,0x1F}; memcpy(rows,r,7); break; }
        case '|': { uint8_t r[7]={0x04,0x04,0x04,0x04,0x04,0x04,0x04}; memcpy(rows,r,7); break; }
        case '0': { uint8_t r[7]={0x0E,0x11,0x13,0x15,0x19,0x11,0x0E}; memcpy(rows,r,7); break; }
        case '1': { uint8_t r[7]={0x04,0x0C,0x04,0x04,0x04,0x04,0x0E}; memcpy(rows,r,7); break; }
        case '2': { uint8_t r[7]={0x0E,0x11,0x01,0x06,0x08,0x10,0x1F}; memcpy(rows,r,7); break; }
        case '3': { uint8_t r[7]={0x1E,0x01,0x01,0x0E,0x01,0x01,0x1E}; memcpy(rows,r,7); break; }
        case '4': { uint8_t r[7]={0x02,0x06,0x0A,0x12,0x1F,0x02,0x02}; memcpy(rows,r,7); break; }
        case '5': { uint8_t r[7]={0x1F,0x10,0x1E,0x01,0x01,0x11,0x0E}; memcpy(rows,r,7); break; }
        case '6': { uint8_t r[7]={0x06,0x08,0x10,0x1E,0x11,0x11,0x0E}; memcpy(rows,r,7); break; }
        case '7': { uint8_t r[7]={0x1F,0x01,0x02,0x04,0x08,0x08,0x08}; memcpy(rows,r,7); break; }
        case '8': { uint8_t r[7]={0x0E,0x11,0x11,0x0E,0x11,0x11,0x0E}; memcpy(rows,r,7); break; }
        case '9': { uint8_t r[7]={0x0E,0x11,0x11,0x0F,0x01,0x02,0x0C}; memcpy(rows,r,7); break; }
        case 'A': case 'a': { uint8_t r[7]={0x0E,0x11,0x11,0x1F,0x11,0x11,0x11}; memcpy(rows,r,7); break; }
        case 'B': case 'b': { uint8_t r[7]={0x1E,0x11,0x11,0x1E,0x11,0x11,0x1E}; memcpy(rows,r,7); break; }
        case 'C': case 'c': { uint8_t r[7]={0x0E,0x11,0x10,0x10,0x10,0x11,0x0E}; memcpy(rows,r,7); break; }
        case 'D': case 'd': { uint8_t r[7]={0x1C,0x12,0x11,0x11,0x11,0x12,0x1C}; memcpy(rows,r,7); break; }
        case 'E': case 'e': { uint8_t r[7]={0x1F,0x10,0x10,0x1E,0x10,0x10,0x1F}; memcpy(rows,r,7); break; }
        case 'F': case 'f': { uint8_t r[7]={0x1F,0x10,0x10,0x1E,0x10,0x10,0x10}; memcpy(rows,r,7); break; }
        case 'G': case 'g': { uint8_t r[7]={0x0E,0x11,0x10,0x17,0x11,0x11,0x0F}; memcpy(rows,r,7); break; }
        case 'H': case 'h': { uint8_t r[7]={0x11,0x11,0x11,0x1F,0x11,0x11,0x11}; memcpy(rows,r,7); break; }
        case 'I': case 'i': { uint8_t r[7]={0x0E,0x04,0x04,0x04,0x04,0x04,0x0E}; memcpy(rows,r,7); break; }
        case 'J': case 'j': { uint8_t r[7]={0x07,0x02,0x02,0x02,0x12,0x12,0x0C}; memcpy(rows,r,7); break; }
        case 'K': case 'k': { uint8_t r[7]={0x11,0x12,0x14,0x18,0x14,0x12,0x11}; memcpy(rows,r,7); break; }
        case 'L': case 'l': { uint8_t r[7]={0x10,0x10,0x10,0x10,0x10,0x10,0x1F}; memcpy(rows,r,7); break; }
        case 'M': case 'm': { uint8_t r[7]={0x11,0x1B,0x15,0x15,0x11,0x11,0x11}; memcpy(rows,r,7); break; }
        case 'N': case 'n': { uint8_t r[7]={0x11,0x19,0x15,0x13,0x11,0x11,0x11}; memcpy(rows,r,7); break; }
        case 'O': case 'o': { uint8_t r[7]={0x0E,0x11,0x11,0x11,0x11,0x11,0x0E}; memcpy(rows,r,7); break; }
        case 'P': case 'p': { uint8_t r[7]={0x1E,0x11,0x11,0x1E,0x10,0x10,0x10}; memcpy(rows,r,7); break; }
        case 'Q': case 'q': { uint8_t r[7]={0x0E,0x11,0x11,0x11,0x15,0x12,0x0D}; memcpy(rows,r,7); break; }
        case 'R': case 'r': { uint8_t r[7]={0x1E,0x11,0x11,0x1E,0x14,0x12,0x11}; memcpy(rows,r,7); break; }
        case 'S': case 's': { uint8_t r[7]={0x0E,0x11,0x10,0x0E,0x01,0x11,0x0E}; memcpy(rows,r,7); break; }
        case 'T': case 't': { uint8_t r[7]={0x1F,0x04,0x04,0x04,0x04,0x04,0x04}; memcpy(rows,r,7); break; }
        case 'U': case 'u': { uint8_t r[7]={0x11,0x11,0x11,0x11,0x11,0x11,0x0E}; memcpy(rows,r,7); break; }
        case 'V': case 'v': { uint8_t r[7]={0x11,0x11,0x11,0x11,0x0A,0x0A,0x04}; memcpy(rows,r,7); break; }
        case 'W': case 'w': { uint8_t r[7]={0x11,0x11,0x11,0x15,0x15,0x1B,0x11}; memcpy(rows,r,7); break; }
        case 'X': case 'x': { uint8_t r[7]={0x11,0x11,0x0A,0x04,0x0A,0x11,0x11}; memcpy(rows,r,7); break; }
        case 'Y': case 'y': { uint8_t r[7]={0x11,0x11,0x0A,0x04,0x04,0x04,0x04}; memcpy(rows,r,7); break; }
        case 'Z': case 'z': { uint8_t r[7]={0x1F,0x01,0x02,0x04,0x08,0x10,0x1F}; memcpy(rows,r,7); break; }
        default: break;
    }
}

void ff_draw_text(uint8_t* img, int w, int h, int x, int y, const char* text, const uint8_t rgba[4], int scale) {
    if (!text) return;
    if (scale < 1) scale = 1;
    int cx = x;
    for (const char* p = text; *p; ++p) {
        uint8_t rows[7];
        get_glyph_5x7(*p, rows);
        for (int r = 0; r < 7; ++r) {
            for (int c = 0; c < 5; ++c) {
                if (rows[r] & (1 << (4 - c))) {
                    ff_fill_rect(img, w, h, cx + c * scale, y + r * scale,
                                 cx + (c + 1) * scale, y + (r + 1) * scale, rgba, 1);
                }
            }
        }
        cx += 6 * scale;
    }
}

void ff_draw_label(uint8_t* img, int w, int h, int x, int y, const char* text, const uint8_t fg[4], const uint8_t bg[4]) {
    if (!text) return;
    int len = (int)strlen(text);
    int tw = len * 6 * 1 + 6;
    ff_fill_rect(img, w, h, x - 3, y - 2, x + tw, y + 9, bg, 1);
    ff_draw_text(img, w, h, x, y, text, fg, 1);
}

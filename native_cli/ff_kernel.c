#include "ff_parallel.h"
#include "ff_accel.h"
#include <float.h>
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

// Opcodes
enum {
    OP_PUSH_MIRROR_X    = 1,
    OP_PUSH_TRANSFORM   = 2,
    OP_PUSH_EULER       = 3,
    OP_PUSH_EAVE_LIFT   = 4,
    OP_POP_P            = 5,
    OP_PUSH_SCALE       = 6,

    OP_SPHERE           = 10,
    OP_ELLIPSOID        = 11,
    OP_ROUND_BOX        = 12,
    OP_CAPSULE          = 13,
    OP_TAPERED_CAPSULE  = 14,
    OP_CONE             = 15,
    OP_OCTAHEDRON       = 16,
    OP_TORUS            = 17,
    OP_HEX_PRISM        = 18,
    OP_BLADE            = 19,
    OP_CAPE_SHEET       = 20,
    OP_AXE_HEAD         = 21,
    OP_ROOF             = 22,
    OP_MEMBRANE_TRI     = 23,

    OP_DISPLACE_FBM     = 30,
    OP_SHELL            = 31,

    OP_UNION            = 40,
    OP_SMIN             = 41,
    OP_SUB              = 42,
    OP_SSUB             = 43,
    OP_INTERSECT        = 44
};

// Material IDs (1..24)
enum {
    MAT_DARK_STEEL   = 1,
    MAT_TRIM_GOLD    = 2,
    MAT_CRIMSON_CAPE = 3,
    MAT_LEATHER      = 4,
    MAT_GLOW_EMBER   = 5,
    MAT_OBSIDIAN     = 6,
    MAT_CRYSTAL_CYAN = 7,
    MAT_MAGMA_CRUST  = 8,
    MAT_MAGMA_GLOW   = 9,
    MAT_FROST_STONE  = 10,
    MAT_FROST_ICE    = 11,
    MAT_VOID_SHELL   = 12,
    MAT_VOID_VIOLET  = 13,
    MAT_JADE_STONE   = 14,
    MAT_JADE_GLOW    = 15,
    MAT_BLOOD_IRON   = 16,
    MAT_BLOOD_GLOW   = 17,
    MAT_STONE_WALL   = 18,
    MAT_STONE_PLINTH = 19,
    MAT_SLATE_ROOF   = 20,
    MAT_HEARTH_GLOW  = 21,
    MAT_ANVIL_IRON   = 22,
    MAT_WOOD_CHAR    = 23,
    MAT_ARCANE_GOLD  = 24,
    MAT_IVORY_MARBLE = 25,
    MAT_BONE         = 26,
    MAT_SLIME_OOZE   = 27,
    MAT_WARM_BRICK   = 28,
    MAT_TILE_ROOF    = 29,
    MAT_AWNING_BLUE  = 30,
    MAT_AWNING_RED   = 31
};

typedef struct {
    float x, y, z;
} vec3;

static inline vec3 v3(float x, float y, float z) { vec3 v = {x, y, z}; return v; }
static inline vec3 v_add(vec3 a, vec3 b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline vec3 v_sub(vec3 a, vec3 b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline vec3 v_mul(vec3 a, float s) { return v3(a.x * s, a.y * s, a.z * s); }
static inline float v_dot(vec3 a, vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline float v_len(vec3 a) { return sqrtf(v_dot(a, a)); }
static inline vec3 v_norm(vec3 a) {
    float l = v_len(a);
    return l > 1e-6f ? v_mul(a, 1.0f / l) : v3(0.0f, 1.0f, 0.0f);
}
static inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
static inline float maxf(float a, float b) { return a > b ? a : b; }
static inline float minf(float a, float b) { return a < b ? a : b; }

static inline vec3 rot_xyz_inv(vec3 q, float rx, float ry, float rz) {
    // Inverse Euler Z -> Y -> X rotation to map world delta into local frame
    if (rz != 0.0f) {
        float c = cosf(-rz), s = sinf(-rz);
        float nx = q.x * c - q.y * s;
        float ny = q.x * s + q.y * c;
        q.x = nx; q.y = ny;
    }
    if (ry != 0.0f) {
        float c = cosf(-ry), s = sinf(-ry);
        float nx = q.x * c + q.z * s;
        float nz = -q.x * s + q.z * c;
        q.x = nx; q.z = nz;
    }
    if (rx != 0.0f) {
        float c = cosf(-rx), s = sinf(-rx);
        float ny = q.y * c - q.z * s;
        float nz = q.y * s + q.z * c;
        q.y = ny; q.z = nz;
    }
    return q;
}

// Fast 3D hash value noise & FBM
static inline float hash3_int(int32_t ix, int32_t iy, int32_t iz) {
    int32_t n = (ix * 15731 + iy * 789221 + iz * 1376312589) & 0x7fffffff;
    n = (n << 13) ^ n;
    int32_t m = (n * (n * n * 15731 + 789221) + 1376312589) & 0x7fffffff;
    return 1.0f - (float)m / 1073741824.0f;
}

static inline float value_noise3(vec3 p) {
    float fx = floorf(p.x), fy = floorf(p.y), fz = floorf(p.z);
    int32_t ix = (int32_t)fx, iy = (int32_t)fy, iz = (int32_t)fz;
    float tx = p.x - fx, ty = p.y - fy, tz = p.z - fz;
    float ux = tx * tx * (3.0f - 2.0f * tx);
    float uy = ty * ty * (3.0f - 2.0f * ty);
    float uz = tz * tz * (3.0f - 2.0f * tz);

    float c000 = hash3_int(ix, iy, iz);
    float c100 = hash3_int(ix + 1, iy, iz);
    float c010 = hash3_int(ix, iy + 1, iz);
    float c110 = hash3_int(ix + 1, iy + 1, iz);
    float c001 = hash3_int(ix, iy, iz + 1);
    float c101 = hash3_int(ix + 1, iy, iz + 1);
    float c011 = hash3_int(ix, iy + 1, iz + 1);
    float c111 = hash3_int(ix + 1, iy + 1, iz + 1);

    float x00 = c000 + (c100 - c000) * ux;
    float x10 = c010 + (c110 - c010) * ux;
    float x01 = c001 + (c101 - c001) * ux;
    float x11 = c011 + (c111 - c011) * ux;
    float y0 = x00 + (x10 - x00) * uy;
    float y1 = x01 + (x11 - x01) * uy;
    return y0 + (y1 - y0) * uz;
}

static inline float fbm3(vec3 p, int octaves) {
    float val = 0.0f, amp = 0.5f, freq = 1.0f;
    for (int i = 0; i < octaves; ++i) {
        val += amp * value_noise3(v_mul(p, freq));
        freq *= 2.03f;
        amp *= 0.5f;
    }
    return val;
}

// --- SDF Primitives ---
static inline float sd_sphere(vec3 p, vec3 c, float r) {
    return v_len(v_sub(p, c)) - r;
}

static inline float sd_ellipsoid(vec3 p, vec3 c, vec3 r) {
    vec3 q = v_sub(p, c);
    vec3 qr = v3(q.x / r.x, q.y / r.y, q.z / r.z);
    vec3 qr2 = v3(q.x / (r.x * r.x), q.y / (r.y * r.y), q.z / (r.z * r.z));
    float k0 = v_len(qr);
    float k1 = v_len(qr2);
    return k1 > 1e-6f ? k0 * (k0 - 1.0f) / k1 : -minf(r.x, minf(r.y, r.z));
}

static inline float sd_round_box(vec3 p, vec3 c, vec3 b, float rad) {
    vec3 q = v3(fabsf(p.x - c.x) - (b.x - rad),
                fabsf(p.y - c.y) - (b.y - rad),
                fabsf(p.z - c.z) - (b.z - rad));
    vec3 o = v3(maxf(q.x, 0.0f), maxf(q.y, 0.0f), maxf(q.z, 0.0f));
    float inside = minf(maxf(q.x, maxf(q.y, q.z)), 0.0f);
    return v_len(o) + inside - rad;
}

static inline float sd_capsule(vec3 p, vec3 a, vec3 b, float r) {
    vec3 pa = v_sub(p, a);
    vec3 ba = v_sub(b, a);
    float denom = v_dot(ba, ba);
    float h = denom > 1e-8f ? clampf(v_dot(pa, ba) / denom, 0.0f, 1.0f) : 0.0f;
    return v_len(v_sub(pa, v_mul(ba, h))) - r;
}

static inline float sd_tapered_capsule(vec3 p, vec3 a, vec3 b, float ra, float rb) {
    vec3 pa = v_sub(p, a);
    vec3 ba = v_sub(b, a);
    float denom = v_dot(ba, ba);
    float h = denom > 1e-8f ? clampf(v_dot(pa, ba) / denom, 0.0f, 1.0f) : 0.0f;
    float r = ra + (rb - ra) * h;
    return v_len(v_sub(pa, v_mul(ba, h))) - r;
}

static inline float sd_cone(vec3 p, vec3 base, float h, float r1, float r2) {
    vec3 q = v_sub(p, base);
    float pxz = sqrtf(q.x * q.x + q.z * q.z);
    float half_h = 0.5f * h;
    float py = q.y - half_h;
    float k1x = r2, k1y = half_h;
    float k2x = r2 - r1, k2y = 2.0f * half_h;
    float ca_x = pxz - minf(pxz, py < 0.0f ? r1 : r2);
    float ca_y = fabsf(py) - half_h;
    float k2_dot = k2x * k2x + k2y * k2y;
    float t = clampf(((k1x - pxz) * k2x + (k1y - py) * k2y) / maxf(k2_dot, 1e-6f), 0.0f, 1.0f);
    float cb_x = pxz - k1x + k2x * t;
    float cb_y = py - k1y + k2y * t;
    float s = (cb_x < 0.0f && ca_y < 0.0f) ? -1.0f : 1.0f;
    return s * sqrtf(minf(ca_x * ca_x + ca_y * ca_y, cb_x * cb_x + cb_y * cb_y));
}

static inline float sd_octahedron(vec3 p, vec3 c, float s) {
    vec3 q = v3(fabsf(p.x - c.x), fabsf(p.y - c.y), fabsf(p.z - c.z));
    return (q.x + q.y + q.z - s) * 0.57735027f;
}

static inline float sd_torus(vec3 p, vec3 c, float maj_r, float min_r) {
    vec3 q = v_sub(p, c);
    float xz = sqrtf(q.x * q.x + q.z * q.z) - maj_r;
    return sqrtf(xz * xz + q.y * q.y) - min_r;
}

static inline float sd_hex_prism(vec3 p, vec3 c, float r, float hh) {
    float px = fabsf(p.x - c.x);
    float py = fabsf(p.y - c.y);
    float pz = fabsf(p.z - c.z);
    const float kx = -0.8660254f, ky = 0.5f, kz = 0.57735027f;
    float dot_k = minf(kx * px + ky * pz, 0.0f);
    px -= 2.0f * dot_k * kx;
    pz -= 2.0f * dot_k * ky;
    px -= clampf(px, -kz * r, kz * r);
    pz -= r;
    float d_xz = sqrtf(px * px + pz * pz) * (pz >= 0.0f ? 1.0f : -1.0f);
    float d_y = py - hh;
    return minf(maxf(d_xz, d_y), 0.0f) + sqrtf(maxf(d_xz, 0.0f) * maxf(d_xz, 0.0f) + maxf(d_y, 0.0f) * maxf(d_y, 0.0f));
}

static inline float sd_blade(vec3 p, vec3 orig, float z0, float z1, float bw, float tip_taper, float thick) {
    vec3 q = v_sub(p, orig);
    float len = maxf(z1 - z0, 1e-4f);
    float t = clampf((q.z - z0) / len, 0.0f, 1.0f);
    float w = bw * (1.0f - tip_taper * powf(t, 2.2f));
    float dx = fabsf(q.x) - w;
    // Diamond bevel thickness toward edge
    float edge_u = clampf(fabsf(q.x) / maxf(w, 1e-4f), 0.0f, 1.0f);
    float th = thick * (1.0f - 0.55f * edge_u) * (1.0f - 0.3f * t);
    float dy = fabsf(q.y) - th;
    float dz = maxf(z0 - q.z, q.z - z1);
    vec3 o = v3(maxf(dx, 0.0f), maxf(dy, 0.0f), maxf(dz, 0.0f));
    return minf(maxf(dx, maxf(dy, dz)), 0.0f) + v_len(o) - 0.005f;
}

static inline float sd_cape_sheet(vec3 p, vec3 anchor, float drop_len, float top_hw, float bot_hw, float z_curve_amp, float wave_amp, float wave_phase) {
    vec3 q = v_sub(p, anchor);
    float drop = clampf(-q.y, 0.0f, drop_len);
    float u = drop / maxf(drop_len, 1e-4f);
    float hw = top_hw + (bot_hw - top_hw) * u;
    float xn = clampf(q.x / maxf(hw, 0.05f), -1.0f, 1.0f);
    float z_wrap = 0.055f * (1.0f - xn * xn) * (0.40f + 0.60f * u);
    float pleat = 0.018f * (0.30f + 0.70f * u) * sinf(q.x * 16.0f + u * 2.2f);
    float zc = -0.17f - z_curve_amp * powf(drop, 1.15f) - wave_amp * sinf(drop * 4.5f - wave_phase) * drop - z_wrap + pleat;
    float dx = fabsf(q.x) - hw;
    float eff_drop = drop_len - 0.025f * sinf(xn * 6.2831853f) * sinf(xn * 3.1415926f);
    float dy = maxf(q.y - 0.04f, -eff_drop - q.y);
    float dz = fabsf(q.z - zc) - 0.024f;
    vec3 o = v3(maxf(dx, 0.0f), maxf(dy, 0.0f), maxf(dz, 0.0f));
    return minf(maxf(dx, maxf(dy, dz)), 0.0f) + v_len(o) - 0.010f;
}

static inline float sd_axe_head(vec3 p, vec3 orig, float r_out, float r_in, float half_th, float ang_span) {
    vec3 q = v_sub(p, orig);
    float rx = sqrtf(q.x * q.x + q.z * q.z);
    float ang = atan2f(fabsf(q.z), q.x); // symmetric along +X
    float d_rad = maxf(rx - r_out, r_in - rx);
    float d_ang = (ang - ang_span) * rx;
    // Bevel toward outer cutting edge
    float edge_u = clampf((rx - r_in) / maxf(r_out - r_in, 1e-4f), 0.0f, 1.0f);
    float th = half_th * (1.0f - 0.72f * edge_u);
    float d_y = fabsf(q.y) - th;
    float d_2d = maxf(d_rad, d_ang);
    vec3 o = v3(maxf(d_2d, 0.0f), maxf(d_y, 0.0f), 0.0f);
    return minf(maxf(d_2d, d_y), 0.0f) + v_len(o) - 0.004f;
}

static inline vec3 v_cross(vec3 a, vec3 b) {
    return v3(a.y*b.z-a.z*b.y,a.z*b.x-a.x*b.z,a.x*b.y-a.y*b.x);
}

static inline float segment_dist_sq(vec3 p, vec3 e) {
    vec3 q=v_sub(p,v_mul(e,clampf(v_dot(p,e)/v_dot(e,e),0,1)));
    return v_dot(q,q);
}

// The sheet is the triangle dilated by a sphere of radius half_thickness.
static inline float sd_membrane_tri(vec3 p, const float* a) {
    vec3 va=v3(a[0],a[1],a[2]), vb=v3(a[3],a[4],a[5]), vc=v3(a[6],a[7],a[8]);
    vec3 ab=v_sub(vb,va), bc=v_sub(vc,vb), ca=v_sub(va,vc);
    vec3 pa=v_sub(p,va), pb=v_sub(p,vb), pc=v_sub(p,vc);
    vec3 n=v_cross(ab,v_sub(vc,va));
    float d2;
    if (v_dot(v_cross(ab,pa),n)>=0 && v_dot(v_cross(bc,pb),n)>=0 && v_dot(v_cross(ca,pc),n)>=0) {
        float h=v_dot(pa,n);
        d2=h*h/v_dot(n,n);
    } else {
        d2=minf(segment_dist_sq(pa,ab),minf(segment_dist_sq(pb,bc),segment_dist_sq(pc,ca)));
    }
    return sqrtf(d2)-a[9];
}

typedef struct {
    float d;
    int32_t m;
} SDVal;

static float eval_sdf(vec3 world_p, const FFOp* ops, int32_t n_ops, int32_t* out_mat) {
    vec3 pstack[16];
    pstack[0] = world_p;
    int sp = 0;

    SDVal vstack[32];
    int vp = 0;

    for (int i = 0; i < n_ops; ++i) {
        const FFOp* op = &ops[i];
        vec3 cp = pstack[sp];
        switch (op->opcode) {
            case OP_PUSH_MIRROR_X: {
                if (sp < 15) {
                    vec3 q = v3(fabsf(cp.x - op->p[0]), cp.y - op->p[1], cp.z - op->p[2]);
                    pstack[++sp] = q;
                }
                break;
            }
            case OP_PUSH_TRANSFORM: {
                if (sp < 15) {
                    vec3 rel = v_sub(cp, v3(op->p[0], op->p[1], op->p[2]));
                    vec3 q = v3(
                        rel.x * op->p[3] + rel.y * op->p[4] + rel.z * op->p[5],
                        rel.x * op->p[6] + rel.y * op->p[7] + rel.z * op->p[8],
                        rel.x * op->p[9] + rel.y * op->p[10] + rel.z * op->p[11]
                    );
                    pstack[++sp] = q;
                }
                break;
            }
            case OP_PUSH_EULER: {
                if (sp < 15) {
                    vec3 rel = v_sub(cp, v3(op->p[0], op->p[1], op->p[2]));
                    pstack[++sp] = rot_xyz_inv(rel, op->p[3], op->p[4], op->p[5]);
                }
                break;
            }
            case OP_PUSH_EAVE_LIFT: {
                if (sp < 15) {
                    vec3 q = v_sub(cp, v3(op->p[0], op->p[1], op->p[2]));
                    float lift = op->p[4] * maxf(fabsf(q.x) - op->p[3], 0.0f) + op->p[5] * maxf(fabsf(q.z) - op->p[3], 0.0f);
                    q.y -= lift;
                    pstack[++sp] = q;
                }
                break;
            }
            case OP_PUSH_SCALE:
                if (sp<15) pstack[++sp]=v_mul(cp,1.0f/op->p[0]);
                break;
            case OP_POP_P: {
                if (op->p[0]>0 && vp>0) vstack[vp-1].d*=op->p[0];
                if (sp > 0) sp--;
                break;
            }
            case OP_ROOF: {
                // Rectangular frustum. Top width or depth may vanish to make a ridge.
                const float* a=op->p;
                vec3 q=v_sub(cp,v3(a[0],a[1],a[2]));
                float h=0.5f*a[4], sx=(a[3]-a[6])/(2*a[4]), sz=(a[5]-a[7])/(2*a[4]);
                float dx=(fabsf(q.x)-a[3]*0.5f+(q.y+h)*sx)/sqrtf(1+sx*sx);
                float dz=(fabsf(q.z)-a[5]*0.5f+(q.y+h)*sz)/sqrtf(1+sz*sz);
                vstack[vp++]=(SDVal){maxf(fabsf(q.y)-h,maxf(dx,dz)),op->mat_id};
                break;
            }
            case OP_MEMBRANE_TRI:
                vstack[vp++] = (SDVal){sd_membrane_tri(cp,op->p),op->mat_id};
                break;
            case OP_SPHERE:
                vstack[vp++] = (SDVal){sd_sphere(cp, v3(op->p[0], op->p[1], op->p[2]), op->p[3]), op->mat_id};
                break;
            case OP_ELLIPSOID:
                vstack[vp++] = (SDVal){sd_ellipsoid(cp, v3(op->p[0], op->p[1], op->p[2]), v3(op->p[3], op->p[4], op->p[5])), op->mat_id};
                break;
            case OP_ROUND_BOX:
                vstack[vp++] = (SDVal){sd_round_box(cp, v3(op->p[0], op->p[1], op->p[2]), v3(op->p[3], op->p[4], op->p[5]), op->p[6]), op->mat_id};
                break;
            case OP_CAPSULE:
                vstack[vp++] = (SDVal){sd_capsule(cp, v3(op->p[0], op->p[1], op->p[2]), v3(op->p[3], op->p[4], op->p[5]), op->p[6]), op->mat_id};
                break;
            case OP_TAPERED_CAPSULE:
                vstack[vp++] = (SDVal){sd_tapered_capsule(cp, v3(op->p[0], op->p[1], op->p[2]), v3(op->p[3], op->p[4], op->p[5]), op->p[6], op->p[7]), op->mat_id};
                break;
            case OP_CONE:
                vstack[vp++] = (SDVal){sd_cone(cp, v3(op->p[0], op->p[1], op->p[2]), op->p[3], op->p[4], op->p[5]), op->mat_id};
                break;
            case OP_OCTAHEDRON:
                vstack[vp++] = (SDVal){sd_octahedron(cp, v3(op->p[0], op->p[1], op->p[2]), op->p[3]), op->mat_id};
                break;
            case OP_TORUS:
                vstack[vp++] = (SDVal){sd_torus(cp, v3(op->p[0], op->p[1], op->p[2]), op->p[3], op->p[4]), op->mat_id};
                break;
            case OP_HEX_PRISM:
                vstack[vp++] = (SDVal){sd_hex_prism(cp, v3(op->p[0], op->p[1], op->p[2]), op->p[3], op->p[4]), op->mat_id};
                break;
            case OP_BLADE:
                vstack[vp++] = (SDVal){sd_blade(cp, v3(op->p[0], op->p[1], op->p[2]), op->p[3], op->p[4], op->p[5], op->p[6], op->p[7]), op->mat_id};
                break;
            case OP_CAPE_SHEET:
                vstack[vp++] = (SDVal){sd_cape_sheet(cp, v3(op->p[0], op->p[1], op->p[2]), op->p[3], op->p[4], op->p[5], op->p[6], op->p[7], op->p[8]), op->mat_id};
                break;
            case OP_AXE_HEAD:
                vstack[vp++] = (SDVal){sd_axe_head(cp, v3(op->p[0], op->p[1], op->p[2]), op->p[3], op->p[4], op->p[5], op->p[6]), op->mat_id};
                break;
            case OP_DISPLACE_FBM:
                if (vp > 0) {
                    int oct = (int)op->p[2];
                    if (oct < 1) oct = 1;
                    if (oct > 4) oct = 4;
                    vstack[vp - 1].d += fbm3(v_mul(cp, op->p[0]), oct) * op->p[1];
                }
                break;
            case OP_SHELL:
                if (vp > 0) {
                    vstack[vp - 1].d = fabsf(vstack[vp - 1].d) - op->p[0];
                }
                break;
            case OP_UNION:
                if (vp >= 2) {
                    SDVal b = vstack[--vp];
                    SDVal a = vstack[vp - 1];
                    vstack[vp - 1] = (a.d <= b.d) ? a : b;
                }
                break;
            case OP_SMIN:
                if (vp >= 2) {
                    SDVal b = vstack[--vp];
                    SDVal a = vstack[vp - 1];
                    float k = maxf(op->p[0], 1e-5f);
                    float h = maxf(k - fabsf(a.d - b.d), 0.0f) / k;
                    float d = minf(a.d, b.d) - h * h * k * 0.25f;
                    vstack[vp - 1] = (SDVal){d, (a.d <= b.d) ? a.m : b.m};
                }
                break;
            case OP_SUB:
                if (vp >= 2) {
                    SDVal b = vstack[--vp];
                    SDVal a = vstack[vp - 1];
                    vstack[vp - 1] = (SDVal){maxf(a.d, -b.d), a.m};
                }
                break;
            case OP_SSUB:
                if (vp >= 2) {
                    SDVal b = vstack[--vp];
                    SDVal a = vstack[vp - 1];
                    float k = maxf(op->p[0], 1e-5f);
                    float h = clampf(0.5f - 0.5f * (a.d + b.d) / k, 0.0f, 1.0f);
                    float d = a.d * (1.0f - h) + (-b.d) * h + k * h * (1.0f - h);
                    vstack[vp - 1] = (SDVal){d, a.m};
                }
                break;
            case OP_INTERSECT:
                if (vp >= 2) {
                    SDVal b = vstack[--vp];
                    SDVal a = vstack[vp - 1];
                    vstack[vp - 1] = (a.d >= b.d) ? a : b;
                }
                break;
            default:
                break;
        }
    }

    if (vp <= 0) {
        if (out_mat) *out_mat = 0;
        return 1e5f;
    }
    if (out_mat) *out_mat = vstack[0].m;
    return vstack[0].d;
}

// This view is immutable and shared by all workers for the duration of one
// render/evaluation. No state or geometry survives a pose change.
typedef struct {
    const FFOp* ops;
    int count;
    FFDistanceNode* tree;
} DistanceField;

static DistanceField prepare_field(const FFOp* ops, int count, int use_tree) {
    DistanceField field={ops,count,NULL};
    if (use_tree) field.tree=ff_distance_tree(ops,count,&field.ops);
    return field;
}

static inline float lower_bound(const FFDistanceNode* node, vec3 p) {
    float x=(fabsf(p.x-node->center[0])-node->half[0])*node->inv_growth[0];
    float y=(fabsf(p.y-node->center[1])-node->half[1])*node->inv_growth[1];
    float z=(fabsf(p.z-node->center[2])-node->half[2])*node->inv_growth[2];
    return maxf(x,maxf(y,z));
}

static float query_sdf(vec3 p, const DistanceField* f, int32_t* out_mat) {
    const FFDistanceNode* tree=f->tree;
    if (!tree) return eval_sdf(p,f->ops,f->count,out_mat);

    // Balanced splits and the plan's input size bound limit depth to 16.
    struct { int child; float lower; } todo[18];
    int top=0, index=0, best_at=INT32_MAX;
    int32_t winner=0;
    float best=FLT_MAX, limit=FLT_MAX;
    for (;;) {
        const FFDistanceNode* node=tree+index;
        if (!node->count) {
            int a=index+1,b=node->first;
            float da=lower_bound(tree+a,p), db=lower_bound(tree+b,p);
            if (da>db) {
                int s=a; a=b; b=s;
                float d=da; da=db; db=d;
            }
            if (db<=limit) {
                todo[top].child=b;
                todo[top++].lower=db;
            }
            if (da<=limit) { index=a; continue; }
        } else {
            int32_t mat;
            float d=eval_sdf(p,f->ops+node->first,node->count,&mat);
            // Spatial traversal order must not change material ownership at
            // exact ties (including the high bits identifying authored parts).
            if (d<best || (d==best && node->first<best_at)) {
                best=d;
                best_at=node->first;
                winner=mat;
                // Inside a box the bound cannot rank negative distances.
                limit=maxf(0,d);
            }
        }
        while (top && todo[top-1].lower>limit) --top;
        if (!top) break;
        index=todo[--top].child;
    }
    if (out_mat) *out_mat=winner;
    return best;
}

typedef struct {
    float d;
    int32_t m;
    vec3 lp;
} SDValLocal;

static float eval_sdf_local(vec3 world_p, const FFOp* ops, int32_t n_ops, int32_t* out_mat, vec3* out_local_p) {
    vec3 pstack[16];
    pstack[0] = world_p;
    int sp = 0;

    SDValLocal vstack[32];
    int vp = 0;

    for (int i = 0; i < n_ops; ++i) {
        const FFOp* op = &ops[i];
        vec3 cp = pstack[sp];
        switch (op->opcode) {
            case OP_PUSH_MIRROR_X: {
                if (sp < 15) {
                    vec3 q = v3(fabsf(cp.x - op->p[0]), cp.y - op->p[1], cp.z - op->p[2]);
                    pstack[++sp] = q;
                }
                break;
            }
            case OP_PUSH_TRANSFORM: {
                if (sp < 15) {
                    vec3 rel = v_sub(cp, v3(op->p[0], op->p[1], op->p[2]));
                    vec3 q = v3(
                        rel.x * op->p[3] + rel.y * op->p[4] + rel.z * op->p[5],
                        rel.x * op->p[6] + rel.y * op->p[7] + rel.z * op->p[8],
                        rel.x * op->p[9] + rel.y * op->p[10] + rel.z * op->p[11]
                    );
                    pstack[++sp] = q;
                }
                break;
            }
            case OP_PUSH_EULER: {
                if (sp < 15) {
                    vec3 rel = v_sub(cp, v3(op->p[0], op->p[1], op->p[2]));
                    pstack[++sp] = rot_xyz_inv(rel, op->p[3], op->p[4], op->p[5]);
                }
                break;
            }
            case OP_PUSH_EAVE_LIFT: {
                if (sp < 15) {
                    vec3 q = v_sub(cp, v3(op->p[0], op->p[1], op->p[2]));
                    float lift = op->p[4] * maxf(fabsf(q.x) - op->p[3], 0.0f) + op->p[5] * maxf(fabsf(q.z) - op->p[3], 0.0f);
                    q.y -= lift;
                    pstack[++sp] = q;
                }
                break;
            }
            case OP_PUSH_SCALE:
                if (sp < 15) pstack[++sp] = v_mul(cp, 1.0f / op->p[0]);
                break;
            case OP_POP_P: {
                if (op->p[0] > 0 && vp > 0) vstack[vp - 1].d *= op->p[0];
                if (sp > 0) sp--;
                break;
            }
            case OP_ROOF: {
                const float* a = op->p;
                vec3 q = v_sub(cp, v3(a[0], a[1], a[2]));
                float h = 0.5f * a[4], sx = (a[3] - a[6]) / (2 * a[4]), sz = (a[5] - a[7]) / (2 * a[4]);
                float dx = (fabsf(q.x) - a[3] * 0.5f + (q.y + h) * sx) / sqrtf(1 + sx * sx);
                float dz = (fabsf(q.z) - a[5] * 0.5f + (q.y + h) * sz) / sqrtf(1 + sz * sz);
                vstack[vp++] = (SDValLocal){maxf(fabsf(q.y) - h, maxf(dx, dz)), op->mat_id, cp};
                break;
            }
            case OP_MEMBRANE_TRI:
                vstack[vp++] = (SDValLocal){sd_membrane_tri(cp, op->p), op->mat_id, cp};
                break;
            case OP_SPHERE:
                vstack[vp++] = (SDValLocal){sd_sphere(cp, v3(op->p[0], op->p[1], op->p[2]), op->p[3]), op->mat_id, cp};
                break;
            case OP_ELLIPSOID:
                vstack[vp++] = (SDValLocal){sd_ellipsoid(cp, v3(op->p[0], op->p[1], op->p[2]), v3(op->p[3], op->p[4], op->p[5])), op->mat_id, cp};
                break;
            case OP_ROUND_BOX:
                vstack[vp++] = (SDValLocal){sd_round_box(cp, v3(op->p[0], op->p[1], op->p[2]), v3(op->p[3], op->p[4], op->p[5]), op->p[6]), op->mat_id, cp};
                break;
            case OP_CAPSULE:
                vstack[vp++] = (SDValLocal){sd_capsule(cp, v3(op->p[0], op->p[1], op->p[2]), v3(op->p[3], op->p[4], op->p[5]), op->p[6]), op->mat_id, cp};
                break;
            case OP_TAPERED_CAPSULE:
                vstack[vp++] = (SDValLocal){sd_tapered_capsule(cp, v3(op->p[0], op->p[1], op->p[2]), v3(op->p[3], op->p[4], op->p[5]), op->p[6], op->p[7]), op->mat_id, cp};
                break;
            case OP_CONE:
                vstack[vp++] = (SDValLocal){sd_cone(cp, v3(op->p[0], op->p[1], op->p[2]), op->p[3], op->p[4], op->p[5]), op->mat_id, cp};
                break;
            case OP_OCTAHEDRON:
                vstack[vp++] = (SDValLocal){sd_octahedron(cp, v3(op->p[0], op->p[1], op->p[2]), op->p[3]), op->mat_id, cp};
                break;
            case OP_TORUS:
                vstack[vp++] = (SDValLocal){sd_torus(cp, v3(op->p[0], op->p[1], op->p[2]), op->p[3], op->p[4]), op->mat_id, cp};
                break;
            case OP_HEX_PRISM:
                vstack[vp++] = (SDValLocal){sd_hex_prism(cp, v3(op->p[0], op->p[1], op->p[2]), op->p[3], op->p[4]), op->mat_id, cp};
                break;
            case OP_BLADE:
                vstack[vp++] = (SDValLocal){sd_blade(cp, v3(op->p[0], op->p[1], op->p[2]), op->p[3], op->p[4], op->p[5], op->p[6], op->p[7]), op->mat_id, cp};
                break;
            case OP_CAPE_SHEET:
                vstack[vp++] = (SDValLocal){sd_cape_sheet(cp, v3(op->p[0], op->p[1], op->p[2]), op->p[3], op->p[4], op->p[5], op->p[6], op->p[7], op->p[8]), op->mat_id, cp};
                break;
            case OP_AXE_HEAD:
                vstack[vp++] = (SDValLocal){sd_axe_head(cp, v3(op->p[0], op->p[1], op->p[2]), op->p[3], op->p[4], op->p[5], op->p[6]), op->mat_id, cp};
                break;
            case OP_DISPLACE_FBM:
                if (vp > 0) {
                    int oct = (int)op->p[2];
                    if (oct < 1) oct = 1;
                    if (oct > 4) oct = 4;
                    vstack[vp - 1].d += fbm3(v_mul(cp, op->p[0]), oct) * op->p[1];
                }
                break;
            case OP_SHELL:
                if (vp > 0) {
                    vstack[vp - 1].d = fabsf(vstack[vp - 1].d) - op->p[0];
                }
                break;
            case OP_UNION:
                if (vp >= 2) {
                    SDValLocal b = vstack[--vp];
                    SDValLocal a = vstack[vp - 1];
                    vstack[vp - 1] = (a.d <= b.d) ? a : b;
                }
                break;
            case OP_SMIN:
                if (vp >= 2) {
                    SDValLocal b = vstack[--vp];
                    SDValLocal a = vstack[vp - 1];
                    float k = maxf(op->p[0], 1e-5f);
                    float h = maxf(k - fabsf(a.d - b.d), 0.0f) / k;
                    float d = minf(a.d, b.d) - h * h * k * 0.25f;
                    vstack[vp - 1] = (SDValLocal){d, (a.d <= b.d) ? a.m : b.m, (a.d <= b.d) ? a.lp : b.lp};
                }
                break;
            case OP_SUB:
                if (vp >= 2) {
                    SDValLocal b = vstack[--vp];
                    SDValLocal a = vstack[vp - 1];
                    vstack[vp - 1] = (SDValLocal){maxf(a.d, -b.d), a.m, a.lp};
                }
                break;
            case OP_SSUB:
                if (vp >= 2) {
                    SDValLocal b = vstack[--vp];
                    SDValLocal a = vstack[vp - 1];
                    float k = maxf(op->p[0], 1e-5f);
                    float h = clampf(0.5f - 0.5f * (a.d + b.d) / k, 0.0f, 1.0f);
                    float d = a.d * (1.0f - h) + (-b.d) * h + k * h * (1.0f - h);
                    vstack[vp - 1] = (SDValLocal){d, a.m, a.lp};
                }
                break;
            case OP_INTERSECT:
                if (vp >= 2) {
                    SDValLocal b = vstack[--vp];
                    SDValLocal a = vstack[vp - 1];
                    vstack[vp - 1] = (a.d >= b.d) ? a : b;
                }
                break;
            default:
                break;
        }
    }

    if (vp <= 0) {
        if (out_mat) *out_mat = 0;
        if (out_local_p) *out_local_p = world_p;
        return 1e5f;
    }
    if (out_mat) *out_mat = vstack[0].m;
    if (out_local_p) *out_local_p = vstack[0].lp;
    return vstack[0].d;
}

static float query_sdf_local(vec3 p, const DistanceField* f, int32_t* out_mat, vec3* out_local_p) {
    const FFDistanceNode* tree = f->tree;
    if (!tree) return eval_sdf_local(p, f->ops, f->count, out_mat, out_local_p);

    struct { int child; float lower; } todo[18];
    int top = 0, index = 0, best_at = INT32_MAX;
    int32_t winner = 0;
    vec3 best_lp = p;
    float best = FLT_MAX, limit = FLT_MAX;
    for (;;) {
        const FFDistanceNode* node = tree + index;
        if (!node->count) {
            int a = index + 1, b = node->first;
            float da = lower_bound(tree + a, p), db = lower_bound(tree + b, p);
            if (da > db) {
                int s = a; a = b; b = s;
                float d = da; da = db; db = d;
            }
            if (db <= limit) {
                todo[top].child = b;
                todo[top++].lower = db;
            }
            if (da <= limit) { index = a; continue; }
        } else {
            int32_t mat;
            vec3 lp;
            float d = eval_sdf_local(p, f->ops + node->first, node->count, &mat, &lp);
            if (d < best || (d == best && node->first < best_at)) {
                best = d;
                best_at = node->first;
                winner = mat;
                best_lp = lp;
                limit = maxf(0, d);
            }
        }
        while (top && todo[top - 1].lower > limit) --top;
        if (!top) break;
        index = todo[--top].child;
    }
    if (out_mat) *out_mat = winner;
    if (out_local_p) *out_local_p = best_lp;
    return best;
}

static FFCustomMat g_custom_mats[64];
static int32_t g_num_custom_mats = 0;
static uint8_t g_custom_pal[64][3];
static int32_t g_num_custom_pal = 0;
static float g_hit_flash = 0.0f;
static float g_dissolve = 0.0f;
static FFGpuRenderFn g_gpu_fn = NULL;
#ifdef _WIN32
// Avoid driver startup and shader compilation for ordinary CLI calls.
static int g_gpu_enabled = -1;
#else
static int g_gpu_enabled = 1;
#endif
static int g_gpu_used = 0;

int ff_gpu_used(void) { return g_gpu_used; }

void ff_register_gpu_renderer(FFGpuRenderFn fn) {
    g_gpu_fn = fn;
}

void ff_set_gpu_enabled(int enabled) {
    g_gpu_enabled = enabled ? 1 : 0;
}

int ff_gpu_requested(void) {
    if (!g_gpu_enabled) return 0;
    const char* g = getenv("FF_GPU");
    if (g && strcmp(g, "0") == 0) return 0;
    if (g && strcmp(g, "1") == 0) return 1;
    if (g_gpu_enabled < 0) return 0;
    const char* ac = getenv("FF_ACCEL");
    if (ac && ac[0]) return 0;
    return 1;
}

int ff_gpu_is_active(void) { return g_gpu_fn && ff_gpu_requested(); }

static FFVolumetricAura g_vol_aura;

void ff_set_volumetric_aura(const FFVolumetricAura* aura) {
    if (aura) g_vol_aura = *aura;
    else memset(&g_vol_aura, 0, sizeof(g_vol_aura));
}

void ff_set_render_fx(float hit_flash, float dissolve) {
    g_hit_flash = hit_flash;
    g_dissolve = dissolve;
}

void ff_reset_custom_materials(void) {
    g_num_custom_mats = 0;
}

int32_t ff_register_custom_material(const FFCustomMat* m) {
    if (!m || g_num_custom_mats >= 64) return MAT_DARK_STEEL;
    int32_t idx = g_num_custom_mats++;
    g_custom_mats[idx] = *m;
    return 64 + idx;
}

void ff_reset_custom_palette(void) {
    g_num_custom_pal = 0;
}

void ff_add_custom_palette_rgb(uint8_t r, uint8_t g, uint8_t b) {
    if (g_num_custom_pal >= 64) return;
    for (int32_t i = 0; i < g_num_custom_pal; ++i) {
        if (g_custom_pal[i][0] == r && g_custom_pal[i][1] == g && g_custom_pal[i][2] == b) return;
    }
    int32_t idx = g_num_custom_pal++;
    g_custom_pal[idx][0] = r;
    g_custom_pal[idx][1] = g;
    g_custom_pal[idx][2] = b;
}

typedef struct {
    vec3 base;
    float metallic;
    float roughness;
    float specular_gain;
    vec3 emissive;
    vec3 rim;
    vec3 bump_n;
    float cavity;
    float ridge;
    int shading_mode;
    float hair_luster;
} MatProp;

// Staggered overlapping scales. Color-only relief keeps the detailed coating
// out of the SDF raymarch; geometry is added only where silhouette matters.
static inline float scale_relief(float u, float v) {
    float row=floorf(v);
    u+=0.5f*(row-2.0f*floorf(row*0.5f));
    float x=fabsf(u-floorf(u)-0.5f)*2.0f, y=v-row;
    float e=y-(0.76f-0.46f*x*x);
    float groove=1.0f-clampf(fabsf(e)*12.0f,0,1);
    float edge=1.0f-clampf(fabsf(e-0.135f)*8.0f,0,1);
    return 1.0f-0.43f*groove+0.18f*edge;
}

static inline vec3 relief_bump_normal(vec3 n, vec3 grad, float strength) {
    float gdotn = v_dot(grad, n);
    vec3 gt = v_sub(grad, v_mul(n, gdotn));
    return v_norm(v_sub(n, v_mul(gt, strength)));
}

static inline void eval_cloth_relief(vec3 p, vec3 n, float sc, float amp, float str, MatProp* out) {
    float a = clampf(amp, 0.0f, 1.8f);
    float f1 = sc * 2.85f;
    float f2 = sc * 1.75f;
    float sw_arg = p.y * f1 * 0.34f + p.z * f1 * 0.24f;
    float sw = sinf(sw_arg) * 0.90f;
    float sw_c = cosf(sw_arg) * 0.90f;
    float p1 = (p.x * 1.18f + p.z * 0.76f) * f1 + sw;
    float dp1_dx = 1.18f * f1;
    float dp1_dy = sw_c * (f1 * 0.34f);
    float dp1_dz = 0.76f * f1 + sw_c * (f1 * 0.24f);
    float s1 = sinf(p1), c1 = cosf(p1);
    float dh1_dp1 = c1 + 0.52f * cosf(2.0f * p1 - 0.45f);
    float sx = (p.x >= 0.0f) ? 1.0f : -1.0f;
    float p2 = (p.y * 1.08f + fabsf(p.x) * 0.52f - p.z * 0.42f) * f2 + 0.55f * s1;
    float c2 = cosf(p2);
    float dp2_dx = 0.52f * sx * f2 + 0.55f * c1 * dp1_dx;
    float dp2_dy = 1.08f * f2 + 0.55f * c1 * dp1_dy;
    float dp2_dz = -0.42f * f2 + 0.55f * c1 * dp1_dz;
    float h = 0.68f * (s1 + 0.26f * sinf(2.0f * p1 - 0.45f)) + 0.32f * sinf(p2);
    float inv_f = 1.0f / maxf(f1, 1.0f);
    vec3 grad = v3(
        (0.68f * dh1_dp1 * dp1_dx + 0.32f * c2 * dp2_dx) * inv_f,
        (0.68f * dh1_dp1 * dp1_dy + 0.32f * c2 * dp2_dy) * inv_f,
        (0.68f * dh1_dp1 * dp1_dz + 0.32f * c2 * dp2_dz) * inv_f
    );
    out->bump_n = relief_bump_normal(n, grad, str * a);
    out->cavity = clampf(1.0f - clampf(-h * 0.68f, 0.0f, 1.0f) * 0.44f * a, 0.42f, 1.0f);
    out->ridge = clampf((h - 0.18f) * 0.55f * a, 0.0f, 0.42f);
}

static inline float chiseled_stone_h(vec3 p, float sc) {
    float n1 = value_noise3(v_mul(p, sc * 0.95f));
    float n2 = value_noise3(v_mul(p, sc * 2.15f));
    float strata = sinf(p.y * sc * 2.4f + n1 * 2.6f);
    float ridge1 = 1.0f - 2.0f * fabsf(n1);
    float cut = 1.0f - 2.0f * fabsf(n2);
    return 0.50f * ridge1 + 0.32f * cut + 0.18f * strata;
}

static inline void eval_stone_relief(vec3 p, vec3 n, float sc, float amp, float str, MatProp* out) {
    float a = clampf(amp, 0.0f, 1.8f);
    float e = 0.032f / maxf(sc * 0.25f, 0.6f);
    float h0 = chiseled_stone_h(p, sc);
    float hx = chiseled_stone_h(v_add(p, v3(e, 0.0f, 0.0f)), sc) - h0;
    float hy = chiseled_stone_h(v_add(p, v3(0.0f, e, 0.0f)), sc) - h0;
    float hz = chiseled_stone_h(v_add(p, v3(0.0f, 0.0f, e)), sc) - h0;
    float inv_es = 1.65f / maxf(e * sc, 0.04f);
    vec3 grad = v3(hx * inv_es, hy * inv_es, hz * inv_es);
    out->bump_n = relief_bump_normal(n, grad, str * a);
    out->cavity = clampf(1.0f - clampf(-h0 * 0.85f + 0.12f, 0.0f, 1.0f) * 0.56f * a, 0.30f, 1.0f);
    out->ridge = clampf((h0 - 0.14f) * 0.78f * a, 0.0f, 0.58f);
}

static inline void eval_hammered_relief(vec3 p, vec3 n, float sc, float amp, float str, float curv, MatProp* out) {
    float a = clampf(amp, 0.0f, 1.8f);
    float f1 = sc * 3.4f;
    float sx = sinf(p.x * f1), cx = cosf(p.x * f1);
    float sy = sinf(p.y * f1), cy = cosf(p.y * f1);
    float sz = sinf(p.z * f1), cz = cosf(p.z * f1);
    float h1 = sx * sy * sz;
    vec3 g1 = v3(cx * sy * sz, sx * cy * sz, sx * sy * cz);
    float f2 = f1 * 1.618f;
    float qx = (p.x * 0.80f - p.z * 0.60f) * f2;
    float qy = (p.y * 0.86f + p.x * 0.50f) * f2;
    float qz = (p.z * 0.80f + p.x * 0.60f) * f2;
    float sx2 = sinf(qx), cx2 = cosf(qx);
    float sy2 = sinf(qy), cy2 = cosf(qy);
    float sz2 = sinf(qz), cz2 = cosf(qz);
    float h2 = sx2 * sy2 * sz2;
    float g2x = cx2 * sy2 * sz2 * 0.80f + sx2 * cy2 * sz2 * 0.50f + sx2 * sy2 * cz2 * 0.60f;
    float g2y = sx2 * cy2 * sz2 * 0.86f;
    float g2z = -cx2 * sy2 * sz2 * 0.60f + sx2 * sy2 * cz2 * 0.80f;
    float h = 0.65f * h1 + 0.35f * h2;
    vec3 grad = v3(0.65f * g1.x + 0.35f * g2x, 0.65f * g1.y + 0.35f * g2y, 0.65f * g1.z + 0.35f * g2z);
    out->bump_n = relief_bump_normal(n, grad, str * a);
    out->cavity = clampf(1.0f - clampf(-h * 0.85f, 0.0f, 1.0f) * 0.32f * a, 0.65f, 1.0f);
    out->ridge = clampf((h * 0.35f + clampf(curv * 1.4f, 0.0f, 0.5f)) * a, 0.0f, 0.48f);
}

static void eval_mat(vec3 p, vec3 n, int32_t mid, float curv, MatProp* out) {
    vec3 base = v3(0.5f, 0.5f, 0.5f), em = v3(0, 0, 0), rim = v3(0.7f, 0.8f, 1.0f);
    float met = 0.1f, rgh = 0.6f;
    out->specular_gain = 1.0f;
    out->bump_n = n;
    out->cavity = 1.0f;
    out->ridge = 0.0f;
    out->shading_mode = 0;
    out->hair_luster = 0.0f;

    if (mid >= 64 && mid < 64 + g_num_custom_mats) {
        const FFCustomMat* cm = &g_custom_mats[mid - 64];
        base = v3(cm->base[0], cm->base[1], cm->base[2]);
        met = cm->metallic;
        rgh = cm->roughness;
        out->specular_gain = cm->specular_gain;
        em = v3(cm->emissive[0], cm->emissive[1], cm->emissive[2]);
        rim = v3(cm->rim[0], cm->rim[1], cm->rim[2]);
        float sc = cm->pattern_scale > 1e-3f ? cm->pattern_scale : 4.5f;
        float amp = cm->pattern_amp > 0.0f ? cm->pattern_amp : 1.0f;
        switch (cm->pattern) {
            case 1: { // metal_edge
                float cb = clampf(curv * 1.5f, 0.0f, 0.35f) * 0.45f * amp;
                float ng = value_noise3(v_mul(p, sc * 3.0f)) * 0.04f * amp;
                base.x = clampf(base.x + cb + ng, 0.0f, 1.0f);
                base.y = clampf(base.y + cb + ng, 0.0f, 1.0f);
                base.z = clampf(base.z + cb + ng, 0.0f, 1.0f);
                eval_hammered_relief(p, n, sc, amp, 0.28f, curv, out);
                break;
            }
            case 2: { // fabric_wave
                float w = sinf(p.y * sc * 5.0f + p.x * sc * 2.5f) * 0.048f * amp;
                base.x = clampf(base.x + w, 0.0f, 1.0f);
                base.y = clampf(base.y + w * 0.7f, 0.0f, 1.0f);
                base.z = clampf(base.z + w * 0.7f, 0.0f, 1.0f);
                eval_cloth_relief(p, n, sc, amp, 0.48f, out);
                break;
            }
            case 3: { // crack_glow
                float vein = fabsf(fbm3(v_mul(p, sc), 3));
                float crack = clampf(1.0f - vein / 0.14f, 0.0f, 1.0f);
                crack = crack * crack * amp;
                float cr = clampf(cm->crack_col[0], 0.0f, 1.0f);
                float cg = clampf(cm->crack_col[1], 0.0f, 1.0f);
                float cb = clampf(cm->crack_col[2], 0.0f, 1.0f);
                base.x = base.x * (1.0f - crack * 0.85f) + cr * crack * 0.85f;
                base.y = base.y * (1.0f - crack * 0.85f) + cg * crack * 0.85f;
                base.z = base.z * (1.0f - crack * 0.85f) + cb * crack * 0.85f;
                em.x += cm->crack_col[0] * crack * 1.4f;
                em.y += cm->crack_col[1] * crack * 1.4f;
                em.z += cm->crack_col[2] * crack * 1.4f;
                break;
            }
            case 4: { // marble_vein
                float vein = fabsf(fbm3(v_mul(p, sc), 2));
                float mv = clampf(1.0f - vein / 0.14f, 0.0f, 1.0f) * 0.12f * amp;
                base.x = clampf(base.x - mv * 0.8f, 0.0f, 1.0f);
                base.y = clampf(base.y - mv * 0.9f, 0.0f, 1.0f);
                base.z = clampf(base.z - mv * 1.1f, 0.0f, 1.0f);
                break;
            }
            case 5: { // stone_grain
                float g = (fbm3(v_mul(p, sc), 2) * 0.055f + clampf(n.y, 0.0f, 1.0f) * 0.06f) * amp;
                base.x = clampf(base.x + g, 0.0f, 1.0f);
                base.y = clampf(base.y + g, 0.0f, 1.0f);
                base.z = clampf(base.z + g, 0.0f, 1.0f);
                eval_stone_relief(p, n, sc, amp, 0.85f, out);
                break;
            }
            case 6: { // crystal_band
                float band = 0.72f + 0.48f * amp * (0.5f + 0.5f * sinf(p.y * sc * 2.0f + p.x * sc * 1.3f));
                em = v_mul(em, band);
                break;
            }
            case 7: { // slime_sheen
                float sheen = (0.5f + 0.5f * sinf(p.y * sc * 2.5f + p.x * sc * 1.3f)) * amp;
                em.x += base.x * 0.14f * sheen;
                em.y += base.y * 0.14f * sheen;
                em.z += base.z * 0.14f * sheen;
                break;
            }
            case 8: { // reptile_scale
                vec3 w=v3(n.x*n.x,n.y*n.y,n.z*n.z);
                w=v3(w.x*w.x,w.y*w.y,w.z*w.z);
                float wsum=w.x+w.y+w.z+1e-8f;
                float gain=(w.x*scale_relief(p.y*sc,p.z*sc*0.82f)+
                            w.y*scale_relief(p.x*sc,p.z*sc*0.82f)+
                            w.z*scale_relief(p.x*sc,p.y*sc*0.82f))/wsum;
                float grain=value_noise3(v_mul(p,sc*3.5f)) * 0.10f;
                float a_sc=clampf(amp,0.0f,1.5f);
                base=v_mul(base,1.0f+a_sc*(gain-1.0f+grain));
                float se = 0.018f / maxf(sc * 0.25f, 0.5f);
                float gx = (w.x*scale_relief((p.y+se)*sc,p.z*sc*0.82f)+
                            w.y*scale_relief((p.x+se)*sc,p.z*sc*0.82f)+
                            w.z*scale_relief((p.x+se)*sc,p.y*sc*0.82f))/wsum - gain;
                float gy = (w.x*scale_relief(p.y*sc,(p.z+se)*sc*0.82f)+
                            w.y*scale_relief(p.x*sc,(p.z+se)*sc*0.82f)+
                            w.z*scale_relief(p.x*sc,(p.y+se)*sc*0.82f))/wsum - gain;
                out->bump_n = relief_bump_normal(n, v3(gx * 4.0f, gy * 4.0f, (gx - gy) * 2.0f), 0.35f * a_sc);
                out->cavity = clampf(1.0f - clampf(1.0f - gain, 0.0f, 0.6f) * 0.85f * a_sc, 0.45f, 1.0f);
                out->ridge = clampf((gain - 1.0f) * 1.4f * a_sc, 0.0f, 0.38f);
                break;
            }
            case 9: { // cloth_drape
                eval_cloth_relief(p, n, sc, amp, 0.62f, out);
                float fm = (out->ridge - (1.0f - out->cavity) * 0.45f) * 0.14f;
                base.x = clampf(base.x + fm, 0.0f, 1.0f);
                base.y = clampf(base.y + fm * 0.85f, 0.0f, 1.0f);
                base.z = clampf(base.z + fm * 0.75f, 0.0f, 1.0f);
                break;
            }
            case 10: { // chiseled_stone
                eval_stone_relief(p, n, sc, amp, 1.05f, out);
                float sm = (out->ridge * 0.16f - (1.0f - out->cavity) * 0.12f) + clampf(n.y, 0.0f, 1.0f) * 0.05f * amp;
                base.x = clampf(base.x + sm, 0.0f, 1.0f);
                base.y = clampf(base.y + sm, 0.0f, 1.0f);
                base.z = clampf(base.z + sm, 0.0f, 1.0f);
                break;
            }
            case 11: { // hammered_metal
                eval_hammered_relief(p, n, sc, amp, 0.42f, curv, out);
                float cb = clampf(curv * 1.5f, 0.0f, 0.35f) * 0.42f * amp + out->ridge * 0.08f;
                base.x = clampf(base.x + cb, 0.0f, 1.0f);
                base.y = clampf(base.y + cb, 0.0f, 1.0f);
                base.z = clampf(base.z + cb, 0.0f, 1.0f);
                break;
            }
            case 12: { // anime_skin / chibi_skin
                out->shading_mode = 1;
                break;
            }
            case 13: { // anime_hair / chibi_hair
                out->shading_mode = 2;
                float ang = atan2f(p.x, p.z);
                float flute = sinf(ang * sc * 3.2f + p.y * 4.0f);
                float grad_s = cosf(ang * sc * 3.2f + p.y * 4.0f);
                out->bump_n = relief_bump_normal(n, v3(grad_s * 0.45f, 0.0f, -grad_s * 0.45f), 0.32f * amp);
                out->cavity = clampf(1.0f - clampf(-flute * 0.5f, 0.0f, 1.0f) * 0.24f * amp, 0.72f, 1.0f);
                out->ridge = clampf(flute * 0.28f * amp, 0.0f, 0.32f);
                out->hair_luster = clampf(amp, 0.25f, 1.5f);
                break;
            }
            default: break;
        }
        out->base = base;
        out->metallic = met;
        out->roughness = rgh;
        out->emissive = em;
        out->rim = rim;
        return;
    }

    switch (mid) {
        case MAT_DARK_STEEL:   base=v3(0.42f,0.47f,0.58f); met=0.76f; rgh=0.25f; rim=v3(0.78f,0.90f,1.00f); break;
        case MAT_TRIM_GOLD:    base=v3(0.96f,0.76f,0.30f); met=0.88f; rgh=0.20f; em=v3(0.10f,0.05f,0.00f); rim=v3(1.00f,0.92f,0.55f); break;
        case MAT_CRIMSON_CAPE: base=v3(0.78f,0.14f,0.18f); met=0.05f; rgh=0.74f; rim=v3(1.00f,0.46f,0.34f); break;
        case MAT_LEATHER:      base=v3(0.28f,0.20f,0.15f); met=0.08f; rgh=0.70f; rim=v3(0.52f,0.42f,0.34f); break;
        case MAT_GLOW_EMBER:   base=v3(1.00f,0.52f,0.12f); met=0.10f; rgh=0.20f; em=v3(1.45f,0.56f,0.10f); rim=v3(1.00f,0.84f,0.36f); break;
        case MAT_OBSIDIAN:     base=v3(0.28f,0.32f,0.42f); met=0.30f; rgh=0.42f; rim=v3(0.52f,0.90f,1.00f); break;
        case MAT_CRYSTAL_CYAN: base=v3(0.30f,0.92f,1.00f); met=0.38f; rgh=0.14f; em=v3(0.44f,1.08f,1.25f); rim=v3(0.82f,1.00f,1.00f); break;
        case MAT_MAGMA_CRUST:  base=v3(0.22f,0.16f,0.16f); met=0.14f; rgh=0.64f; rim=v3(0.98f,0.44f,0.18f); break;
        case MAT_MAGMA_GLOW:   base=v3(1.00f,0.38f,0.08f); met=0.05f; rgh=0.25f; em=v3(1.52f,0.50f,0.08f); rim=v3(1.00f,0.68f,0.22f); break;
        case MAT_FROST_STONE:  base=v3(0.36f,0.46f,0.58f); met=0.20f; rgh=0.48f; rim=v3(0.68f,0.92f,1.00f); break;
        case MAT_FROST_ICE:    base=v3(0.55f,0.90f,1.00f); met=0.32f; rgh=0.12f; em=v3(0.26f,0.72f,1.10f); rim=v3(0.90f,0.98f,1.00f); break;
        case MAT_VOID_SHELL:   base=v3(0.24f,0.18f,0.36f); met=0.36f; rgh=0.36f; rim=v3(0.82f,0.52f,1.00f); break;
        case MAT_VOID_VIOLET:  base=v3(0.76f,0.32f,1.00f); met=0.18f; rgh=0.20f; em=v3(0.95f,0.36f,1.35f); rim=v3(0.95f,0.70f,1.00f); break;
        case MAT_JADE_STONE:   base=v3(0.22f,0.38f,0.34f); met=0.24f; rgh=0.45f; rim=v3(0.45f,0.95f,0.72f); break;
        case MAT_JADE_GLOW:    base=v3(0.28f,0.96f,0.62f); met=0.20f; rgh=0.18f; em=v3(0.28f,1.15f,0.64f); rim=v3(0.75f,1.00f,0.85f); break;
        case MAT_BLOOD_IRON:   base=v3(0.34f,0.20f,0.24f); met=0.65f; rgh=0.32f; rim=v3(1.00f,0.36f,0.42f); break;
        case MAT_BLOOD_GLOW:   base=v3(1.00f,0.22f,0.28f); met=0.10f; rgh=0.22f; em=v3(1.42f,0.26f,0.30f); rim=v3(1.00f,0.58f,0.58f); break;
        case MAT_STONE_WALL:   base=v3(0.42f,0.43f,0.50f); met=0.05f; rgh=0.80f; rim=v3(0.64f,0.70f,0.84f); break;
        case MAT_STONE_PLINTH: base=v3(0.31f,0.33f,0.40f); met=0.06f; rgh=0.78f; rim=v3(0.54f,0.60f,0.74f); break;
        case MAT_SLATE_ROOF:   base=v3(0.26f,0.32f,0.46f); met=0.22f; rgh=0.48f; rim=v3(0.58f,0.75f,1.00f); break;
        case MAT_HEARTH_GLOW:  base=v3(0.96f,0.34f,0.06f); met=0.00f; rgh=0.30f; em=v3(1.28f,0.38f,0.06f); rim=v3(1.00f,0.65f,0.22f); break;
        case MAT_ANVIL_IRON:   base=v3(0.42f,0.45f,0.53f); met=0.80f; rgh=0.28f; rim=v3(0.80f,0.88f,1.00f); break;
        case MAT_WOOD_CHAR:    base=v3(0.32f,0.21f,0.14f); met=0.04f; rgh=0.84f; rim=v3(0.58f,0.42f,0.26f); break;
        case MAT_ARCANE_GOLD:  base=v3(1.00f,0.84f,0.38f); met=0.48f; rgh=0.20f; em=v3(0.68f,0.48f,0.12f); rim=v3(1.00f,0.94f,0.60f); break;
        case MAT_IVORY_MARBLE: base=v3(0.91f,0.89f,0.84f); met=0.15f; rgh=0.34f; rim=v3(1.00f,0.94f,0.78f); break;
        case MAT_BONE:         base=v3(0.84f,0.80f,0.72f); met=0.06f; rgh=0.68f; rim=v3(0.96f,0.92f,0.80f); break;
        case MAT_SLIME_OOZE:   base=v3(0.20f,0.86f,0.44f); met=0.28f; rgh=0.10f; em=v3(0.08f,0.34f,0.14f); rim=v3(0.70f,1.00f,0.78f); break;
        case MAT_WARM_BRICK:   base=v3(0.56f,0.52f,0.46f); met=0.03f; rgh=0.86f; rim=v3(0.78f,0.74f,0.64f); break;
        case MAT_TILE_ROOF:    base=v3(0.54f,0.38f,0.22f); met=0.05f; rgh=0.72f; rim=v3(0.88f,0.72f,0.44f); break;
        case MAT_AWNING_BLUE:  base=v3(0.22f,0.36f,0.72f); met=0.02f; rgh=0.82f; rim=v3(0.72f,0.82f,0.98f); break;
        case MAT_AWNING_RED:   base=v3(0.72f,0.20f,0.18f); met=0.02f; rgh=0.82f; rim=v3(0.96f,0.74f,0.66f); break;
        default: break;
    }

    if (mid == MAT_IVORY_MARBLE) {
        float vein = fabsf(fbm3(v_mul(p, 5.5f), 2));
        float mv = clampf(1.0f - vein / 0.14f, 0.0f, 1.0f) * 0.10f;
        base.x = clampf(base.x - mv * 0.8f, 0.0f, 1.0f);
        base.y = clampf(base.y - mv * 0.9f, 0.0f, 1.0f);
        base.z = clampf(base.z - mv * 1.1f, 0.0f, 1.0f);
    } else if (mid == MAT_SLIME_OOZE) {
        float sheen = 0.5f + 0.5f * sinf(p.y * 12.0f + p.x * 6.0f);
        em.y += 0.14f * sheen;
    }

    // 3D Procedural surface detailing (zero UVs!)
    if (mid == MAT_DARK_STEEL || mid == MAT_ANVIL_IRON || mid == MAT_BLOOD_IRON) {
        float cb = clampf(curv * 1.5f, 0.0f, 0.35f) * 0.45f;
        float ng = value_noise3(v_mul(p, 14.0f)) * 0.04f;
        base.x = clampf(base.x + cb + ng, 0.0f, 1.0f);
        base.y = clampf(base.y + cb + ng, 0.0f, 1.0f);
        base.z = clampf(base.z + cb + ng, 0.0f, 1.0f);
        eval_hammered_relief(p, n, 4.2f, 1.0f, 0.26f, curv, out);
    } else if (mid == MAT_CRIMSON_CAPE) {
        float w = sinf(p.y * 26.0f + p.x * 12.0f) * 0.045f;
        base.x = clampf(base.x + w, 0.0f, 1.0f);
        base.y = clampf(base.y + w * 0.4f, 0.0f, 1.0f);
        eval_cloth_relief(p, n, 3.8f, 1.0f, 0.52f, out);
    } else if (mid == MAT_MAGMA_CRUST) {
        float vein = fabsf(fbm3(v_mul(p, 4.4f), 3));
        float crack = clampf(1.0f - vein / 0.14f, 0.0f, 1.0f);
        crack *= crack;
        base.x = base.x * (1.0f - crack) + 1.0f * crack;
        base.y = base.y * (1.0f - crack) + 0.35f * crack;
        base.z = base.z * (1.0f - crack) + 0.06f * crack;
        em.x += 1.55f * crack; em.y += 0.46f * crack; em.z += 0.07f * crack;
        eval_stone_relief(p, n, 4.4f, 1.0f, 0.68f, out);
    } else if (mid == MAT_VOID_SHELL) {
        float vein = fabsf(fbm3(v_mul(p, 4.8f), 2));
        float crack = clampf(1.0f - vein / 0.11f, 0.0f, 1.0f);
        crack *= crack;
        em.x += 0.85f * crack; em.y += 0.25f * crack; em.z += 1.25f * crack;
        eval_stone_relief(p, n, 4.8f, 0.9f, 0.58f, out);
    } else if (mid == MAT_OBSIDIAN || mid == MAT_FROST_STONE || mid == MAT_JADE_STONE) {
        float g = fbm3(v_mul(p, 4.8f), 2) * 0.055f + clampf(n.y, 0.0f, 1.0f) * 0.06f;
        base.x = clampf(base.x + g, 0.0f, 1.0f);
        base.y = clampf(base.y + g, 0.0f, 1.0f);
        base.z = clampf(base.z + g, 0.0f, 1.0f);
        eval_stone_relief(p, n, 4.8f, 1.0f, 0.68f, out);
    } else if (mid == MAT_STONE_WALL || mid == MAT_STONE_PLINTH) {
        float row_i = floorf(p.y * 3.2f);
        float shift = fmodf(fabsf(row_i), 2.0f) * 0.35f;
        float my = fabsf(fmodf(fabsf(p.y) * 3.2f, 1.0f) - 0.5f);
        float mx = fabsf(fmodf(fabsf(p.x + p.z) * 2.1f + shift, 1.0f) - 0.5f);
        float mortar = (my > 0.45f || mx > 0.45f) ? 1.0f : 0.0f;
        float spk = value_noise3(v_mul(p, 8.0f)) * 0.05f;
        float fac = 1.0f - mortar * 0.38f;
        base.x = clampf(base.x * fac + spk, 0.0f, 1.0f);
        base.y = clampf(base.y * fac + spk, 0.0f, 1.0f);
        base.z = clampf(base.z * fac + spk, 0.0f, 1.0f);
    } else if (mid == MAT_SLATE_ROOF) {
        float sh = fmodf(fabsf(p.y) * 6.5f, 1.0f);
        float edge = sh < 0.14f ? 0.25f : 0.0f;
        float spk = value_noise3(v_mul(p, 7.0f)) * 0.04f;
        base.x = clampf(base.x * (1.0f - edge) + spk, 0.0f, 1.0f);
        base.y = clampf(base.y * (1.0f - edge) + spk, 0.0f, 1.0f);
        base.z = clampf(base.z * (1.0f - edge) + spk, 0.0f, 1.0f);
    } else if (mid == MAT_WARM_BRICK) {
        // Fine medieval coursed brick with subtle per-brick jitter and bottom soot/moss
        float fy = fabsf(p.y) * 6.0f;
        float row_i = floorf(fy);
        float shift = fmodf(row_i, 2.0f) * 0.5f;
        float fx = fabsf(p.x + p.z) * 4.4f + shift;
        float my = fabsf(fmodf(fy, 1.0f) - 0.5f);
        float mx = fabsf(fmodf(fx, 1.0f) - 0.5f);
        float mortar = (my > 0.43f || mx > 0.43f) ? 1.0f : 0.0f;
        float bh = sinf(floorf(fx) * 12.9898f + row_i * 78.233f) * 43758.5453f;
        float jitter = (bh - floorf(bh) - 0.5f) * 0.13f;
        float grime = clampf((0.45f - p.y) * 0.42f, 0.0f, 0.22f);
        float spk = value_noise3(v_mul(p, 11.0f)) * 0.035f;
        float fac = (1.0f - mortar * 0.40f) * (1.0f - grime);
        base.x = clampf((base.x + jitter) * fac + spk, 0.0f, 1.0f);
        base.y = clampf((base.y + jitter * 0.92f) * fac + spk + grime * 0.04f, 0.0f, 1.0f);
        base.z = clampf((base.z + jitter * 0.80f) * fac + spk, 0.0f, 1.0f);
    } else if (mid == MAT_TILE_ROOF) {
        // Stepped warm terracotta/ochre roof tiles with clean overlapping ridges
        float fy = fabsf(p.y) * 9.5f;
        float fx = (p.x + p.z) * 6.5f;
        float sh = fmodf(fy, 1.0f);
        float ridge = (sh < 0.20f) ? 0.34f : ((sh > 0.82f) ? -0.10f : 0.0f);
        float col_gap = (fabsf(fmodf(fabsf(fx), 1.0f) - 0.5f) > 0.44f) ? 0.22f : 0.0f;
        float spk = value_noise3(v_mul(p, 8.5f)) * 0.04f;
        float fac = 1.0f - ridge - col_gap;
        base.x = clampf(base.x * fac + spk, 0.0f, 1.0f);
        base.y = clampf(base.y * fac + spk, 0.0f, 1.0f);
        base.z = clampf(base.z * fac + spk, 0.0f, 1.0f);
    } else if (mid == MAT_AWNING_BLUE || mid == MAT_AWNING_RED) {
        // Crisp non-emissive woven stall canopy stripes (navy/crimson + warm cream)
        float st = fmodf(fabsf(p.x * 5.2f + 10.0f), 1.0f);
        if (st > 0.50f) {
            base = v3(0.88f, 0.84f, 0.74f);
            rim = v3(0.96f, 0.94f, 0.86f);
        }
        float weave = sinf(p.z * 32.0f) * 0.025f;
        base.x = clampf(base.x + weave, 0.0f, 1.0f);
        base.y = clampf(base.y + weave, 0.0f, 1.0f);
        base.z = clampf(base.z + weave, 0.0f, 1.0f);
    } else if (mid == MAT_CRYSTAL_CYAN || mid == MAT_FROST_ICE || mid == MAT_JADE_GLOW) {
        float band = 0.7f + 0.5f * (0.5f + 0.5f * sinf(p.y * 10.0f + p.x * 6.0f));
        em = v_mul(em, band);
    }

    out->base = base;
    out->metallic = met;
    out->roughness = rgh;
    out->emissive = em;
    out->rim = rim;
}

// Curated 48-color dark-fantasy pixel art palette
#define FF_PIX_PAL_N 48
static const uint8_t PIX_PAL[FF_PIX_PAL_N][3] = {
    // Deep dark-plum / obsidian shadows & highlights (7)
    {14, 10, 22},   {24, 18, 36},   {38, 32, 56},   {62, 56, 88},   {96, 92, 130},  {146, 146, 184},{204, 210, 236},
    // Dark steel / slate / stone (4)
    {48, 46, 58},   {80, 82, 98},   {124, 128, 148},{176, 184, 204},
    // Royal gold & bronze (5)
    {92, 56, 18},   {156, 104, 30}, {224, 168, 54}, {252, 220, 108},{255, 248, 196},
    // Crimson & blood (4)
    {72, 14, 24},   {134, 24, 38},  {198, 44, 54},  {244, 104, 84},
    // Flame / magma (4)
    {128, 34, 12},  {196, 68, 18},  {248, 128, 28}, {255, 204, 72},
    // Arcane violet / necro purple (5)
    {44, 18, 68},   {84, 36, 128},  {138, 68, 196}, {196, 122, 244},{238, 196, 255},
    // Frost / ice / cyan (5)
    {22, 52, 92},   {36, 102, 150}, {66, 174, 218}, {134, 232, 255},{218, 252, 255},
    // Plague / slime / emerald (5)
    {20, 64, 38},   {36, 122, 58},  {72, 188, 82},  {142, 238, 108},{210, 255, 168},
    // Bone / leather / wood (5)
    {52, 36, 28},   {92, 64, 46},   {146, 108, 76}, {196, 172, 136},{234, 220, 192},
    // Deep navy cloak & arcane blue (4)
    {18, 26, 56},   {34, 54, 104},  {58, 96, 166},  {110, 162, 232}
};

// Normalized 4x4 Bayer ordered dither matrix in [-0.5, +0.5]
static const float BAYER4[4][4] = {
    {-0.46875f,  0.03125f, -0.34375f,  0.15625f},
    { 0.28125f, -0.21875f,  0.40625f, -0.09375f},
    {-0.28125f,  0.21875f, -0.40625f,  0.09375f},
    { 0.46875f, -0.03125f,  0.34375f, -0.15625f}
};

static inline void pix_quantize_rgb(int r, int g, int b, int use_custom_pal, uint8_t out[3]) {
    if (r < 0) r = 0; else if (r > 255) r = 255;
    if (g < 0) g = 0; else if (g > 255) g = 255;
    if (b < 0) b = 0; else if (b > 255) b = 255;
    int best = 0, best_d = 1 << 30, from_custom = 0;
    for (int k = 0; k < FF_PIX_PAL_N; ++k) {
        int dr = r - PIX_PAL[k][0], dg = g - PIX_PAL[k][1], db = b - PIX_PAL[k][2];
        int d2 = 2 * dr * dr + 4 * dg * dg + 3 * db * db;
        if (d2 < best_d) { best_d = d2; best = k; from_custom = 0; }
    }
    if (use_custom_pal) {
        for (int k = 0; k < g_num_custom_pal; ++k) {
            int dr = r - g_custom_pal[k][0], dg = g - g_custom_pal[k][1], db = b - g_custom_pal[k][2];
            int d2 = 2 * dr * dr + 4 * dg * dg + 3 * db * db;
            if (d2 < best_d) { best_d = d2; best = k; from_custom = 1; }
        }
    }
    if (from_custom) {
        out[0] = g_custom_pal[best][0];
        out[1] = g_custom_pal[best][1];
        out[2] = g_custom_pal[best][2];
    } else {
        out[0] = PIX_PAL[best][0];
        out[1] = PIX_PAL[best][1];
        out[2] = PIX_PAL[best][2];
    }
}

// Camera param flat struct (16 floats):
// [0..2]=eye, [3..5]=right, [6..8]=up, [9..11]=forward, [12]=ortho_w, [13]=ortho_h, [14]=W, [15]=H
static inline int ray_aabb(vec3 orig, vec3 dir, vec3 bmin, vec3 bmax, float* tmin_out, float* tmax_out) {
    float tmin = 0.0f, tmax = 1e9f;
    float o[3] = {orig.x, orig.y, orig.z};
    float d[3] = {dir.x, dir.y, dir.z};
    float mn[3] = {bmin.x, bmin.y, bmin.z};
    float mx[3] = {bmax.x, bmax.y, bmax.z};
    for (int k = 0; k < 3; ++k) {
        if (fabsf(d[k]) < 1e-6f) {
            if (o[k] < mn[k] || o[k] > mx[k]) return 0;
        } else {
            float inv = 1.0f / d[k];
            float t0 = (mn[k] - o[k]) * inv;
            float t1 = (mx[k] - o[k]) * inv;
            if (t0 > t1) { float tmp = t0; t0 = t1; t1 = tmp; }
            if (t0 > tmin) tmin = t0;
            if (t1 < tmax) tmax = t1;
            if (tmax < tmin) return 0;
        }
    }
    *tmin_out = maxf(tmin, 0.0f);
    *tmax_out = tmax;
    return tmax >= maxf(tmin, 0.0f);
}

// Reject empty rays before marching. Expand by the *hit threshold* as well
// as roundoff and near-parallel motion (ray_aabb treats |dir|<1e-6 as zero).
// Never change the initial t or the step sequence of a potentially visible ray.
static int may_hit_padded(const FFDistanceNode* tree, vec3 origin, vec3 dir,
                          vec3 pad, float tmax, float epsilon) {
    int stack[18], top=0;
    stack[top++]=0;
    float guard=4e-6f*(1+fabsf(origin.x)+fabsf(origin.y)+fabsf(origin.z)+
                       pad.x+pad.y+pad.z+fabsf(tmax));
    while (top) {
        int index=stack[--top];
        const FFDistanceNode* node=tree+index;
        vec3 c=v3(node->center[0],node->center[1],node->center[2]);
        vec3 h=v3(node->half[0]+pad.x+epsilon/node->inv_growth[0]+guard,
                  node->half[1]+pad.y+epsilon/node->inv_growth[1]+guard,
                  node->half[2]+pad.z+epsilon/node->inv_growth[2]+guard);
        float near_t,far_t;
        if (!ray_aabb(origin,dir,v_sub(c,h),v_add(c,h),&near_t,&far_t)) continue;
        if (!node->count) {
            stack[top++]=node->first;
            stack[top++]=index+1;
        } else return 1;
    }
    return 0;
}

static int may_hit(const FFDistanceNode* tree, vec3 origin, vec3 dir,
                   float tmax, float epsilon) {
    return may_hit_padded(tree,origin,dir,v3(0,0,0),tmax,epsilon);
}

static inline vec3 calc_normal(vec3 p, const DistanceField* f, float dc, float* out_curv) {
    const float e = 0.0032f;
    float d0 = query_sdf(v_add(p, v3(e, -e, -e)), f, NULL);
    float d1 = query_sdf(v_add(p, v3(-e, -e, e)), f, NULL);
    float d2 = query_sdf(v_add(p, v3(-e, e, -e)), f, NULL);
    float d3 = query_sdf(v_add(p, v3(e, e, e)), f, NULL);
    vec3 n = v3(d0 - d1 - d2 + d3, -d0 - d1 + d2 + d3, -d0 + d1 - d2 + d3);
    if (out_curv) {
        *out_curv = clampf(((d0 + d1 + d2 + d3) * 0.25f - dc) / e, 0.0f, 1.0f);
    }
    return v_norm(n);
}

static inline float calc_ao(vec3 p, vec3 n, const DistanceField* f) {
    const float hs[5] = {0.03f, 0.08f, 0.16f, 0.28f, 0.42f};
    float ao = 0.0f, w = 0.45f;
    for (int i = 0; i < 5; ++i) {
        float d = query_sdf(v_add(p, v_mul(n, hs[i])), f, NULL);
        ao += w * clampf(d / hs[i], 0.0f, 1.0f);
        w *= 0.62f;
    }
    return clampf(0.26f + 0.78f * ao, 0.22f, 1.0f);
}

static inline float calc_soft_shadow(vec3 p, vec3 ldir, const DistanceField* f) {
    float res = 1.0f;
    float t = 0.035f;
    for (int i = 0; i < 16; ++i) {
        float d = query_sdf(v_add(p, v_mul(ldir, t)), f, NULL);
        if (d < 0.002f) return 0.30f;
        res = minf(res, 7.5f * d / t);
        t += clampf(d, 0.025f, 0.22f);
        if (t > 2.2f) break;
    }
    return clampf(0.30f + 0.70f * clampf(res, 0.0f, 1.0f), 0.30f, 1.0f);
}

// --- Batch SDF Evaluation ---
typedef struct {
    const DistanceField* field;
    const float* pts;
    int32_t start;
    int32_t end;
    float* out_d;
    int32_t* out_m;
} BatchJob;

static void* worker_batch(void* arg) {
    ff_apply_low_cpu_qos();
    BatchJob* j = (BatchJob*)arg;
    for (int32_t i = j->start; i < j->end; ++i) {
        vec3 p = v3(j->pts[i * 3], j->pts[i * 3 + 1], j->pts[i * 3 + 2]);
        int32_t m = 0;
        j->out_d[i] = query_sdf(p, j->field, &m);
        if (j->out_m) j->out_m[i] = m;
    }
    return NULL;
}

void ff_eval_batch(const FFOp* ops, int32_t n_ops, const float* pts_xyz, int32_t n_pts, float* out_d, int32_t* out_mat, int32_t n_threads) {
    if (n_pts <= 0) return;
    DistanceField field=prepare_field(ops,n_ops,n_pts>=256);
    n_threads = ff_thread_budget(n_threads);
    if (n_pts < 2048 || n_threads == 1) {
        BatchJob j = {&field, pts_xyz, 0, n_pts, out_d, out_mat};
        worker_batch(&j);
        free(field.tree);
        return;
    }
    pthread_t th[10];
    BatchJob jobs[10];
    int32_t chunk = (n_pts + n_threads - 1) / n_threads;
    int used = 0;
    for (int t = 0; t < n_threads; ++t) {
        int32_t s = t * chunk;
        if (s >= n_pts) break;
        int32_t e = s + chunk;
        if (e > n_pts) e = n_pts;
        jobs[used] = (BatchJob){&field, pts_xyz, s, e, out_d, out_mat};
        if (pthread_create(&th[used], NULL, worker_batch, &jobs[used]) == 0) used++;
        else worker_batch(&jobs[used]);
    }
    for (int t = 0; t < used; ++t) pthread_join(th[t], NULL);
    free(field.tree);
}

// --- Memory-Space Acceleration: Sparse 3D Brick SDF Volume + Reusable Scratch Pool ---
#define FF_COARSE_G 16
#define FF_COARSE_N 17
#define FF_BRICK_S  8
#define FF_BRICK_N  9
#define FF_BRICK_SZ (FF_BRICK_N * FF_BRICK_N * FF_BRICK_N)

typedef struct FFFieldCache {
    FFOp* ops_owned;
    int32_t n_ops;
    DistanceField field;
    int has_volume;
    int adaptive_ssaa;
    float pmin[3], pmax[3];
    float csize[3], inv_csize[3];
    float cdiag, vdiag;
    float* coarse;      // 17*17*17 floats
    int32_t* brick_idx; // 16*16*16 indices (-1 if empty)
    int32_t* active_cells;
    int32_t n_bricks;
    float* bricks;      // n_bricks * 729 floats
} FFFieldCache;

typedef struct FFRenderScratch {
    size_t cap_hi;
    size_t cap_norm;
    size_t cap_alb;
    uint8_t* raw_rgb;
    uint8_t* raw_a;
    float* depth_hi;
    int32_t* mat_hi;
    uint8_t* hit_hi;
    float* em_hi;
    float* normal_hi;
    uint8_t* albedo_hi;
    uint8_t* post_rgb;
    uint8_t* post_a;
    float* tmp_em;

    size_t cap_lo;
    size_t cap_lo_norm;
    size_t cap_lo_alb;
    uint8_t* lo_rgb;
    uint8_t* lo_a;
    float* lo_depth;
    int32_t* lo_mat;
    uint8_t* lo_hit;
    float* lo_em;
    float* lo_normal;
    uint8_t* lo_albedo;
    uint8_t* edge_mask;
} FFRenderScratch;

static inline float trilinear_sample(const float* grid, int stride, int ix, int iy, int iz,
                                     float tx, float ty, float tz) {
    int s2 = stride * stride;
    int base = iz * s2 + iy * stride + ix;
    float c000 = grid[base];
    float c100 = grid[base + 1];
    float c010 = grid[base + stride];
    float c110 = grid[base + stride + 1];
    float c001 = grid[base + s2];
    float c101 = grid[base + s2 + 1];
    float c011 = grid[base + s2 + stride];
    float c111 = grid[base + s2 + stride + 1];
    float x00 = c000 + (c100 - c000) * tx;
    float x10 = c010 + (c110 - c010) * tx;
    float x01 = c001 + (c101 - c001) * tx;
    float x11 = c011 + (c111 - c011) * tx;
    float y0 = x00 + (x10 - x00) * ty;
    float y1 = x01 + (x11 - x01) * ty;
    return y0 + (y1 - y0) * tz;
}

static inline int sample_sparse_sdf(const FFFieldCache* c, vec3 p, float* out_d, int* out_in_brick) {
    float gx = (p.x - c->pmin[0]) * c->inv_csize[0];
    float gy = (p.y - c->pmin[1]) * c->inv_csize[1];
    float gz = (p.z - c->pmin[2]) * c->inv_csize[2];
    if (gx < 0.0f || gx >= (float)FF_COARSE_G ||
        gy < 0.0f || gy >= (float)FF_COARSE_G ||
        gz < 0.0f || gz >= (float)FF_COARSE_G) {
        return 0;
    }
    int cx = (int)gx; if (cx >= FF_COARSE_G) cx = FF_COARSE_G - 1;
    int cy = (int)gy; if (cy >= FF_COARSE_G) cy = FF_COARSE_G - 1;
    int cz = (int)gz; if (cz >= FF_COARSE_G) cz = FF_COARSE_G - 1;
    int32_t b = c->brick_idx[(cz * FF_COARSE_G + cy) * FF_COARSE_G + cx];
    if (b >= 0) {
        float fx = (gx - (float)cx) * (float)FF_BRICK_S;
        float fy = (gy - (float)cy) * (float)FF_BRICK_S;
        float fz = (gz - (float)cz) * (float)FF_BRICK_S;
        int ix = (int)fx; if (ix < 0) ix = 0; if (ix >= FF_BRICK_S) ix = FF_BRICK_S - 1;
        int iy = (int)fy; if (iy < 0) iy = 0; if (iy >= FF_BRICK_S) iy = FF_BRICK_S - 1;
        int iz = (int)fz; if (iz < 0) iz = 0; if (iz >= FF_BRICK_S) iz = FF_BRICK_S - 1;
        *out_d = trilinear_sample(c->bricks + (size_t)b * FF_BRICK_SZ, FF_BRICK_N, ix, iy, iz,
                                  fx - (float)ix, fy - (float)iy, fz - (float)iz);
        if (out_in_brick) *out_in_brick = 1;
    } else {
        *out_d = trilinear_sample(c->coarse, FF_COARSE_N, cx, cy, cz,
                                  gx - (float)cx, gy - (float)cy, gz - (float)cz);
        if (out_in_brick) *out_in_brick = 0;
    }
    return 1;
}

typedef struct {
    FFFieldCache* cache;
    int start, end;
} VolFillJob;

static void* worker_coarse_fill(void* arg) {
    ff_apply_low_cpu_qos();
    VolFillJob* j = (VolFillJob*)arg;
    FFFieldCache* c = j->cache;
    for (int idx = j->start; idx < j->end; ++idx) {
        int iz = idx / (FF_COARSE_N * FF_COARSE_N);
        int rem = idx - iz * (FF_COARSE_N * FF_COARSE_N);
        int iy = rem / FF_COARSE_N;
        int ix = rem - iy * FF_COARSE_N;
        vec3 p = v3(c->pmin[0] + (float)ix * c->csize[0],
                    c->pmin[1] + (float)iy * c->csize[1],
                    c->pmin[2] + (float)iz * c->csize[2]);
        c->coarse[idx] = query_sdf(p, &c->field, NULL);
    }
    return NULL;
}

static void* worker_brick_fill(void* arg) {
    ff_apply_low_cpu_qos();
    VolFillJob* j = (VolFillJob*)arg;
    FFFieldCache* c = j->cache;
    float vx = c->csize[0] / (float)FF_BRICK_S;
    float vy = c->csize[1] / (float)FF_BRICK_S;
    float vz = c->csize[2] / (float)FF_BRICK_S;
    for (int b = j->start; b < j->end; ++b) {
        int cell = c->active_cells[b];
        int cz = cell / (FF_COARSE_G * FF_COARSE_G);
        int rem = cell - cz * (FF_COARSE_G * FF_COARSE_G);
        int cy = rem / FF_COARSE_G;
        int cx = rem - cy * FF_COARSE_G;
        float bx0 = c->pmin[0] + (float)cx * c->csize[0];
        float by0 = c->pmin[1] + (float)cy * c->csize[1];
        float bz0 = c->pmin[2] + (float)cz * c->csize[2];
        float* dst = c->bricks + (size_t)b * FF_BRICK_SZ;
        for (int lz = 0; lz < FF_BRICK_N; ++lz) {
            float pz = bz0 + (float)lz * vz;
            for (int ly = 0; ly < FF_BRICK_N; ++ly) {
                float py = by0 + (float)ly * vy;
                int base = (lz * FF_BRICK_N + ly) * FF_BRICK_N;
                for (int lx = 0; lx < FF_BRICK_N; ++lx) {
                    vec3 p = v3(bx0 + (float)lx * vx, py, pz);
                    dst[base + lx] = query_sdf(p, &c->field, NULL);
                }
            }
        }
    }
    return NULL;
}

FFFieldCache* ff_field_cache_create(const FFOp* ops, int32_t n_ops,
                                    const float bmin[3], const float bmax[3],
                                    int enable_mem_volume, int n_threads) {
    if (!ops || n_ops <= 0) return NULL;
    FFFieldCache* c = (FFFieldCache*)calloc(1, sizeof(FFFieldCache));
    if (!c) return NULL;
    c->ops_owned = (FFOp*)malloc((size_t)n_ops * sizeof(FFOp));
    if (!c->ops_owned) { free(c); return NULL; }
    memcpy(c->ops_owned, ops, (size_t)n_ops * sizeof(FFOp));
    c->n_ops = n_ops;
    c->field = prepare_field(c->ops_owned, n_ops, 1);

    if (ff_gpu_is_active()) return c;

    const char* mc_env = getenv("FF_MEM_CACHE");
    const char* ac_env = getenv("FF_ACCEL");
    int force_vol = (enable_mem_volume >= 2) || (mc_env && strcmp(mc_env, "2") == 0);
    if ((mc_env && strcmp(mc_env, "0") == 0) || (ac_env && strcmp(ac_env, "0") == 0)) {
        enable_mem_volume = 0;
        force_vol = 0;
    }
    if (!enable_mem_volume || !bmin || !bmax) return c;
    c->adaptive_ssaa = 1;
    int need_aura_vol = (g_vol_aura.enabled != 0);
    if (!force_vol && !need_aura_vol && n_ops < 240) return c;

    float sx = bmax[0] - bmin[0], sy = bmax[1] - bmin[1], sz = bmax[2] - bmin[2];
    float max_span = maxf(maxf(sx, sy), maxf(sz, 0.25f));
    float pad = clampf(0.15f * max_span, 0.35f, 0.85f);
    float pad_xz = need_aura_vol ? maxf(pad, g_vol_aura.thickness + 0.28f) : pad;
    float pad_up = need_aura_vol ? maxf(pad, g_vol_aura.rise + g_vol_aura.thickness + 0.24f) : pad;
    c->pmin[0] = bmin[0] - pad_xz; c->pmax[0] = bmax[0] + pad_xz;
    c->pmin[1] = bmin[1] - pad;    c->pmax[1] = bmax[1] + pad_up;
    c->pmin[2] = bmin[2] - pad_xz; c->pmax[2] = bmax[2] + pad_xz;
    for (int k = 0; k < 3; ++k) {
        float sp = maxf(c->pmax[k] - c->pmin[k], 0.1f);
        c->csize[k] = sp / (float)FF_COARSE_G;
        c->inv_csize[k] = (float)FF_COARSE_G / sp;
    }
    c->cdiag = sqrtf(c->csize[0]*c->csize[0] + c->csize[1]*c->csize[1] + c->csize[2]*c->csize[2]);
    c->vdiag = c->cdiag / (float)FF_BRICK_S;

    const int n_coarse = FF_COARSE_N * FF_COARSE_N * FF_COARSE_N;
    const int n_cells  = FF_COARSE_G * FF_COARSE_G * FF_COARSE_G;
    c->coarse = (float*)malloc((size_t)n_coarse * sizeof(float));
    c->brick_idx = (int32_t*)malloc((size_t)n_cells * sizeof(int32_t));
    c->active_cells = (int32_t*)malloc((size_t)n_cells * sizeof(int32_t));
    if (!c->coarse || !c->brick_idx || !c->active_cells) {
        free(c->coarse); free(c->brick_idx); free(c->active_cells);
        c->coarse = NULL; c->brick_idx = NULL; c->active_cells = NULL;
        return c;
    }

    int nt = ff_thread_budget(n_threads);
    if (nt > 10) nt = 10;
    {
        pthread_t th[10];
        VolFillJob jobs[10];
        int chunk = (n_coarse + nt - 1) / nt;
        int used = 0;
        for (int t = 0; t < nt; ++t) {
            int s = t * chunk;
            if (s >= n_coarse) break;
            int e = s + chunk;
            if (e > n_coarse) e = n_coarse;
            jobs[used] = (VolFillJob){c, s, e};
            if (nt == 1) { worker_coarse_fill(&jobs[0]); used = 1; break; }
            if (pthread_create(&th[used], NULL, worker_coarse_fill, &jobs[used]) == 0) used++;
            else worker_coarse_fill(&jobs[used]);
        }
        if (nt > 1) for (int t = 0; t < used; ++t) pthread_join(th[t], NULL);
    }

    float thresh = 0.65f * c->cdiag + 0.48f;
    if (need_aura_vol) {
        thresh = maxf(thresh, g_vol_aura.thickness * 2.2f + g_vol_aura.rise * 0.95f);
    }
    int32_t nb = 0;
    for (int cz = 0; cz < FF_COARSE_G; ++cz) {
        for (int cy = 0; cy < FF_COARSE_G; ++cy) {
            for (int cx = 0; cx < FF_COARSE_G; ++cx) {
                float min_d = FLT_MAX;
                for (int dz = 0; dz <= 1; ++dz) {
                    for (int dy = 0; dy <= 1; ++dy) {
                        for (int dx = 0; dx <= 1; ++dx) {
                            float d = c->coarse[((cz + dz) * FF_COARSE_N + (cy + dy)) * FF_COARSE_N + (cx + dx)];
                            if (d < min_d) min_d = d;
                        }
                    }
                }
                int cell = (cz * FF_COARSE_G + cy) * FF_COARSE_G + cx;
                if (min_d <= thresh) {
                    c->brick_idx[cell] = nb;
                    c->active_cells[nb++] = cell;
                } else {
                    c->brick_idx[cell] = -1;
                }
            }
        }
    }
    c->n_bricks = nb;
    size_t brick_bytes = (size_t)nb * FF_BRICK_SZ * sizeof(float);
    if (nb > 0 && brick_bytes <= 16u * 1024u * 1024u) {
        c->bricks = (float*)malloc(brick_bytes);
        if (c->bricks) {
            pthread_t th[10];
            VolFillJob jobs[10];
            int chunk = (nb + nt - 1) / nt;
            int used = 0;
            for (int t = 0; t < nt; ++t) {
                int s = t * chunk;
                if (s >= nb) break;
                int e = s + chunk;
                if (e > nb) e = nb;
                jobs[used] = (VolFillJob){c, s, e};
                if (nt == 1 || nb < 8) {
                    VolFillJob all = {c, s, nb};
                    worker_brick_fill(&all);
                    used = 0;
                    break;
                }
                if (pthread_create(&th[used], NULL, worker_brick_fill, &jobs[used]) == 0) used++;
                else worker_brick_fill(&jobs[used]);
            }
            if (used > 0 && nt > 1) for (int t = 0; t < used; ++t) pthread_join(th[t], NULL);
            c->has_volume = 1;
        }
    }
    return c;
}

void ff_field_cache_destroy(FFFieldCache* c) {
    if (!c) return;
    free(c->field.tree);
    free(c->ops_owned);
    free(c->coarse);
    free(c->brick_idx);
    free(c->active_cells);
    free(c->bricks);
    free(c);
}

FFRenderScratch* ff_render_scratch_create(void) {
    return (FFRenderScratch*)calloc(1, sizeof(FFRenderScratch));
}

void ff_render_scratch_destroy(FFRenderScratch* s) {
    if (!s) return;
    free(s->raw_rgb); free(s->raw_a); free(s->depth_hi); free(s->mat_hi);
    free(s->hit_hi); free(s->em_hi); free(s->normal_hi); free(s->albedo_hi);
    free(s->post_rgb); free(s->post_a); free(s->tmp_em);
    free(s->lo_rgb); free(s->lo_a); free(s->lo_depth); free(s->lo_mat);
    free(s->lo_hit); free(s->lo_em); free(s->lo_normal); free(s->lo_albedo);
    free(s->edge_mask);
    free(s);
}

static inline float calc_ao_cached(vec3 p, vec3 n, const DistanceField* f, const FFFieldCache* c) {
    if (!c || !c->has_volume) return calc_ao(p, n, f);
    const float hs[5] = {0.03f, 0.08f, 0.16f, 0.28f, 0.42f};
    float ao = 0.0f, w = 0.45f;
    for (int i = 0; i < 5; ++i) {
        vec3 sp = v_add(p, v_mul(n, hs[i]));
        float d = 0.0f;
        int ib = 0;
        if (!sample_sparse_sdf(c, sp, &d, &ib) || !ib) {
            d = query_sdf(sp, f, NULL);
        }
        ao += w * clampf(d / hs[i], 0.0f, 1.0f);
        w *= 0.62f;
    }
    return clampf(0.26f + 0.78f * ao, 0.22f, 1.0f);
}

static inline float calc_soft_shadow_cached(vec3 p, vec3 ldir, const DistanceField* f, const FFFieldCache* c) {
    if (!c || !c->has_volume) return calc_soft_shadow(p, ldir, f);
    float res = 1.0f;
    float t = 0.035f;
    for (int i = 0; i < 16; ++i) {
        vec3 sp = v_add(p, v_mul(ldir, t));
        float d = 0.0f;
        int ib = 0;
        if (sample_sparse_sdf(c, sp, &d, &ib)) {
            if (t < 1.35f * c->vdiag || d < 0.014f) {
                d = query_sdf(sp, f, NULL);
            }
        } else {
            d = query_sdf(sp, f, NULL);
        }
        if (d < 0.002f) return 0.30f;
        res = minf(res, 7.5f * d / t);
        t += clampf(d, 0.025f, 0.22f);
        if (t > 2.2f) break;
    }
    return clampf(0.30f + 0.70f * clampf(res, 0.0f, 1.0f), 0.30f, 1.0f);
}

// --- Multi-Core Scene Renderer ---
typedef struct {
    const DistanceField* field;
    const FFFieldCache* cache;
    vec3 eye, right, up, fwd;
    float ortho_w, ortho_h;
    int32_t W, H;
    vec3 bmin, bmax;
    float contrast_gain, rim_gain;
    int32_t style;
    const uint8_t* refine_mask;
    int32_t refine_w;
    uint8_t* raw_rgb;
    uint8_t* raw_alpha;
    float* depth_buf;
    int32_t* mat_buf;
    uint8_t* hit_buf;
    float* em_buf;
    float* normal_buf;
    uint8_t* albedo_buf;
    int32_t y_start, y_end;
} RenderJob;

static inline float hue_lerp_deg(float h, float target, float t) {
    float diff = target - h;
    if (diff > 180.0f) diff -= 360.0f;
    if (diff < -180.0f) diff += 360.0f;
    float out = h + diff * t;
    if (out < 0.0f) out += 360.0f;
    if (out >= 360.0f) out -= 360.0f;
    return out;
}

// Per-material pixel-art 4-step hue-shifting color ramp (band 0=deep shadow, 1=mid-shadow, 2=hero, 3=sunlit highlight)
static inline vec3 ff_hue_shift_ramp(vec3 base, int band) {
    float r = clampf(base.x, 0.0f, 1.0f);
    float g = clampf(base.y, 0.0f, 1.0f);
    float b = clampf(base.z, 0.0f, 1.0f);
    float mx = maxf(r, maxf(g, b));
    float mn = minf(r, minf(g, b));
    float d = mx - mn;
    float h = 0.0f;
    if (d > 1e-5f) {
        if (mx == r) h = 60.0f * fmodf(((g - b) / d) + 6.0f, 6.0f);
        else if (mx == g) h = 60.0f * (((b - r) / d) + 2.0f);
        else h = 60.0f * (((r - g) / d) + 4.0f);
    }
    float s = (mx > 1e-5f) ? (d / mx) : 0.0f;
    float v = mx;

    if (band <= 0) {
        if (s < 0.08f) { h = 245.0f; s = clampf(s + 0.16f, 0.0f, 0.24f); }
        else { h = hue_lerp_deg(h, 245.0f, 0.28f); s = clampf(s + 0.14f, 0.0f, 0.96f); }
        v = clampf(v * 0.38f, 0.05f, 1.0f);
    } else if (band == 1) {
        if (s < 0.08f) { h = 245.0f; s = clampf(s + 0.09f, 0.0f, 0.16f); }
        else { h = hue_lerp_deg(h, 245.0f, 0.14f); s = clampf(s + 0.07f, 0.0f, 0.96f); }
        v = clampf(v * 0.66f, 0.08f, 1.0f);
    } else if (band == 2) {
        s = clampf(s * 1.04f, 0.0f, 0.98f);
        v = clampf(v * 0.98f, 0.0f, 1.0f);
    } else {
        if (s < 0.08f) { h = 52.0f; s = clampf(s + 0.05f, 0.0f, 0.10f); }
        else { h = hue_lerp_deg(h, 52.0f, 0.18f); s = clampf(s * 0.84f, 0.0f, 0.95f); }
        v = clampf(v * 1.24f + 0.09f, 0.0f, 1.0f);
    }

    float c = v * s;
    float x = c * (1.0f - fabsf(fmodf(h / 60.0f, 2.0f) - 1.0f));
    float m = v - c;
    float rr = 0.0f, gg = 0.0f, bb = 0.0f;
    if (h < 60.0f)       { rr = c; gg = x; bb = 0.0f; }
    else if (h < 120.0f) { rr = x; gg = c; bb = 0.0f; }
    else if (h < 180.0f) { rr = 0.0f; gg = c; bb = x; }
    else if (h < 240.0f) { rr = 0.0f; gg = x; bb = c; }
    else if (h < 300.0f) { rr = x; gg = 0.0f; bb = c; }
    else                 { rr = c; gg = 0.0f; bb = x; }
    return v3(rr + m, gg + m, bb + m);
}

static inline vec3 ff_hue_shift_ramp_warm(vec3 base, int band) {
    float r = clampf(base.x, 0.0f, 1.0f);
    float g = clampf(base.y, 0.0f, 1.0f);
    float b = clampf(base.z, 0.0f, 1.0f);
    float mx = maxf(r, maxf(g, b));
    float mn = minf(r, minf(g, b));
    float d = mx - mn;
    float h = 0.0f;
    if (d > 1e-5f) {
        if (mx == r)      h = 60.0f * fmodf(((g - b) / d) + 6.0f, 6.0f);
        else if (mx == g) h = 60.0f * (((b - r) / d) + 2.0f);
        else              h = 60.0f * (((r - g) / d) + 4.0f);
    }
    float s = (mx > 1e-5f) ? (d / mx) : 0.0f;
    float v = mx;
    if (band <= 0) {
        h = hue_lerp_deg(h, 8.0f, 0.35f);
        s = clampf(s + 0.14f, 0.0f, 0.85f);
        v = clampf(v * 0.64f, 0.06f, 1.0f);
    } else if (band == 1) {
        h = hue_lerp_deg(h, 8.0f, 0.20f);
        s = clampf(s + 0.08f, 0.0f, 0.85f);
        v = clampf(v * 0.84f, 0.10f, 1.0f);
    } else if (band == 2) {
        v = clampf(v * 1.00f, 0.12f, 1.0f);
    } else {
        h = hue_lerp_deg(h, 42.0f, 0.16f);
        s = clampf(s * 0.82f, 0.0f, 1.0f);
        v = clampf(v * 1.10f, 0.0f, 1.0f);
    }
    float c = v * s;
    float x = c * (1.0f - fabsf(fmodf(h / 60.0f, 2.0f) - 1.0f));
    float m = v - c;
    float rr = 0.0f, gg = 0.0f, bb = 0.0f;
    if (h < 60.0f)       { rr = c; gg = x; bb = 0.0f; }
    else if (h < 120.0f) { rr = x; gg = c; bb = 0.0f; }
    else if (h < 180.0f) { rr = 0.0f; gg = c; bb = x; }
    else if (h < 240.0f) { rr = 0.0f; gg = x; bb = c; }
    else if (h < 300.0f) { rr = x; gg = 0.0f; bb = c; }
    else                 { rr = c; gg = 0.0f; bb = x; }
    return v3(rr + m, gg + m, bb + m);
}

static void* worker_render(void* arg) {
    ff_apply_low_cpu_qos();
    RenderJob* j = (RenderJob*)arg;
    const vec3 ldir = v_norm(v3(-0.55f, 0.78f, 0.45f));
    const vec3 vdir = v_mul(j->fwd, -1.0f);
    const vec3 half_v = v_norm(v_add(ldir, vdir));
    const float eps = 0.0022f;
    const float skip_guard = (j->cache && j->cache->has_volume) ? (4.0f * j->cache->vdiag) : 0.0f;
    const float skip_back  = (j->cache && j->cache->has_volume) ? (2.5f * j->cache->vdiag) : 0.0f;

    for (int32_t ty0 = j->y_start; ty0 < j->y_end; ty0 += 8) {
        int32_t ty1 = ty0 + 8;
        if (ty1 > j->y_end) ty1 = j->y_end;
        for (int32_t tx0 = 0; tx0 < j->W; tx0 += 8) {
            int32_t tx1 = tx0 + 8;
            if (tx1 > j->W) tx1 = j->W;

            if (j->refine_mask) {
                int any_ref = 0;
                int32_t ry0 = ty0 >> 1, ry1 = (ty1 - 1) >> 1;
                int32_t rx0 = tx0 >> 1, rx1 = (tx1 - 1) >> 1;
                for (int32_t ry = ry0; ry <= ry1 && !any_ref; ++ry) {
                    const uint8_t* rrow = j->refine_mask + ry * j->refine_w;
                    for (int32_t rx = rx0; rx <= rx1; ++rx) {
                        if (rrow[rx]) { any_ref = 1; break; }
                    }
                }
                if (!any_ref) continue;
            } else {
                float cpx = (0.5f * ((float)tx0 + (float)(tx1 - 1)) + 0.5f) / (float)j->W - 0.5f;
                float cpy = 0.5f - (0.5f * ((float)ty0 + (float)(ty1 - 1)) + 0.5f) / (float)j->H;
                float hx_px = 0.5f * (float)(tx1 - 1 - tx0) / (float)j->W + 1e-5f;
                float hy_px = 0.5f * (float)(ty1 - 1 - ty0) / (float)j->H + 1e-5f;
                float sx = hx_px * j->ortho_w, sy = hy_px * j->ortho_h;
                vec3 tile_pad = v3(sx * fabsf(j->right.x) + sy * fabsf(j->up.x),
                                   sx * fabsf(j->right.y) + sy * fabsf(j->up.y),
                                   sx * fabsf(j->right.z) + sy * fabsf(j->up.z));
                vec3 c_orig = v_add(j->eye, v_add(v_mul(j->right, cpx * j->ortho_w), v_mul(j->up, cpy * j->ortho_h)));
                float t_tmin = 0.0f, t_tmax = 0.0f;
                int tile_active = ray_aabb(c_orig, j->fwd, v_sub(j->bmin, tile_pad), v_add(j->bmax, tile_pad), &t_tmin, &t_tmax);
                if (tile_active && j->field->tree) {
                    tile_active = may_hit_padded(j->field->tree, c_orig, j->fwd, tile_pad, t_tmax, eps);
                }
                if (!tile_active) {
                    for (int32_t y = ty0; y < ty1; ++y) {
                        int32_t row = y * j->W;
                        for (int32_t x = tx0; x < tx1; ++x) j->depth_buf[row + x] = 1e9f;
                    }
                    continue;
                }
            }

            for (int32_t y = ty0; y < ty1; ++y) {
                float py = 0.5f - ((float)y + 0.5f) / (float)j->H;
                for (int32_t x = tx0; x < tx1; ++x) {
                    if (j->refine_mask && !j->refine_mask[(y >> 1) * j->refine_w + (x >> 1)]) {
                        continue;
                    }
                    int32_t idx = y * j->W + x;
                    float px = ((float)x + 0.5f) / (float)j->W - 0.5f;
                    vec3 orig = v_add(j->eye, v_add(v_mul(j->right, px * j->ortho_w), v_mul(j->up, py * j->ortho_h)));

                    float hit_eps = (j->style == 1 || j->style == 7)
                        ? maxf(eps, 0.22f * minf(j->ortho_w / (float)j->W, j->ortho_h / (float)j->H))
                        : eps;
                    float tmin, tmax;
                    if (!ray_aabb(orig, j->fwd, j->bmin, j->bmax, &tmin, &tmax) ||
                        (j->field->tree && !may_hit(j->field->tree, orig, j->fwd, tmax, hit_eps))) {
                        j->depth_buf[idx] = 1e9f;
                        continue;
                    }

                    float t = tmin;
                    int hit = 0;
                    int32_t hit_mat = 0;
                    vec3 hit_p = orig;
                    float hit_distance = 0;
                    for (int step = 0; step < 72; ++step) {
                        vec3 p = v_add(orig, v_mul(j->fwd, t));
                        if (skip_guard > 0.0f) {
                            float d_est = 0.0f;
                            int ib = 0;
                            if (sample_sparse_sdf(j->cache, p, &d_est, &ib) && d_est > skip_guard) {
                                t += maxf((d_est - skip_back) * 0.65f, hit_eps * 0.75f);
                                if (t > tmax) break;
                                continue;
                            }
                        }
                        int32_t m = 0;
                        float d = query_sdf(p, j->field, &m);
                        if (d <= hit_eps) {
                            hit = 1;
                            hit_mat = m;
                            hit_p = p;
                            hit_distance = d;
                            break;
                        }
                        t += maxf(d * 0.90f, eps * 0.75f);
                        if (t > tmax) break;
                    }

                    if (!hit) {
                        j->depth_buf[idx] = 1e9f;
                        continue;
                    }

                    float d_edge = 0.0f;
                    if (g_dissolve > 0.001f) {
                        float dn = 0.5f + 0.5f * fbm3(v_mul(hit_p, 4.6f), 2);
                        float thr = g_dissolve * 1.12f - clampf(hit_p.y * 0.14f, 0.0f, 0.22f);
                        if (dn < thr) {
                            j->depth_buf[idx] = 1e9f;
                            continue;
                        }
                        if (dn < thr + 0.14f) {
                            d_edge = 1.0f - (dn - thr) / 0.14f;
                        }
                    }

                    j->hit_buf[idx] = 1;
                    j->depth_buf[idx] = t;
                    j->mat_buf[idx] = hit_mat;

                    float curv = 0.0f;
                    vec3 n = calc_normal(hit_p, j->field, hit_distance, &curv);
                    float ao = calc_ao_cached(hit_p, n, j->field, j->cache);
                    float sh = (j->style != 1) ? calc_soft_shadow_cached(hit_p, ldir, j->field, j->cache) : 1.0f;

                    vec3 local_p = hit_p;
                    int32_t dummy_m = 0;
                    query_sdf_local(hit_p, j->field, &dummy_m, &local_p);

                    MatProp mp;
                    eval_mat(local_p, n, hit_mat & 0xffff, curv, &mp);

                    vec3 n_shade = (j->style >= 2) ? mp.bump_n : n;
                    float ao_eff = (j->style >= 2) ? clampf(ao * mp.cavity, 0.14f, 1.0f) : ao;
                    if (j->style == 3) {
                        float em_s = mp.emissive.x + mp.emissive.y + mp.emissive.z;
                        float em_fade = clampf(1.0f - em_s * 0.75f, 0.0f, 1.0f);
                        const float be = 0.028f;
                        vec3 bp = v3(local_p.x * 4.8f, local_p.y * 9.5f, local_p.z * 4.8f);
                        float b0 = fbm3(bp, 2);
                        float bx = fbm3(v_add(bp, v3(be * 4.8f, 0.0f, 0.0f)), 2) - b0;
                        float by = fbm3(v_add(bp, v3(0.0f, be * 9.5f, 0.0f)), 2) - b0;
                        float bz = fbm3(v_add(bp, v3(0.0f, 0.0f, be * 4.8f)), 2) - b0;
                        float b_amp = (0.008f + 0.012f * mp.roughness) * em_fade;
                        n_shade = v_norm(v_add(n_shade, v_mul(v3(bx, by, bz), b_amp / be)));
                    }

                    float ndotl = v_dot(n_shade, ldir);
                    float ndotv = clampf(v_dot(n_shade, vdir), 0.0f, 1.0f);
                    float ndoth = clampf(v_dot(n_shade, half_v), 0.0f, 1.0f);

                    float cel = (ndotl > 0.42f) ? 1.08f : ((ndotl > -0.05f) ? 0.72f : 0.42f);
                    cel = (0.75f * cel + 0.25f * (0.45f + 0.60f * clampf(ndotl * 0.5f + 0.5f, 0.0f, 1.0f))) * (0.45f + 0.55f * sh);

                    float sky_f = 0.14f + 0.12f * clampf(n_shade.y, -0.4f, 1.0f);
                    float gnd_b = clampf(-n_shade.y, 0.0f, 1.0f);

                    float shine = 8.0f + (1.0f - mp.roughness) * 48.0f;
                    float spec = powf(ndoth, shine) * (0.25f + 0.85f * mp.metallic) * sh * mp.specular_gain;
                    float rim = powf(1.0f - ndotv, 2.3f) * (0.35f + 0.65f * clampf(n_shade.y * 0.5f + 0.5f, 0.0f, 1.0f)) * 0.68f * j->rim_gain;

                    float cg = j->contrast_gain;
                    float scr = mp.base.x * mp.metallic + (1.0f - mp.metallic);
                    float scg = mp.base.y * mp.metallic + (1.0f - mp.metallic);
                    float scb = mp.base.z * mp.metallic + (1.0f - mp.metallic);
                    vec3 lit;
                    if (j->style == 1) {
                        // Crisp 4-band per-material hue-shifting pixel clusters + quantized metal glint + upward rim
                        float p_key = ndotl * 0.88f + (ao - 0.65f) * (mp.shading_mode == 1 ? 0.14f : 0.34f);
                        int p_band = (p_key > 0.42f) ? 3 : ((p_key > 0.04f) ? 2 : ((p_key > -0.26f) ? 1 : 0));
                        vec3 ramp = (mp.shading_mode == 1) ? ff_hue_shift_ramp_warm(mp.base, p_band) : ff_hue_shift_ramp(mp.base, p_band);
                        float cav = (mp.shading_mode == 1) ? (0.92f + 0.08f * ao) : ((p_band <= 1) ? (0.82f + 0.18f * ao) : (0.94f + 0.06f * ao));
                        float raw_spec = (mp.shading_mode == 1) ? 0.0f : (powf(ndoth, shine) * (0.30f + 0.85f * mp.metallic) * mp.specular_gain);
                        float pspec = (raw_spec > 0.42f) ? 0.92f : ((raw_spec > 0.22f && mp.metallic > 0.35f) ? 0.46f : 0.0f);
                        float hl_band = (mp.shading_mode == 2 && fabsf(n_shade.y - 0.36f) < 0.22f && ndotl > -0.15f) ? (mp.hair_luster * 0.42f) : 0.0f;
                        float raw_rim = powf(1.0f - ndotv, 2.4f) * clampf(n_shade.y * 0.65f + 0.35f, 0.0f, 1.0f) * j->rim_gain;
                        float prim = (raw_rim > 0.48f) ? 0.52f : 0.0f;
                        lit = v3(
                            ramp.x * cg * cav + scr * pspec + (mp.base.x * 0.45f + 0.55f) * hl_band + mp.rim.x * prim + mp.emissive.x * 1.08f,
                            ramp.y * cg * cav + scg * pspec + (mp.base.y * 0.45f + 0.55f) * hl_band + mp.rim.y * prim + mp.emissive.y * 1.08f,
                            ramp.z * cg * cav + scb * pspec + (mp.base.z * 0.45f + 0.55f) * hl_band + mp.rim.z * prim + mp.emissive.z * 1.08f
                        );
                    } else if (j->style == 2) {
                        // High-contrast Dry Cel / Anime Vector: crisp 3-step bands, boosted sat, hard spec & rim
                        float l_band = ndotl * (0.35f + 0.65f * sh) + mp.ridge * 0.22f;
                        float band_v = (l_band > 0.30f) ? 1.24f : ((l_band > -0.06f) ? 0.84f : 0.38f);
                        float tr = (l_band > 0.30f) ? 1.08f : ((l_band > -0.06f) ? 1.00f : 0.62f);
                        float tg = (l_band > 0.30f) ? 1.03f : ((l_band > -0.06f) ? 0.99f : 0.68f);
                        float tb = (l_band > 0.30f) ? 0.90f : ((l_band > -0.06f) ? 1.02f : 1.18f);
                        float lum = mp.base.x * 0.299f + mp.base.y * 0.587f + mp.base.z * 0.114f;
                        float sr = clampf(lum + (mp.base.x - lum) * 1.24f + mp.ridge * 0.14f, 0.0f, 1.0f);
                        float sg = clampf(lum + (mp.base.y - lum) * 1.24f + mp.ridge * 0.14f, 0.0f, 1.0f);
                        float sb = clampf(lum + (mp.base.z - lum) * 1.24f + mp.ridge * 0.14f, 0.0f, 1.0f);
                        float ao_c = (ao_eff < 0.48f) ? 0.66f : (0.82f + 0.18f * mp.cavity);
                        float c_spec = 0.0f;
                        if (mp.metallic > 0.28f || mp.roughness < 0.35f) {
                            float cut = 0.89f - 0.10f * mp.metallic;
                            if (ndoth > cut && sh > 0.50f) c_spec = (0.55f + 0.55f * mp.metallic) * mp.specular_gain;
                        }
                        float c_rim = ((1.0f - ndotv) > 0.70f && n_shade.y > -0.05f && l_band > -0.12f) ? (0.45f * j->rim_gain) : 0.0f;
                        lit = v3(
                            sr * cg * (band_v * ao_c * tr + sky_f * 0.14f) + scr * c_spec + mp.rim.x * c_rim + mp.emissive.x * 0.90f,
                            sg * cg * (band_v * ao_c * tg + sky_f * 0.16f) + scg * c_spec + mp.rim.y * c_rim + mp.emissive.y * 0.90f,
                            sb * cg * (band_v * ao_c * tb + sky_f * 0.24f) + scb * c_spec + mp.rim.z * c_rim + mp.emissive.z * 0.90f
                        );
                    } else if (j->style == 3) {
                        // Painterly / Hand-painted Impasto: directional brushwork, warm/cool planes, strong AO & edge-wear
                        float wrap = clampf((ndotl + 0.22f) / 1.22f, 0.0f, 1.0f);
                        float dab1 = fbm3(v3(local_p.x * 7.5f, local_p.y * 15.0f, local_p.z * 7.5f), 2);
                        float dab2 = value_noise3(v3(local_p.x * 16.0f, local_p.y * 30.0f, local_p.z * 16.0f));
                        float brush = dab1 * 0.14f + dab2 * 0.05f;
                        float plane = floorf(clampf(wrap + brush * 0.45f, 0.0f, 0.99f) * 5.0f) / 4.0f;
                        float diff = (0.24f + 0.92f * (0.55f * wrap + 0.45f * plane)) * (0.36f + 0.64f * sh);
                        float wc_t = clampf(wrap * sh + brush * 0.25f + mp.ridge * 0.22f - (1.0f - mp.cavity) * 0.30f, 0.0f, 1.0f);
                        float wr = 0.54f + (1.20f - 0.54f) * wc_t;
                        float wg = 0.66f + (1.05f - 0.66f) * wc_t;
                        float wb = 1.06f + (0.82f - 1.06f) * wc_t;
                        float ao_paint = 0.16f + 0.84f * powf(maxf(ao_eff, 1e-5f), 1.85f);
                        float edge_wear = clampf(curv * 2.25f, 0.0f, 0.55f) * (0.32f + 0.68f * mp.metallic) + mp.ridge * 0.28f;
                        float rough_gate = (1.0f - mp.roughness) * (1.0f - mp.roughness);
                        float shine_p = 20.0f + (1.0f - mp.roughness) * 64.0f;
                        float spec_p = powf(ndoth, shine_p) * rough_gate * (0.08f + 0.92f * mp.metallic) * sh * mp.specular_gain;
                        float br = clampf(mp.base.x + edge_wear * 0.52f + brush * 0.10f, 0.0f, 1.0f);
                        float bg = clampf(mp.base.y + edge_wear * 0.46f + brush * 0.06f, 0.0f, 1.0f);
                        float bb = clampf(mp.base.z + edge_wear * 0.34f - brush * 0.08f, 0.0f, 1.0f);
                        lit = v3(
                            br * cg * (diff * ao_paint * wr + sky_f * 0.30f + gnd_b * 0.26f) + scr * spec_p * ao_eff * 0.65f + mp.emissive.x * 0.85f,
                            bg * cg * (diff * ao_paint * wg + sky_f * 0.36f + gnd_b * 0.18f) + scg * spec_p * ao_eff * 0.65f + mp.emissive.y * 0.85f,
                            bb * cg * (diff * ao_paint * wb + sky_f * 0.58f + gnd_b * 0.12f) + scb * spec_p * ao_eff * 0.65f + mp.emissive.z * 0.85f
                        );
                    } else if (j->style == 4) {
                        // Matte Clay / Toy Diorama: bright studio softbox, pastel matte lift, zero spec/rim/outline, deep plush AO
                        float wrap = clampf((ndotl + 0.58f) / 1.58f, 0.0f, 1.0f);
                        float diff = (0.44f + 0.68f * wrap) * (0.50f + 0.50f * sh);
                        float ao_clay = powf(maxf(ao_eff, 1e-5f), 1.70f);
                        float grain = value_noise3(v_mul(local_p, 38.0f)) * 0.026f;
                        float avg = (mp.base.x + mp.base.y + mp.base.z) * 0.3333f;
                        float dr = mp.base.x * 0.78f + avg * 0.22f;
                        float dg = mp.base.y * 0.78f + avg * 0.22f;
                        float db = mp.base.z * 0.78f + avg * 0.22f;
                        float mr = clampf(dr * 0.74f + 0.24f + grain, 0.0f, 1.0f);
                        float mg = clampf(dg * 0.74f + 0.23f + grain, 0.0f, 1.0f);
                        float mb = clampf(db * 0.74f + 0.21f + grain, 0.0f, 1.0f);
                        lit = v3(
                            mr * (diff * ao_clay * 1.08f + (sky_f * 0.48f + gnd_b * 0.30f) * ao_clay) + mp.emissive.x * 0.35f,
                            mg * (diff * ao_clay * 1.04f + (sky_f * 0.48f + gnd_b * 0.26f) * ao_clay) + mp.emissive.y * 0.35f,
                            mb * (diff * ao_clay * 0.98f + (sky_f * 0.52f + gnd_b * 0.22f) * ao_clay) + mp.emissive.z * 0.35f
                        );
                    } else if (j->style == 5) {
                        // Dark Comic / Mignola Ink: crushed pure-black shadow shapes + bold cross-hatching + gritty comic palette
                        float l_ink = ndotl * (0.30f + 0.70f * sh) + mp.ridge * 0.16f;
                        float shade = clampf(l_ink * 0.5f + 0.5f, 0.0f, 1.0f) * (0.28f + 0.72f * ao_eff);
                        float lum = mp.base.x * 0.299f + mp.base.y * 0.587f + mp.base.z * 0.114f;
                        float gr = clampf((lum + (mp.base.x - lum) * 0.62f) * 1.15f + 0.04f + mp.ridge * 0.12f, 0.0f, 1.0f);
                        float gg = clampf((lum + (mp.base.y - lum) * 0.62f) * 1.12f + 0.03f + mp.ridge * 0.12f, 0.0f, 1.0f);
                        float gb = clampf((lum + (mp.base.z - lum) * 0.62f) * 1.06f + 0.02f + mp.ridge * 0.12f, 0.0f, 1.0f);
                        float band = (shade > 0.64f) ? 1.28f : ((shade > 0.42f) ? 0.84f : 0.0f);
                        float s_px = maxf((float)j->W / 512.0f, 0.5f);
                        float h1 = fmodf(((float)x + (float)y) / s_px, 7.0f);
                        float h2 = fmodf(((float)x - (float)y + (float)j->H * 2.0f) / s_px, 7.0f);
                        float hatch = 1.0f;
                        if (shade < 0.66f && h1 < 2.4f) hatch = 0.0f;
                        if (shade < 0.50f && h2 < 2.2f) hatch = 0.0f;
                        if (l_ink < 0.02f || ao_eff < 0.40f || shade < 0.42f) hatch = 0.0f;
                        float i_spec = (mp.metallic > 0.35f && ndoth > 0.90f && sh > 0.55f) ? (0.85f * mp.specular_gain) : 0.0f;
                        lit = v3(
                            0.03f * (1.0f - hatch) + (gr * cg * band * 1.06f) * hatch + scr * i_spec + mp.emissive.x * 0.75f,
                            0.03f * (1.0f - hatch) + (gg * cg * band * 1.00f) * hatch + scg * i_spec + mp.emissive.y * 0.75f,
                            0.05f * (1.0f - hatch) + (gb * cg * band * 0.90f) * hatch + scb * i_spec + mp.emissive.z * 0.75f
                        );
                    } else if (j->style == 6) {
                        // Watercolor / Paper Illustration: luminous high-key wash, wet pigment granulation, bold edge pooling, paper tooth
                        float wt = clampf(ndotl * 0.5f + 0.5f, 0.0f, 1.0f);
                        float diff = (0.58f + 0.44f * wt) * (0.64f + 0.36f * sh);
                        float wr = 0.82f + (1.12f - 0.82f) * wt;
                        float wg = 0.88f + (1.06f - 0.88f) * wt;
                        float wb = 1.12f + (0.94f - 1.12f) * wt;
                        float gran = fbm3(v_mul(local_p, 6.2f), 2) * 0.16f;
                        float ps = 210.0f / maxf((float)j->W, 1.0f);
                        float paper = value_noise3(v3((float)x * ps, (float)y * ps, 1.7f)) * 0.095f;
                        float pool = powf(maxf(1.0f - ndotv, 0.0f), 1.75f);
                        float sr = clampf(mp.base.x * 0.66f + 0.96f * 0.34f + gran + paper, 0.0f, 1.0f);
                        float sg = clampf(mp.base.y * 0.66f + 0.94f * 0.34f + gran * 0.9f + paper, 0.0f, 1.0f);
                        float sb = clampf(mp.base.z * 0.66f + 0.88f * 0.34f - gran * 0.4f + paper, 0.0f, 1.0f);
                        float ao_wc = 0.62f + 0.38f * ao_eff;
                        float p_fac = 1.0f - 0.54f * pool;
                        lit = v3(
                            sr * (diff * ao_wc * wr + 0.10f) * p_fac + mp.emissive.x * 0.45f,
                            sg * (diff * ao_wc * wg + 0.10f) * p_fac + mp.emissive.y * 0.45f,
                            sb * (diff * ao_wc * wb + 0.12f) * p_fac + mp.emissive.z * 0.45f
                        );
                    } else if (j->style == 7) {
                        // HD-2D (Octopath-grade): crisp 4-band hue-shifted clusters, quantized metal-only spec, upward rim, selective bloom
                        float h_l = ndotl * (0.42f + 0.58f * sh) + mp.ridge * 0.16f + (ao_eff - 0.68f) * (mp.shading_mode == 1 ? 0.12f : 0.26f);
                        int h_band = (h_l > 0.38f) ? 3 : ((h_l > 0.04f) ? 2 : ((h_l > -0.24f) ? 1 : 0));
                        vec3 ramp = (mp.shading_mode == 1) ? ff_hue_shift_ramp_warm(mp.base, h_band) : ff_hue_shift_ramp(mp.base, h_band);
                        float cav = (mp.shading_mode == 1) ? (0.92f + 0.08f * ao_eff) : ((h_band <= 1) ? (0.80f + 0.20f * ao_eff) : (0.94f + 0.06f * ao_eff));
                        float raw_spec = (mp.shading_mode == 1) ? 0.0f : ((mp.metallic > 0.40f)
                            ? (powf(maxf(ndoth, 0.0f), 18.0f + (1.0f - mp.roughness) * 32.0f) * (mp.metallic - 0.32f) * 0.85f * sh * mp.specular_gain)
                            : 0.0f);
                        float h_spec = (raw_spec > 0.36f) ? 0.80f : ((raw_spec > 0.18f) ? 0.38f : 0.0f);
                        float hl_band = (mp.shading_mode == 2 && fabsf(n_shade.y - 0.36f) < 0.22f && ndotl > -0.15f) ? (mp.hair_luster * 0.42f) : 0.0f;
                        float raw_rim = powf(maxf(1.0f - ndotv, 0.0f), 2.5f) * clampf(n_shade.y * 0.70f + 0.30f, 0.0f, 1.0f) * j->rim_gain;
                        float h_rim = (raw_rim > 0.45f) ? 0.44f : 0.0f;
                        lit = v3(
                            ramp.x * cg * cav + scr * h_spec + (mp.base.x * 0.45f + 0.55f) * hl_band + mp.rim.x * h_rim + mp.emissive.x * 1.15f,
                            ramp.y * cg * cav + scg * h_spec + (mp.base.y * 0.45f + 0.55f) * hl_band + mp.rim.y * h_rim + mp.emissive.y * 1.15f,
                            ramp.z * cg * cav + scb * h_spec + (mp.base.z * 0.45f + 0.55f) * hl_band + mp.rim.z * h_rim + mp.emissive.z * 1.15f
                        );
                    } else {
                        lit = v3(
                            mp.base.x * cg * (cel * ao + sky_f * 0.45f + gnd_b * 0.22f) + scr * spec * ao * 0.75f + mp.rim.x * rim + mp.emissive.x,
                            mp.base.y * cg * (cel * ao + sky_f * 0.58f + gnd_b * 0.14f) + scg * spec * ao * 0.75f + mp.rim.y * rim + mp.emissive.y,
                            mp.base.z * cg * (cel * ao + sky_f * 0.90f + gnd_b * 0.10f) + scb * spec * ao * 0.75f + mp.rim.z * rim + mp.emissive.z
                        );
                    }

                    lit.x = lit.x / (1.0f + 0.35f * maxf(lit.x - 0.85f, 0.0f));
                    lit.y = lit.y / (1.0f + 0.35f * maxf(lit.y - 0.85f, 0.0f));
                    lit.z = lit.z / (1.0f + 0.35f * maxf(lit.z - 0.85f, 0.0f));

                    if (d_edge > 0.001f) {
                        lit.x = lit.x * (1.0f - d_edge) + 1.00f * d_edge;
                        lit.y = lit.y * (1.0f - d_edge) + 0.84f * d_edge;
                        lit.z = lit.z * (1.0f - d_edge) + 0.42f * d_edge;
                    }
                    if (g_hit_flash > 0.001f) {
                        float hf = clampf(g_hit_flash, 0.0f, 0.92f);
                        lit.x = lit.x * (1.0f - hf) + 1.00f * hf;
                        lit.y = lit.y * (1.0f - hf) + 0.96f * hf;
                        lit.z = lit.z * (1.0f - hf) + 0.92f * hf;
                    }

                    j->raw_rgb[idx * 3 + 0] = (uint8_t)clampf(lit.x * 255.0f, 0.0f, 255.0f);
                    j->raw_rgb[idx * 3 + 1] = (uint8_t)clampf(lit.y * 255.0f, 0.0f, 255.0f);
                    j->raw_rgb[idx * 3 + 2] = (uint8_t)clampf(lit.z * 255.0f, 0.0f, 255.0f);
                    j->raw_alpha[idx] = 255;

                    if (j->normal_buf) {
                        vec3 n_out = (j->style >= 2) ? v_norm(v_add(v_mul(n, 0.55f), v_mul(mp.bump_n, 0.45f))) : n;
                        vec3 vn = v_norm(v3(v_dot(n_out, j->right), v_dot(n_out, j->up), v_dot(n_out, vdir)));
                        j->normal_buf[idx * 3 + 0] = vn.x;
                        j->normal_buf[idx * 3 + 1] = vn.y;
                        j->normal_buf[idx * 3 + 2] = vn.z;
                    }
                    if (j->albedo_buf) {
                        float ar = clampf((mp.base.x * cg + mp.emissive.x * 0.45f) * 0.92f, 0.0f, 1.0f);
                        float ag = clampf((mp.base.y * cg + mp.emissive.y * 0.45f) * 0.92f, 0.0f, 1.0f);
                        float ab = clampf((mp.base.z * cg + mp.emissive.z * 0.45f) * 0.92f, 0.0f, 1.0f);
                        j->albedo_buf[idx * 4 + 0] = (uint8_t)(ar * 255.0f);
                        j->albedo_buf[idx * 4 + 1] = (uint8_t)(ag * 255.0f);
                        j->albedo_buf[idx * 4 + 2] = (uint8_t)(ab * 255.0f);
                        j->albedo_buf[idx * 4 + 3] = 255;
                    }

                    if (j->em_buf) {
                        float ex = mp.emissive.x * 0.42f + d_edge * 0.85f;
                        float ey = mp.emissive.y * 0.42f + d_edge * 0.65f;
                        float ez = mp.emissive.z * 0.42f + d_edge * 0.25f;
                        j->em_buf[idx * 3 + 0] = clampf(ex, 0.0f, 1.0f);
                        j->em_buf[idx * 3 + 1] = clampf(ey, 0.0f, 1.0f);
                        j->em_buf[idx * 3 + 2] = clampf(ez, 0.0f, 1.0f);
                    }
                }
            }
        }
    }
    return NULL;
}

static void dispatch_render_workers(
    const DistanceField* field_ptr, const FFFieldCache* cache,
    vec3 eye, vec3 right, vec3 up, vec3 fwd, float ow, float oh,
    int32_t W, int32_t H, vec3 bmin, vec3 bmax,
    float contrast_gain, float rim_gain, int32_t style,
    const uint8_t* refine_mask, int32_t refine_w,
    uint8_t* raw_rgb, uint8_t* raw_a, float* depth_hi, int32_t* mat_hi,
    uint8_t* hit_hi, float* em_hi, float* normal_hi, uint8_t* albedo_hi,
    int32_t n_threads
) {
    pthread_t th[10];
    RenderJob jobs[10];
    int32_t rows = (H + n_threads - 1) / n_threads;
    int used = 0;
    for (int t = 0; t < n_threads; ++t) {
        int32_t ys = t * rows;
        if (ys >= H) break;
        int32_t ye = ys + rows;
        if (ye > H) ye = H;
        jobs[used] = (RenderJob){
            field_ptr, cache, eye, right, up, fwd, ow, oh, W, H, bmin, bmax,
            contrast_gain, rim_gain, style, refine_mask, refine_w,
            raw_rgb, raw_a, depth_hi, mat_hi, hit_hi, em_hi, normal_hi, albedo_hi, ys, ye
        };
        if (n_threads == 1) {
            worker_render(&jobs[used]);
            used = 1;
            break;
        }
        if (pthread_create(&th[used], NULL, worker_render, &jobs[used]) == 0) used++;
        else worker_render(&jobs[used]);
    }
    if (n_threads > 1) {
        for (int t = 0; t < used; ++t) pthread_join(th[t], NULL);
    }
}

static inline float smoothstepf(float e0, float e1, float x) {
    float t = clampf((x - e0) / maxf(e1 - e0, 1e-5f), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

typedef struct {
    const DistanceField* field;
    const FFFieldCache* cache;
    vec3 eye, right, up, fwd;
    float ortho_w, ortho_h;
    int32_t W, H;
    int32_t W_out, H_out, ssaa;
    vec3 bmin, bmax;
    vec3 vmin, vmax;
    FFVolumetricAura aura;
    uint8_t* raw_rgb;
    uint8_t* raw_a;
    const float* depth_hi;
    const uint8_t* hit_hi;
    float* em_hi;
    int32_t y_start, y_end;
} VolAuraJob;

static inline float vol_sample_sdf(vec3 p, const DistanceField* f, const FFFieldCache* c) {
    if (c && c->has_volume) {
        float d = 0.0f;
        int ib = 0;
        if (sample_sparse_sdf(c, p, &d, &ib)) return d;
    }
    return query_sdf(p, f, NULL);
}

static void* worker_volumetric_aura(void* arg) {
    ff_apply_low_cpu_qos();
    VolAuraJob* j = (VolAuraJob*)arg;
    const FFVolumetricAura a = j->aura;
    const float thick = maxf(a.thickness, 0.04f);
    const float rise = maxf(a.rise, 0.08f);
    const float sc = maxf(a.scale, 1.0f);
    const float inten = maxf(a.intensity, 0.1f);
    const float span_y = maxf(j->bmax.y - j->bmin.y, 0.5f);
    const float tau = 6.2831853f * a.phase;
    float pA = fmodf(a.phase, 1.0f);
    if (pA < 0.0f) pA += 1.0f;
    float pB = fmodf(pA + 0.5f, 1.0f);
    float wA = 1.0f - fabsf(2.0f * pA - 1.0f);
    float wB = 1.0f - wA;
    const float scroll = 2.6f;
    const int N_SLICE = 28;
    const int32_t ss = j->ssaa > 1 ? j->ssaa : 1;
    const float early_d0 = thick * 2.1f + rise * 0.95f + 0.14f;

    for (int32_t y = j->y_start; y < j->y_end; ++y) {
        float py = 0.5f - ((float)y + 0.5f) / (float)j->H_out;
        for (int32_t x = 0; x < j->W_out; ++x) {
            float px = ((float)x + 0.5f) / (float)j->W_out - 0.5f;
            vec3 orig = v_add(j->eye, v_add(v_mul(j->right, px * j->ortho_w), v_mul(j->up, py * j->ortho_h)));

            float tmin, tmax;
            if (!ray_aabb(orig, j->fwd, j->vmin, j->vmax, &tmin, &tmax)) continue;
            float min_depth = 1e9f;
            for (int32_t dy = 0; dy < ss; ++dy) {
                int32_t row_hi = (y * ss + dy) * j->W;
                for (int32_t dx = 0; dx < ss; ++dx) {
                    float dd = j->depth_hi[row_hi + (x * ss + dx)];
                    if (dd < min_depth) min_depth = dd;
                }
            }
            float t1 = minf(tmax, min_depth);
            if (t1 <= tmin + 1e-4f) continue;

            float dt = (t1 - tmin) / (float)N_SLICE;
            uint32_t h = (uint32_t)(x * 73856093u) ^ (uint32_t)(y * 19349663u);
            h ^= h >> 13;
            h *= 0x5bd1e995u;
            h ^= h >> 15;
            float jitter = ((float)(h & 1023u) / 1023.0f - 0.5f) * dt;

            float ar = 0.0f, ag = 0.0f, ab = 0.0f, aa = 0.0f;
            for (int s = 0; s < N_SLICE; ++s) {
                float ts = tmin + ((float)s + 0.5f) * dt + jitter;
                if (ts < tmin || ts > t1) continue;
                vec3 p = v_add(orig, v_mul(j->fwd, ts));

                float y_base = smoothstepf(j->bmin.y + 0.05f, j->bmin.y + 0.24f, p.y);
                if (y_base < 0.01f) continue;

                float d0 = vol_sample_sdf(p, j->field, j->cache);
                if (d0 > early_d0) continue;
                float sway_x = sinf(p.y * 4.5f - tau) * 0.048f + cosf(p.z * 3.8f - tau) * 0.022f;
                float sway_z = cosf(p.y * 4.5f - tau) * 0.048f + sinf(p.x * 3.8f - tau) * 0.022f;
                float d1 = vol_sample_sdf(v3(p.x - sway_x, p.y - rise * 0.44f, p.z - sway_z), j->field, j->cache);
                float d2 = vol_sample_sdf(v3(p.x - sway_x * 1.65f, p.y - rise * 0.90f, p.z - sway_z * 1.65f), j->field, j->cache);
                float d_plume = minf(d0, minf(d1 + thick * 0.28f, d2 + thick * 0.68f));
                if (d_plume > thick * 2.1f) continue;

                vec3 qA = v3(p.x * sc, p.y * sc * 0.55f - pA * scroll, p.z * sc);
                vec3 qB = v3(p.x * sc + 13.7f, p.y * sc * 0.55f - pB * scroll, p.z * sc + 7.3f);
                float turb = fbm3(qA, 3) * wA + fbm3(qB, 3) * wB;

                float h_norm = clampf((p.y - j->bmin.y) / span_y, 0.0f, 1.35f);
                float upper_boost = 0.68f + 0.55f * clampf(h_norm, 0.0f, 1.0f);
                float shell_r = thick * (0.85f + 0.45f * clampf(h_norm, 0.0f, 1.0f));
                float u = d_plume / maxf(shell_r, 0.02f);
                float fire_field = (1.0f - u) + turb * 0.92f;
                float dens = smoothstepf(0.12f, 0.78f, fire_field) * y_base * upper_boost;
                if (dens < 0.004f) continue;

                float step_a = clampf(dens * dt * 5.2f * inten, 0.0f, 0.88f);
                float heat = clampf((1.0f - u * 0.85f) * 0.72f + turb * 0.48f + (1.0f - clampf(h_norm, 0.0f, 1.0f)) * 0.16f, 0.0f, 1.0f);
                float cr, cg, cb;
                if (heat < 0.5f) {
                    float t = heat * 2.0f;
                    cr = a.outer[0] + (a.mid[0] - a.outer[0]) * t;
                    cg = a.outer[1] + (a.mid[1] - a.outer[1]) * t;
                    cb = a.outer[2] + (a.mid[2] - a.outer[2]) * t;
                } else {
                    float t = (heat - 0.5f) * 2.0f;
                    cr = a.mid[0] + (a.inner[0] - a.mid[0]) * t;
                    cg = a.mid[1] + (a.inner[1] - a.mid[1]) * t;
                    cb = a.mid[2] + (a.inner[2] - a.mid[2]) * t;
                }

                float tr = 1.0f - aa;
                ar += tr * cr * step_a;
                ag += tr * cg * step_a;
                ab += tr * cb * step_a;
                aa += tr * step_a;
                if (aa > 0.97f) break;
            }

            if (aa > 0.01f) {
                float inv_a = 1.0f / maxf(aa, 0.08f);
                float fr = clampf(ar * inv_a * inten, 0.0f, 1.35f);
                float fg = clampf(ag * inv_a * inten, 0.0f, 1.25f);
                float fb = clampf(ab * inv_a * inten, 0.0f, 1.10f);
                fr = fr / (1.0f + 0.28f * maxf(fr - 0.88f, 0.0f));
                fg = fg / (1.0f + 0.28f * maxf(fg - 0.88f, 0.0f));
                fb = fb / (1.0f + 0.28f * maxf(fb - 0.88f, 0.0f));

                for (int32_t dy = 0; dy < ss; ++dy) {
                    int32_t row_hi = (y * ss + dy) * j->W;
                    for (int32_t dx = 0; dx < ss; ++dx) {
                        int32_t sidx = row_hi + (x * ss + dx);
                        if (j->hit_hi[sidx]) {
                            float fa = clampf(aa * a.front_opacity, 0.0f, 0.62f);
                            float br = (float)j->raw_rgb[sidx * 3 + 0] / 255.0f;
                            float bg = (float)j->raw_rgb[sidx * 3 + 1] / 255.0f;
                            float bb = (float)j->raw_rgb[sidx * 3 + 2] / 255.0f;
                            float nr = clampf(br * (1.0f - fa * 0.35f) + fr * fa, 0.0f, 1.0f);
                            float ng = clampf(bg * (1.0f - fa * 0.35f) + fg * fa, 0.0f, 1.0f);
                            float nb = clampf(bb * (1.0f - fa * 0.35f) + fb * fa, 0.0f, 1.0f);
                            j->raw_rgb[sidx * 3 + 0] = (uint8_t)(nr * 255.0f);
                            j->raw_rgb[sidx * 3 + 1] = (uint8_t)(ng * 255.0f);
                            j->raw_rgb[sidx * 3 + 2] = (uint8_t)(nb * 255.0f);
                            if (j->em_hi) {
                                j->em_hi[sidx * 3 + 0] = clampf(j->em_hi[sidx * 3 + 0] + fr * fa * 0.38f, 0.0f, 1.0f);
                                j->em_hi[sidx * 3 + 1] = clampf(j->em_hi[sidx * 3 + 1] + fg * fa * 0.38f, 0.0f, 1.0f);
                                j->em_hi[sidx * 3 + 2] = clampf(j->em_hi[sidx * 3 + 2] + fb * fa * 0.38f, 0.0f, 1.0f);
                            }
                        } else {
                            float fa = clampf(aa * 1.15f, 0.0f, 0.98f);
                            j->raw_rgb[sidx * 3 + 0] = (uint8_t)clampf(fr * 255.0f, 0.0f, 255.0f);
                            j->raw_rgb[sidx * 3 + 1] = (uint8_t)clampf(fg * 255.0f, 0.0f, 255.0f);
                            j->raw_rgb[sidx * 3 + 2] = (uint8_t)clampf(fb * 255.0f, 0.0f, 255.0f);
                            j->raw_a[sidx] = (uint8_t)clampf(fa * 255.0f, 0.0f, 255.0f);
                            if (j->em_hi) {
                                j->em_hi[sidx * 3 + 0] = clampf(fr * fa * 0.65f, 0.0f, 1.0f);
                                j->em_hi[sidx * 3 + 1] = clampf(fg * fa * 0.65f, 0.0f, 1.0f);
                                j->em_hi[sidx * 3 + 2] = clampf(fb * fa * 0.65f, 0.0f, 1.0f);
                            }
                        }
                    }
                }
            }
        }
    }
    return NULL;
}

static void dispatch_volumetric_aura(
    const DistanceField* field_ptr, const FFFieldCache* cache,
    vec3 eye, vec3 right, vec3 up, vec3 fwd, float ow, float oh,
    int32_t W, int32_t H, int32_t W_out, int32_t H_out, int32_t ssaa,
    vec3 bmin, vec3 bmax, const FFVolumetricAura* aura,
    uint8_t* raw_rgb, uint8_t* raw_a, const float* depth_hi,
    const uint8_t* hit_hi, float* em_hi, int32_t n_threads
) {
    if (!aura || !aura->enabled) return;
    float pad_xz = aura->thickness + 0.22f;
    float pad_up = aura->rise + aura->thickness + 0.16f;
    vec3 vmin = v3(bmin.x - pad_xz, bmin.y - 0.01f, bmin.z - pad_xz);
    vec3 vmax = v3(bmax.x + pad_xz, bmax.y + pad_up, bmax.z + pad_xz);

    pthread_t th[10];
    VolAuraJob jobs[10];
    int32_t rows = (H_out + n_threads - 1) / n_threads;
    int used = 0;
    for (int t = 0; t < n_threads; ++t) {
        int32_t ys = t * rows;
        if (ys >= H_out) break;
        int32_t ye = ys + rows;
        if (ye > H_out) ye = H_out;
        jobs[used] = (VolAuraJob){
            field_ptr, cache, eye, right, up, fwd, ow, oh, W, H, W_out, H_out, ssaa,
            bmin, bmax, vmin, vmax, *aura, raw_rgb, raw_a, depth_hi, hit_hi, em_hi, ys, ye
        };
        if (n_threads == 1) {
            worker_volumetric_aura(&jobs[used]);
            used = 1;
            break;
        }
        if (pthread_create(&th[used], NULL, worker_volumetric_aura, &jobs[used]) == 0) used++;
        else worker_volumetric_aura(&jobs[used]);
    }
    if (n_threads > 1) {
        for (int t = 0; t < used; ++t) pthread_join(th[t], NULL);
    }
}

// Orphan 1px pixel despeckle: removes isolated single-pixel noise inside solid clusters while preserving 2px+ features & 1px thin geometry
static void pix_despeckle_raw(uint8_t* raw_rgb, const uint8_t* hit_hi, const int32_t* mat_hi, const float* em_hi, int W, int H) {
    if (!raw_rgb || !hit_hi || !mat_hi || W < 3 || H < 3) return;
    size_t N = (size_t)W * (size_t)H;
    uint8_t* src = (uint8_t*)malloc(N * 3);
    if (!src) return;
    memcpy(src, raw_rgb, N * 3);
    const int ox[4] = {0, 0, -1, 1};
    const int oy[4] = {-1, 1, 0, 0};
    for (int y = 1; y < H - 1; ++y) {
        for (int x = 1; x < W - 1; ++x) {
            size_t idx = (size_t)y * (size_t)W + (size_t)x;
            if (!hit_hi[idx]) continue;
            if (em_hi && (em_hi[idx*3] + em_hi[idx*3+1] + em_hi[idx*3+2]) > 0.45f) continue;
            int hit_n = 0;
            int similar = 0;
            size_t same_mat[4];
            int n_same = 0;
            int r0 = (int)src[idx*3+0], g0 = (int)src[idx*3+1], b0 = (int)src[idx*3+2];
            int32_t m0 = mat_hi[idx] & 0xffff;
            for (int k = 0; k < 4; ++k) {
                size_t nidx = (size_t)(y + oy[k]) * (size_t)W + (size_t)(x + ox[k]);
                if (!hit_hi[nidx]) continue;
                hit_n++;
                int diff = abs((int)src[nidx*3+0] - r0) + abs((int)src[nidx*3+1] - g0) + abs((int)src[nidx*3+2] - b0);
                if (diff <= 36) { similar = 1; break; }
                if ((mat_hi[nidx] & 0xffff) == m0) same_mat[n_same++] = nidx;
            }
            if (hit_n < 3 || similar || n_same < 2) continue;
            int snapped = 0;
            for (int a = 0; a < n_same && !snapped; ++a) {
                for (int b = a + 1; b < n_same; ++b) {
                    size_t ia = same_mat[a], ib = same_mat[b];
                    int pd = abs((int)src[ia*3+0] - (int)src[ib*3+0])
                           + abs((int)src[ia*3+1] - (int)src[ib*3+1])
                           + abs((int)src[ia*3+2] - (int)src[ib*3+2]);
                    if (pd <= 40) {
                        raw_rgb[idx*3+0] = (uint8_t)(((int)src[ia*3+0] + (int)src[ib*3+0]) / 2);
                        raw_rgb[idx*3+1] = (uint8_t)(((int)src[ia*3+1] + (int)src[ib*3+1]) / 2);
                        raw_rgb[idx*3+2] = (uint8_t)(((int)src[ia*3+2] + (int)src[ib*3+2]) / 2);
                        snapped = 1;
                        break;
                    }
                }
            }
        }
    }
    free(src);
}

// Remove isolated 1px silhouette warts protruding from flat/smooth walls while preserving thin tips (antlers, swords, ears)
static void pix_clean_silhouette_warts(uint8_t* hit_hi, const float* em_hi, int W, int H) {
    if (!hit_hi || W < 3 || H < 3) return;
    size_t N = (size_t)W * (size_t)H;
    uint8_t* snap = (uint8_t*)malloc(N);
    if (!snap) return;
    memcpy(snap, hit_hi, N);
    const int ox[4] = {0, 0, -1, 1};
    const int oy[4] = {-1, 1, 0, 0};
    for (int y = 1; y < H - 1; ++y) {
        for (int x = 1; x < W - 1; ++x) {
            size_t idx = (size_t)y * (size_t)W + (size_t)x;
            if (!snap[idx]) continue;
            if (em_hi && (em_hi[idx*3] + em_hi[idx*3+1] + em_hi[idx*3+2]) > 0.45f) continue;
            int hit_n = 0, dir = -1;
            for (int k = 0; k < 4; ++k) {
                if (snap[(size_t)(y + oy[k]) * (size_t)W + (size_t)(x + ox[k])]) { hit_n++; dir = k; }
            }
            if (hit_n != 1) continue;
            int nx = x + ox[dir], ny = y + oy[dir];
            if (nx <= 0 || nx >= W - 1 || ny <= 0 || ny >= H - 1) continue;
            // Perpendicular neighbors of (nx, ny) must both be hit (meaning it's a solid wall, not a thin tip)
            int px1 = nx + oy[dir], py1 = ny + ox[dir];
            int px2 = nx - oy[dir], py2 = ny - ox[dir];
            if (snap[(size_t)py1 * (size_t)W + (size_t)px1] && snap[(size_t)py2 * (size_t)W + (size_t)px2]) {
                // Also ensure diagonal neighbors on the protruding side are empty
                int d1x = x + oy[dir], d1y = y + ox[dir];
                int d2x = x - oy[dir], d2y = y - ox[dir];
                if (!snap[(size_t)d1y * (size_t)W + (size_t)d1x] && !snap[(size_t)d2y * (size_t)W + (size_t)d2x]) {
                    hit_hi[idx] = 0;
                }
            }
        }
    }
    free(snap);
}

// Thin 2px L-shaped doubles on internal crease lines down to crisp 1px hand-inked linework
static void pix_thin_crease_mask(uint8_t* mask, int W, int H) {
    if (!mask || W < 3 || H < 3) return;
    size_t N = (size_t)W * (size_t)H;
    uint8_t* src = (uint8_t*)malloc(N);
    if (!src) return;
    memcpy(src, mask, N);
    for (int y = 1; y < H - 1; ++y) {
        for (int x = 1; x < W - 1; ++x) {
            size_t idx = (size_t)y * (size_t)W + (size_t)x;
            if (!src[idx]) continue;
            uint8_t up = src[(size_t)(y-1)*W + x];
            uint8_t dn = src[(size_t)(y+1)*W + x];
            uint8_t lt = src[(size_t)y*W + (x-1)];
            uint8_t rt = src[(size_t)y*W + (x+1)];
            uint8_t ul = src[(size_t)(y-1)*W + (x-1)];
            uint8_t ur = src[(size_t)(y-1)*W + (x+1)];
            uint8_t dl = src[(size_t)(y+1)*W + (x-1)];
            uint8_t dr = src[(size_t)(y+1)*W + (x+1)];
            int is_double = (up && rt && !dl) || (up && lt && !dr) || (dn && rt && !ul) || (dn && lt && !ur);
            if (is_double) mask[idx] = 0;
        }
    }
    free(src);
}

typedef struct { uint8_t r, g, b; int count; } FFHistEntry;
typedef struct { int start, end; int count; float score; int split_axis; } FFMedBox;

// Deterministic per-sprite Median-Cut + 2-iter weighted K-Means palette convergence (24-28 cohesive colors, protects emissive)
static void pix_auto_palette_quantize(uint8_t* rgb_buf, int stride, const uint8_t* hit_hi, const float* em_hi, int W, int H, int max_colors) {
    if (!rgb_buf || !hit_hi || max_colors < 4 || max_colors > 64) return;
    // 5-bit per channel histogram (32768 buckets) -> fast & deterministic
    int* hist = (int*)calloc(32768, sizeof(int));
    if (!hist) return;
    size_t N = (size_t)W * (size_t)H;
    int unique = 0;
    for (size_t i = 0; i < N; ++i) {
        if (!hit_hi[i]) continue;
        if (em_hi && (em_hi[i*3] + em_hi[i*3+1] + em_hi[i*3+2]) > 0.55f) continue;
        int r = rgb_buf[i*stride+0] >> 3;
        int g = rgb_buf[i*stride+1] >> 3;
        int b = rgb_buf[i*stride+2] >> 3;
        int key = (r << 10) | (g << 5) | b;
        if (hist[key] == 0) unique++;
        hist[key]++;
    }
    if (unique <= max_colors) { free(hist); return; }

    FFHistEntry* entries = (FFHistEntry*)malloc((size_t)unique * sizeof(FFHistEntry));
    if (!entries) { free(hist); return; }
    int n_ent = 0;
    for (int key = 0; key < 32768; ++key) {
        if (hist[key] > 0) {
            entries[n_ent].r = (uint8_t)(((key >> 10) & 31) * 8 + 4);
            entries[n_ent].g = (uint8_t)(((key >> 5) & 31) * 8 + 4);
            entries[n_ent].b = (uint8_t)((key & 31) * 8 + 4);
            entries[n_ent].count = hist[key];
            n_ent++;
        }
    }
    free(hist);

    FFMedBox boxes[64];
    int n_boxes = 1;
    boxes[0].start = 0; boxes[0].end = n_ent;

    // Helper lambda-equivalent: compute box stats
    for (int iter = 0; iter < max_colors - 1; ++iter) {
        int best_b = -1;
        float best_score = -1.0f;
        for (int b = 0; b < n_boxes; ++b) {
            if (boxes[b].end - boxes[b].start <= 1) continue;
            int r0 = 255, r1 = 0, g0 = 255, g1 = 0, b0 = 255, b1 = 0, cnt = 0;
            for (int i = boxes[b].start; i < boxes[b].end; ++i) {
                if (entries[i].r < r0) r0 = entries[i].r;
                if (entries[i].r > r1) r1 = entries[i].r;
                if (entries[i].g < g0) g0 = entries[i].g;
                if (entries[i].g > g1) g1 = entries[i].g;
                if (entries[i].b < b0) b0 = entries[i].b;
                if (entries[i].b > b1) b1 = entries[i].b;
                cnt += entries[i].count;
            }
            int dr = (r1 - r0) * 2, dg = (g1 - g0) * 3, db = (b1 - b0) * 2;
            int axis = 0, max_d = dr;
            if (dg > max_d) { max_d = dg; axis = 1; }
            if (db > max_d) { max_d = db; axis = 2; }
            float sc = (float)max_d * sqrtf((float)cnt);
            boxes[b].count = cnt;
            boxes[b].split_axis = axis;
            boxes[b].score = sc;
            if (sc > best_score && max_d > 0) { best_score = sc; best_b = b; }
        }
        if (best_b < 0) break;

        int st = boxes[best_b].start, en = boxes[best_b].end, ax = boxes[best_b].split_axis;
        // Insertion/shell sort slice by axis (small n_ent, deterministic)
        for (int gap = (en - st) / 2; gap > 0; gap /= 2) {
            for (int i = st + gap; i < en; ++i) {
                FFHistEntry tmp = entries[i];
                int kv = (ax == 0) ? tmp.r : ((ax == 1) ? tmp.g : tmp.b);
                int j = i;
                while (j >= st + gap) {
                    int prev_v = (ax == 0) ? entries[j - gap].r : ((ax == 1) ? entries[j - gap].g : entries[j - gap].b);
                    if (prev_v <= kv) break;
                    entries[j] = entries[j - gap];
                    j -= gap;
                }
                entries[j] = tmp;
            }
        }
        int half = boxes[best_b].count / 2, acc = 0, mid = st + 1;
        for (int i = st; i < en - 1; ++i) {
            acc += entries[i].count;
            if (acc >= half) { mid = i + 1; break; }
        }
        if (mid <= st) mid = st + 1;
        if (mid >= en) mid = en - 1;
        boxes[n_boxes].start = mid;
        boxes[n_boxes].end = en;
        boxes[best_b].end = mid;
        n_boxes++;
    }

    float cr[64], cg[64], cb[64];
    for (int b = 0; b < n_boxes; ++b) {
        double sr = 0, sg = 0, sb = 0, sw = 0;
        for (int i = boxes[b].start; i < boxes[b].end; ++i) {
            double w = (double)entries[i].count;
            sr += entries[i].r * w; sg += entries[i].g * w; sb += entries[i].b * w; sw += w;
        }
        if (sw > 0) { cr[b] = (float)(sr / sw); cg[b] = (float)(sg / sw); cb[b] = (float)(sb / sw); }
        else { cr[b] = cg[b] = cb[b] = 0.0f; }
    }

    // 2 iterations of weighted K-Means refinement
    for (int km = 0; km < 2; ++km) {
        double sr[64] = {0}, sg[64] = {0}, sb[64] = {0}, sw[64] = {0};
        for (int i = 0; i < n_ent; ++i) {
            int best_k = 0;
            float best_d = 1e18f;
            float r = entries[i].r, g = entries[i].g, b = entries[i].b;
            for (int k = 0; k < n_boxes; ++k) {
                float dr = r - cr[k], dg = g - cg[k], db = b - cb[k];
                float d = 2.0f * dr * dr + 4.0f * dg * dg + 3.0f * db * db;
                if (d < best_d) { best_d = d; best_k = k; }
            }
            double w = (double)entries[i].count;
            sr[best_k] += r * w; sg[best_k] += g * w; sb[best_k] += b * w; sw[best_k] += w;
        }
        for (int k = 0; k < n_boxes; ++k) {
            if (sw[k] > 0) { cr[k] = (float)(sr[k] / sw[k]); cg[k] = (float)(sg[k] / sw[k]); cb[k] = (float)(sb[k] / sw[k]); }
        }
    }

    uint8_t pr[64], pg[64], pb[64];
    for (int k = 0; k < n_boxes; ++k) {
        pr[k] = (uint8_t)clampf(roundf(cr[k]), 0.0f, 255.0f);
        pg[k] = (uint8_t)clampf(roundf(cg[k]), 0.0f, 255.0f);
        pb[k] = (uint8_t)clampf(roundf(cb[k]), 0.0f, 255.0f);
    }

    for (size_t i = 0; i < N; ++i) {
        if (!hit_hi[i]) continue;
        if (em_hi && (em_hi[i*3] + em_hi[i*3+1] + em_hi[i*3+2]) > 0.55f) continue;
        int r = rgb_buf[i*stride+0], g = rgb_buf[i*stride+1], b = rgb_buf[i*stride+2];
        int best_k = 0, best_d = 1 << 30;
        for (int k = 0; k < n_boxes; ++k) {
            int dr = r - (int)pr[k], dg = g - (int)pg[k], db = b - (int)pb[k];
            int d = 2 * dr * dr + 4 * dg * dg + 3 * db * db;
            if (d < best_d) { best_d = d; best_k = k; }
        }
        rgb_buf[i*stride+0] = pr[best_k];
        rgb_buf[i*stride+1] = pg[best_k];
        rgb_buf[i*stride+2] = pb[best_k];
    }
    free(entries);
}

static void render_scene_impl(
    const FFOp* ops, int32_t n_ops,
    const FFFieldCache* cache, FFRenderScratch* scratch,
    const float* cam_params, const float* aabb_min, const float* aabb_max,
    int32_t style, int32_t ssaa, float contrast_gain, float rim_gain, int32_t n_threads,
    uint8_t* out_rgba, float* out_depth, int32_t* out_mat,
    float* out_normal_xyz, uint8_t* out_albedo_rgba, float* out_emissive_rgb
) {
    if (style == 1 || style == 7) ssaa = 1; // pixel_art & hd2d always native res
    if (ssaa < 1) ssaa = 1;
    if (ssaa > 2) ssaa = 2;
    n_threads = ff_thread_budget(n_threads);

    int32_t W_out = (int32_t)cam_params[14];
    int32_t H_out = (int32_t)cam_params[15];
    int32_t W = W_out * ssaa;
    int32_t H = H_out * ssaa;
    size_t N = (size_t)W * (size_t)H;
    int need_normal = (out_normal_xyz != NULL || style == 2 || style == 3 || style == 5 || style == 7);

    uint8_t* raw_rgb = NULL;
    uint8_t* raw_a   = NULL;
    float* depth_hi  = NULL;
    int32_t* mat_hi  = NULL;
    uint8_t* hit_hi  = NULL;
    float* em_hi     = NULL;
    float* normal_hi = NULL;
    uint8_t* albedo_hi = NULL;
    uint8_t* post_rgb = NULL;
    uint8_t* post_a = NULL;
    float* tmp_em = NULL;

    if (scratch) {
        if (N > scratch->cap_hi) {
            scratch->raw_rgb   = (uint8_t*)realloc(scratch->raw_rgb, N * 3);
            scratch->raw_a     = (uint8_t*)realloc(scratch->raw_a, N);
            scratch->depth_hi  = (float*)realloc(scratch->depth_hi, N * sizeof(float));
            scratch->mat_hi    = (int32_t*)realloc(scratch->mat_hi, N * sizeof(int32_t));
            scratch->hit_hi    = (uint8_t*)realloc(scratch->hit_hi, N);
            scratch->em_hi     = (float*)realloc(scratch->em_hi, N * 3 * sizeof(float));
            scratch->post_rgb  = (uint8_t*)realloc(scratch->post_rgb, N * 3);
            scratch->post_a    = (uint8_t*)realloc(scratch->post_a, N);
            scratch->tmp_em    = (float*)realloc(scratch->tmp_em, N * 3 * sizeof(float));
            scratch->cap_hi = N;
        }
        if (need_normal && N > scratch->cap_norm) {
            scratch->normal_hi = (float*)realloc(scratch->normal_hi, N * 3 * sizeof(float));
            scratch->cap_norm = N;
        }
        if (out_albedo_rgba && N > scratch->cap_alb) {
            scratch->albedo_hi = (uint8_t*)realloc(scratch->albedo_hi, N * 4);
            scratch->cap_alb = N;
        }
        raw_rgb = scratch->raw_rgb; memset(raw_rgb, 0, N * 3);
        raw_a   = scratch->raw_a;   memset(raw_a, 0, N);
        depth_hi = scratch->depth_hi;
        mat_hi  = scratch->mat_hi;  memset(mat_hi, 0, N * sizeof(int32_t));
        hit_hi  = scratch->hit_hi;  memset(hit_hi, 0, N);
        em_hi   = scratch->em_hi;   memset(em_hi, 0, N * 3 * sizeof(float));
        if (need_normal) { normal_hi = scratch->normal_hi; memset(normal_hi, 0, N * 3 * sizeof(float)); }
        if (out_albedo_rgba) { albedo_hi = scratch->albedo_hi; memset(albedo_hi, 0, N * 4); }
        post_rgb = scratch->post_rgb;
        post_a = scratch->post_a;
        tmp_em = scratch->tmp_em;
    } else {
        raw_rgb = (uint8_t*)calloc(N * 3, 1);
        raw_a   = (uint8_t*)calloc(N, 1);
        depth_hi  = (float*)malloc(N * sizeof(float));
        mat_hi  = (int32_t*)calloc(N, sizeof(int32_t));
        hit_hi  = (uint8_t*)calloc(N, 1);
        em_hi     = (float*)calloc(N * 3, sizeof(float));
        normal_hi = need_normal ? (float*)calloc(N * 3, sizeof(float)) : NULL;
        albedo_hi = out_albedo_rgba ? (uint8_t*)calloc(N * 4, 1) : NULL;
    }

    float cam_local[16];
    memcpy(cam_local, cam_params, sizeof(cam_local));
    vec3 eye = v3(cam_local[0], cam_local[1], cam_local[2]);
    vec3 right = v3(cam_local[3], cam_local[4], cam_local[5]);
    vec3 up = v3(cam_local[6], cam_local[7], cam_local[8]);
    vec3 fwd = v3(cam_local[9], cam_local[10], cam_local[11]);
    float ow = cam_local[12], oh = cam_local[13];
    if (style == 1 || style == 7) {
        // Pixel-grid snapping: lock camera origin to screen pixel step to suppress sub-pixel animation swimming
        float pix_w = ow / (float)W;
        float pix_h = oh / (float)H;
        if (pix_w > 1e-6f && pix_h > 1e-6f) {
            float er = v_dot(eye, right);
            float eu = v_dot(eye, up);
            float dr = roundf(er / pix_w) * pix_w - er;
            float du = roundf(eu / pix_h) * pix_h - eu;
            eye = v_add(eye, v_add(v_mul(right, dr), v_mul(up, du)));
            cam_local[0] = eye.x; cam_local[1] = eye.y; cam_local[2] = eye.z;
        }
    }
    vec3 bmin = v3(aabb_min[0], aabb_min[1], aabb_min[2]);
    vec3 bmax = v3(aabb_max[0], aabb_max[1], aabb_max[2]);

    DistanceField owned_field = {NULL, 0, NULL};
    const DistanceField* field_ptr = NULL;
    if (cache) {
        field_ptr = &cache->field;
    } else {
        owned_field = prepare_field(ops, n_ops, 1);
        field_ptr = &owned_field;
    }

    int gpu_done = 0;
    if (ff_gpu_is_active()) {
        int n_tree_nodes = 0, ops_end = 0;
        if (field_ptr->tree) ff_distance_tree_stats(field_ptr->tree, &n_tree_nodes, &ops_end);
        int32_t gpu_n_ops = (ops_end > field_ptr->count) ? ops_end : field_ptr->count;
        FFGpuRenderDesc gdesc;
        gdesc.ops = field_ptr->ops;
        gdesc.n_ops = gpu_n_ops;
        gdesc.tree = field_ptr->tree;
        gdesc.n_tree_nodes = n_tree_nodes;
        gdesc.custom_mats = g_custom_mats;
        gdesc.n_custom_mats = g_num_custom_mats;
        memcpy(gdesc.cam_params, cam_local, sizeof(float) * 16);
        memcpy(gdesc.bmin, aabb_min, sizeof(float) * 3);
        memcpy(gdesc.bmax, aabb_max, sizeof(float) * 3);
        gdesc.W = W;
        gdesc.H = H;
        gdesc.style = style;
        gdesc.contrast_gain = contrast_gain;
        gdesc.rim_gain = rim_gain;
        gdesc.hit_flash = g_hit_flash;
        gdesc.dissolve = g_dissolve;
        gdesc.vol_aura = g_vol_aura;
        gdesc.raw_rgb = raw_rgb;
        gdesc.raw_a = raw_a;
        gdesc.depth_hi = depth_hi;
        gdesc.mat_hi = mat_hi;
        gdesc.hit_hi = hit_hi;
        gdesc.em_hi = em_hi;
        gdesc.normal_hi = normal_hi;
        gdesc.albedo_hi = albedo_hi;
        if (g_gpu_fn(&gdesc) == 0) {
            gpu_done = 1;
            g_gpu_used = 1;
        } else {
            g_gpu_fn = NULL;
            fprintf(stderr, "FF: GPU dispatch failed, switching to CPU.\n");
        }
    }

    int use_adaptive = (!gpu_done && style == 0 && ssaa == 2 && cache && cache->adaptive_ssaa);
    if (gpu_done) {
        // Buffers raw_rgb..albedo_hi already populated by GPU
    } else if (use_adaptive) {
        size_t N_lo = (size_t)W_out * (size_t)H_out;
        uint8_t *lo_rgb = NULL, *lo_a = NULL, *lo_hit = NULL, *lo_albedo = NULL, *edge_mask = NULL;
        float *lo_depth = NULL, *lo_em = NULL, *lo_normal = NULL;
        int32_t *lo_mat = NULL;
        if (scratch) {
            if (N_lo > scratch->cap_lo) {
                scratch->lo_rgb    = (uint8_t*)realloc(scratch->lo_rgb, N_lo * 3);
                scratch->lo_a      = (uint8_t*)realloc(scratch->lo_a, N_lo);
                scratch->lo_depth  = (float*)realloc(scratch->lo_depth, N_lo * sizeof(float));
                scratch->lo_mat    = (int32_t*)realloc(scratch->lo_mat, N_lo * sizeof(int32_t));
                scratch->lo_hit    = (uint8_t*)realloc(scratch->lo_hit, N_lo);
                scratch->lo_em     = (float*)realloc(scratch->lo_em, N_lo * 3 * sizeof(float));
                scratch->edge_mask = (uint8_t*)realloc(scratch->edge_mask, N_lo);
                scratch->cap_lo = N_lo;
            }
            if (need_normal && N_lo > scratch->cap_lo_norm) {
                scratch->lo_normal = (float*)realloc(scratch->lo_normal, N_lo * 3 * sizeof(float));
                scratch->cap_lo_norm = N_lo;
            }
            if (out_albedo_rgba && N_lo > scratch->cap_lo_alb) {
                scratch->lo_albedo = (uint8_t*)realloc(scratch->lo_albedo, N_lo * 4);
                scratch->cap_lo_alb = N_lo;
            }
            lo_rgb = scratch->lo_rgb; memset(lo_rgb, 0, N_lo * 3);
            lo_a   = scratch->lo_a;   memset(lo_a, 0, N_lo);
            lo_depth = scratch->lo_depth;
            lo_mat = scratch->lo_mat; memset(lo_mat, 0, N_lo * sizeof(int32_t));
            lo_hit = scratch->lo_hit; memset(lo_hit, 0, N_lo);
            lo_em  = scratch->lo_em;  memset(lo_em, 0, N_lo * 3 * sizeof(float));
            if (need_normal) { lo_normal = scratch->lo_normal; memset(lo_normal, 0, N_lo * 3 * sizeof(float)); }
            if (out_albedo_rgba) { lo_albedo = scratch->lo_albedo; memset(lo_albedo, 0, N_lo * 4); }
            edge_mask = scratch->edge_mask;
        } else {
            lo_rgb   = (uint8_t*)calloc(N_lo * 3, 1);
            lo_a     = (uint8_t*)calloc(N_lo, 1);
            lo_depth = (float*)malloc(N_lo * sizeof(float));
            lo_mat   = (int32_t*)calloc(N_lo, sizeof(int32_t));
            lo_hit   = (uint8_t*)calloc(N_lo, 1);
            lo_em    = (float*)calloc(N_lo * 3, sizeof(float));
            lo_normal = need_normal ? (float*)calloc(N_lo * 3, sizeof(float)) : NULL;
            lo_albedo = out_albedo_rgba ? (uint8_t*)calloc(N_lo * 4, 1) : NULL;
            edge_mask = (uint8_t*)malloc(N_lo);
        }

        // Stage A: 1x resolution exact pass (1/4 rays)
        dispatch_render_workers(field_ptr, cache, eye, right, up, fwd, ow, oh,
                                W_out, H_out, bmin, bmax, contrast_gain, rim_gain, style,
                                NULL, 0,
                                lo_rgb, lo_a, lo_depth, lo_mat, lo_hit, lo_em, lo_normal, lo_albedo,
                                n_threads);

        // Stage B: Edge & detail detection + 1x-to-2x2 replication for flat regions
        for (int32_t y = 0; y < H_out; ++y) {
            for (int32_t x = 0; x < W_out; ++x) {
                int32_t idx = y * W_out + x;
                uint8_t h0 = lo_hit[idx];
                uint8_t edge = 0;

                for (int dy = -1; dy <= 1 && !edge; ++dy) {
                    int ny = y + dy;
                    for (int dx = -1; dx <= 1; ++dx) {
                        if (!dx && !dy) continue;
                        int nx = x + dx;
                        uint8_t nh = (nx >= 0 && nx < W_out && ny >= 0 && ny < H_out) ? lo_hit[ny * W_out + nx] : 0;
                        if (nh != h0) { edge = 1; break; }
                    }
                }
                if (!edge && h0) {
                    float d0 = lo_depth[idx];
                    int32_t m0 = lo_mat[idx];
                    uint8_t r0 = lo_rgb[idx * 3 + 0], g0 = lo_rgb[idx * 3 + 1], b0 = lo_rgb[idx * 3 + 2];
                    const int ox[4] = {0, 0, -1, 1};
                    const int oy[4] = {-1, 1, 0, 0};
                    for (int k = 0; k < 4; ++k) {
                        int nx = x + ox[k], ny = y + oy[k];
                        if (nx < 0 || nx >= W_out || ny < 0 || ny >= H_out) continue;
                        int32_t nidx = ny * W_out + nx;
                        if (lo_mat[nidx] != m0 || fabsf(lo_depth[nidx] - d0) > 0.08f) { edge = 1; break; }
                        int dr = abs((int)r0 - (int)lo_rgb[nidx * 3 + 0]);
                        int dg = abs((int)g0 - (int)lo_rgb[nidx * 3 + 1]);
                        int db = abs((int)b0 - (int)lo_rgb[nidx * 3 + 2]);
                        if (dr > 26 || dg > 26 || db > 26) { edge = 1; break; }
                    }
                }
                edge_mask[idx] = edge;
                if (!edge) {
                    for (int dy = 0; dy < 2; ++dy) {
                        for (int dx = 0; dx < 2; ++dx) {
                            int32_t sidx = (y * 2 + dy) * W + (x * 2 + dx);
                            if (h0) {
                                raw_rgb[sidx * 3 + 0] = lo_rgb[idx * 3 + 0];
                                raw_rgb[sidx * 3 + 1] = lo_rgb[idx * 3 + 1];
                                raw_rgb[sidx * 3 + 2] = lo_rgb[idx * 3 + 2];
                                raw_a[sidx] = 255;
                                depth_hi[sidx] = lo_depth[idx];
                                mat_hi[sidx] = lo_mat[idx];
                                hit_hi[sidx] = 1;
                                em_hi[sidx * 3 + 0] = lo_em[idx * 3 + 0];
                                em_hi[sidx * 3 + 1] = lo_em[idx * 3 + 1];
                                em_hi[sidx * 3 + 2] = lo_em[idx * 3 + 2];
                                if (normal_hi) {
                                    normal_hi[sidx * 3 + 0] = lo_normal[idx * 3 + 0];
                                    normal_hi[sidx * 3 + 1] = lo_normal[idx * 3 + 1];
                                    normal_hi[sidx * 3 + 2] = lo_normal[idx * 3 + 2];
                                }
                                if (albedo_hi) {
                                    albedo_hi[sidx * 4 + 0] = lo_albedo[idx * 4 + 0];
                                    albedo_hi[sidx * 4 + 1] = lo_albedo[idx * 4 + 1];
                                    albedo_hi[sidx * 4 + 2] = lo_albedo[idx * 4 + 2];
                                    albedo_hi[sidx * 4 + 3] = 255;
                                }
                            } else {
                                depth_hi[sidx] = 1e9f;
                            }
                        }
                    }
                }
            }
        }

        // Stage C: 2x2 supersampling strictly on masked edge/detail pixels
        dispatch_render_workers(field_ptr, cache, eye, right, up, fwd, ow, oh,
                                W, H, bmin, bmax, contrast_gain, rim_gain, style,
                                edge_mask, W_out,
                                raw_rgb, raw_a, depth_hi, mat_hi, hit_hi, em_hi, normal_hi, albedo_hi,
                                n_threads);

        if (!scratch) {
            free(lo_rgb); free(lo_a); free(lo_depth); free(lo_mat); free(lo_hit);
            free(lo_em); free(lo_normal); free(lo_albedo); free(edge_mask);
        }
    } else {
        dispatch_render_workers(field_ptr, cache, eye, right, up, fwd, ow, oh,
                                W, H, bmin, bmax, contrast_gain, rim_gain, style,
                                NULL, 0,
                                raw_rgb, raw_a, depth_hi, mat_hi, hit_hi, em_hi, normal_hi, albedo_hi,
                                n_threads);
    }

    if (g_vol_aura.enabled && !gpu_done) {
        dispatch_volumetric_aura(field_ptr, cache, eye, right, up, fwd, ow, oh,
                                 W, H, W_out, H_out, ssaa, bmin, bmax, &g_vol_aura,
                                 raw_rgb, raw_a, depth_hi, hit_hi, em_hi,
                                 n_threads);
    }

    if (!cache) free(owned_field.tree);

    // Post-process: Ink outlines + Pixel palette OR SSAA downsample
    if (style == 1) {
        // Pixel Art Lens: wart cleanup + orphan despeckle + 1px thinned creases + auto 24-color palette convergence + light-aware sel-out
        pix_clean_silhouette_warts(hit_hi, em_hi, W, H);
        pix_despeckle_raw(raw_rgb, hit_hi, mat_hi, em_hi, W, H);
        uint8_t* crease_mask = (uint8_t*)calloc(N, 1);
        if (crease_mask && g_hit_flash <= 0.25f) {
            const int ox[4] = {0, 0, -1, 1};
            const int oy[4] = {-1, 1, 0, 0};
            for (int32_t y = 0; y < H; ++y) {
                for (int32_t x = 0; x < W; ++x) {
                    int32_t idx = y * W + x;
                    if (!hit_hi[idx]) continue;
                    float em_lum = em_hi ? (em_hi[idx*3] + em_hi[idx*3+1] + em_hi[idx*3+2]) : 0.0f;
                    if (em_lum > 0.55f) continue;
                    float d0 = depth_hi[idx];
                    int32_t m0 = mat_hi[idx];
                    int32_t mid0 = m0 & 0xffff;
                    if (mid0 >= 64 && mid0 < 64 + g_num_custom_mats && g_custom_mats[mid0 - 64].pattern == 12) continue;
                    int hit_n = 0, crease = 0;
                    for (int k = 0; k < 4; ++k) {
                        int nx = x + ox[k], ny = y + oy[k];
                        if (nx < 0 || nx >= W || ny < 0 || ny >= H) continue;
                        int nidx = ny * W + nx;
                        if (!hit_hi[nidx]) continue;
                        hit_n++;
                        float dz = depth_hi[nidx] - d0;
                        if (dz > 0.16f || (((mat_hi[nidx] ^ m0) & 0xffff) != 0 && dz > 0.055f)) crease = 1;
                    }
                    if (crease && hit_n >= 3) crease_mask[idx] = 1;
                }
            }
            pix_thin_crease_mask(crease_mask, W, H);
            for (size_t i = 0; i < N; ++i) {
                if (crease_mask[i]) {
                    raw_rgb[i*3+0] = (uint8_t)clampf((float)raw_rgb[i*3+0] * 0.62f + 12.0f, 0.0f, 255.0f);
                    raw_rgb[i*3+1] = (uint8_t)clampf((float)raw_rgb[i*3+1] * 0.62f + 14.0f, 0.0f, 255.0f);
                    raw_rgb[i*3+2] = (uint8_t)clampf((float)raw_rgb[i*3+2] * 0.70f + 28.0f, 0.0f, 255.0f);
                }
            }
        }
        if (crease_mask) free(crease_mask);
        if (g_num_custom_pal == 0 && g_hit_flash <= 0.25f) {
            pix_auto_palette_quantize(raw_rgb, 3, hit_hi, em_hi, W, H, 24);
        }
        for (int32_t y = 0; y < H; ++y) {
            for (int32_t x = 0; x < W; ++x) {
                int32_t idx = y * W + x;
                if (hit_hi[idx]) {
                    float rf = (float)raw_rgb[idx*3+0];
                    float gf = (float)raw_rgb[idx*3+1];
                    float bf = (float)raw_rgb[idx*3+2];
                    float em_lum = em_hi ? (em_hi[idx*3] + em_hi[idx*3+1] + em_hi[idx*3+2]) : 0.0f;
                    int is_bright_em = (em_lum > 0.55f);
                    int is_flashing  = (g_hit_flash > 0.25f);

                    if (g_num_custom_pal > 0) {
                        float dv = (!is_bright_em && !is_flashing) ? (BAYER4[y & 3][x & 3] * 4.0f) : 0.0f;
                        uint8_t q[3];
                        pix_quantize_rgb((int)(rf + dv), (int)(gf + dv), (int)(bf + dv), 1, q);
                        out_rgba[idx*4+0] = q[0];
                        out_rgba[idx*4+1] = q[1];
                        out_rgba[idx*4+2] = q[2];
                    } else {
                        out_rgba[idx*4+0] = raw_rgb[idx*3+0];
                        out_rgba[idx*4+1] = raw_rgb[idx*3+1];
                        out_rgba[idx*4+2] = raw_rgb[idx*3+2];
                    }
                    out_rgba[idx*4+3] = 255;
                } else if (raw_a[idx] > (int)(68.0f + BAYER4[y & 3][x & 3] * 56.0f)) {
                    if (g_num_custom_pal > 0) {
                        uint8_t q[3];
                        pix_quantize_rgb((int)raw_rgb[idx*3+0], (int)raw_rgb[idx*3+1], (int)raw_rgb[idx*3+2], 1, q);
                        out_rgba[idx*4+0] = q[0];
                        out_rgba[idx*4+1] = q[1];
                        out_rgba[idx*4+2] = q[2];
                    } else {
                        out_rgba[idx*4+0] = (uint8_t)clampf(roundf(clampf((float)raw_rgb[idx*3+0], 0.0f, 255.0f) / 8.0f) * 8.0f, 0.0f, 255.0f);
                        out_rgba[idx*4+1] = (uint8_t)clampf(roundf(clampf((float)raw_rgb[idx*3+1], 0.0f, 255.0f) / 8.0f) * 8.0f, 0.0f, 255.0f);
                        out_rgba[idx*4+2] = (uint8_t)clampf(roundf(clampf((float)raw_rgb[idx*3+2], 0.0f, 255.0f) / 8.0f) * 8.0f, 0.0f, 255.0f);
                    }
                    out_rgba[idx*4+3] = 255;
                } else {
                    int nidx = -1;
                    float best_d = 1e9f;
                    int best_dx = 0, best_dy = 0;
                    const int ox[4] = {0, 0, -1, 1};
                    const int oy[4] = {-1, 1, 0, 0};
                    for (int k = 0; k < 4; ++k) {
                        int nx = x + ox[k], ny = y + oy[k];
                        if (nx >= 0 && nx < W && ny >= 0 && ny < H) {
                            int ni = ny * W + nx;
                            if (hit_hi[ni] && depth_hi[ni] < best_d) {
                                best_d = depth_hi[ni];
                                nidx = ni;
                                best_dx = x - nx;
                                best_dy = y - ny;
                            }
                        }
                    }
                    if (nidx >= 0) {
                        float er = em_hi ? em_hi[nidx*3+0] : 0.0f;
                        float eg = em_hi ? em_hi[nidx*3+1] : 0.0f;
                        float eb = em_hi ? em_hi[nidx*3+2] : 0.0f;
                        if (er + eg + eb > 0.65f) {
                            out_rgba[idx*4+0] = (uint8_t)clampf(16.0f + er * 55.0f, 0.0f, 255.0f);
                            out_rgba[idx*4+1] = (uint8_t)clampf(12.0f + eg * 55.0f, 0.0f, 255.0f);
                            out_rgba[idx*4+2] = (uint8_t)clampf(22.0f + eb * 55.0f, 0.0f, 255.0f);
                        } else if (best_dy < 0 || best_dx < 0) {
                            // Lit top/left selective outline (softer dark-chroma)
                            out_rgba[idx*4+0] = (uint8_t)clampf(18.0f + (float)raw_rgb[nidx*3+0] * 0.34f, 0.0f, 255.0f);
                            out_rgba[idx*4+1] = (uint8_t)clampf(16.0f + (float)raw_rgb[nidx*3+1] * 0.34f, 0.0f, 255.0f);
                            out_rgba[idx*4+2] = (uint8_t)clampf(26.0f + (float)raw_rgb[nidx*3+2] * 0.38f, 0.0f, 255.0f);
                        } else {
                            // Shadow bottom/right selective outline (punchy deep indigo)
                            out_rgba[idx*4+0] = (uint8_t)clampf(10.0f + (float)raw_rgb[nidx*3+0] * 0.14f, 0.0f, 255.0f);
                            out_rgba[idx*4+1] = (uint8_t)clampf(10.0f + (float)raw_rgb[nidx*3+1] * 0.14f, 0.0f, 255.0f);
                            out_rgba[idx*4+2] = (uint8_t)clampf(20.0f + (float)raw_rgb[nidx*3+2] * 0.20f, 0.0f, 255.0f);
                        }
                        out_rgba[idx*4+3] = 255;
                    } else {
                        out_rgba[idx*4+0] = 0; out_rgba[idx*4+1] = 0; out_rgba[idx*4+2] = 0; out_rgba[idx*4+3] = 0;
                    }
                }
                if (out_depth) out_depth[idx] = depth_hi[idx];
                if (out_mat) out_mat[idx] = mat_hi[idx];
                if (out_normal_xyz) {
                    if (hit_hi[idx]) {
                        out_normal_xyz[idx*3+0] = normal_hi[idx*3+0];
                        out_normal_xyz[idx*3+1] = normal_hi[idx*3+1];
                        out_normal_xyz[idx*3+2] = normal_hi[idx*3+2];
                    } else {
                        out_normal_xyz[idx*3+0] = 0.0f;
                        out_normal_xyz[idx*3+1] = 0.0f;
                        out_normal_xyz[idx*3+2] = 0.0f;
                    }
                }
                if (out_albedo_rgba) {
                    if (hit_hi[idx]) {
                        out_albedo_rgba[idx*4+0] = albedo_hi[idx*4+0];
                        out_albedo_rgba[idx*4+1] = albedo_hi[idx*4+1];
                        out_albedo_rgba[idx*4+2] = albedo_hi[idx*4+2];
                        out_albedo_rgba[idx*4+3] = 255;
                    } else {
                        out_albedo_rgba[idx*4+0] = out_rgba[idx*4+0];
                        out_albedo_rgba[idx*4+1] = out_rgba[idx*4+1];
                        out_albedo_rgba[idx*4+2] = out_rgba[idx*4+2];
                        out_albedo_rgba[idx*4+3] = out_rgba[idx*4+3];
                    }
                }
                if (out_emissive_rgb) {
                    if (hit_hi[idx] && em_hi) {
                        out_emissive_rgb[idx*3+0] = em_hi[idx*3+0];
                        out_emissive_rgb[idx*3+1] = em_hi[idx*3+1];
                        out_emissive_rgb[idx*3+2] = em_hi[idx*3+2];
                    } else {
                        out_emissive_rgb[idx*3+0] = 0.0f;
                        out_emissive_rgb[idx*3+1] = 0.0f;
                        out_emissive_rgb[idx*3+2] = 0.0f;
                    }
                }
            }
        }
    } else if (style == 7) {
        // HD-2D: wart cleanup, orphan despeckle, 1px thinned indigo creases, auto 28-color palette convergence, light-aware sel-out, selective emissive bloom
        pix_clean_silhouette_warts(hit_hi, em_hi, W, H);
        pix_despeckle_raw(raw_rgb, hit_hi, mat_hi, em_hi, W, H);
        uint8_t* crease_mask = (uint8_t*)calloc(N, 1);
        if (crease_mask && g_hit_flash <= 0.25f) {
            const int dx4[4] = {-1, 1, 0, 0};
            const int dy4[4] = {0, 0, -1, 1};
            for (int y = 0; y < H; ++y) {
                for (int x = 0; x < W; ++x) {
                    size_t idx = (size_t)y * (size_t)W + (size_t)x;
                    if (!hit_hi[idx]) continue;
                    float em_lum = em_hi ? (em_hi[idx*3] + em_hi[idx*3+1] + em_hi[idx*3+2]) : 0.0f;
                    if (em_lum > 0.55f) continue;
                    float d0 = depth_hi[idx];
                    int32_t m0 = mat_hi[idx];
                    int32_t mid0 = m0 & 0xffff;
                    if (mid0 >= 64 && mid0 < 64 + g_num_custom_mats && g_custom_mats[mid0 - 64].pattern == 12) continue;
                    int hit_n = 0, is_crease = 0;
                    for (int k = 0; k < 4; ++k) {
                        int nx = x + dx4[k], ny = y + dy4[k];
                        if (nx < 0 || nx >= W || ny < 0 || ny >= H) continue;
                        size_t nidx = (size_t)ny * (size_t)W + (size_t)nx;
                        if (!hit_hi[nidx]) continue;
                        hit_n++;
                        float dz = depth_hi[nidx] - d0;
                        if (dz > 0.11f || (((mat_hi[nidx] ^ m0) & 0xffff) != 0 && dz > 0.035f)) {
                            is_crease = 1;
                        } else if (normal_hi && dz > -0.02f) {
                            float nd = normal_hi[idx*3+0]*normal_hi[nidx*3+0]
                                     + normal_hi[idx*3+1]*normal_hi[nidx*3+1]
                                     + normal_hi[idx*3+2]*normal_hi[nidx*3+2];
                            if (nd < 0.58f) is_crease = 1;
                        }
                    }
                    if (is_crease && hit_n >= 3) crease_mask[idx] = 1;
                }
            }
            pix_thin_crease_mask(crease_mask, W, H);
            for (size_t i = 0; i < N; ++i) {
                if (crease_mask[i]) {
                    raw_rgb[i*3+0] = (uint8_t)clampf((float)raw_rgb[i*3+0] * 0.62f + 12.0f, 0.0f, 255.0f);
                    raw_rgb[i*3+1] = (uint8_t)clampf((float)raw_rgb[i*3+1] * 0.62f + 14.0f, 0.0f, 255.0f);
                    raw_rgb[i*3+2] = (uint8_t)clampf((float)raw_rgb[i*3+2] * 0.70f + 28.0f, 0.0f, 255.0f);
                }
            }
        }
        if (crease_mask) free(crease_mask);
        if (g_num_custom_pal == 0 && g_hit_flash <= 0.25f) {
            pix_auto_palette_quantize(raw_rgb, 3, hit_hi, em_hi, W, H, 28);
        }
        if (!scratch) {
            post_rgb = (uint8_t*)calloc(N * 3, 1);
            post_a = (uint8_t*)calloc(N, 1);
        } else {
            memset(post_rgb, 0, N * 3);
            memset(post_a, 0, N);
        }
        int hx0 = W, hy0 = H, hx1 = -1, hy1 = -1;
        int has_em = 0;
        for (int y = 0; y < H; ++y) {
            for (int x = 0; x < W; ++x) {
                size_t idx = (size_t)y * (size_t)W + (size_t)x;
                if (hit_hi[idx]) {
                    if (x < hx0) hx0 = x; if (x > hx1) hx1 = x;
                    if (y < hy0) hy0 = y; if (y > hy1) hy1 = y;
                    float er = em_hi ? em_hi[idx*3+0] : 0.0f;
                    float eg = em_hi ? em_hi[idx*3+1] : 0.0f;
                    float eb = em_hi ? em_hi[idx*3+2] : 0.0f;
                    float em_lum = er + eg + eb;
                    if (em_lum > 0.05f) has_em = 1;
                    post_rgb[idx*3+0] = raw_rgb[idx*3+0];
                    post_rgb[idx*3+1] = raw_rgb[idx*3+1];
                    post_rgb[idx*3+2] = raw_rgb[idx*3+2];
                    post_a[idx] = 255;
                } else if (raw_a[idx] > (int)(68.0f + BAYER4[y & 3][x & 3] * 56.0f)) {
                    float qr = roundf(clampf((float)raw_rgb[idx*3+0], 0.0f, 255.0f) / 10.0f) * 10.0f;
                    float qg = roundf(clampf((float)raw_rgb[idx*3+1], 0.0f, 255.0f) / 10.0f) * 10.0f;
                    float qb = roundf(clampf((float)raw_rgb[idx*3+2], 0.0f, 255.0f) / 10.0f) * 10.0f;
                    post_rgb[idx*3+0] = (uint8_t)clampf(qr, 0.0f, 255.0f);
                    post_rgb[idx*3+1] = (uint8_t)clampf(qg, 0.0f, 255.0f);
                    post_rgb[idx*3+2] = (uint8_t)clampf(qb, 0.0f, 255.0f);
                    post_a[idx] = 255;
                } else {
                    float best_d = 1e9f;
                    size_t best_n = 0;
                    int found = 0;
                    int best_dx = 0, best_dy = 0;
                    const int dx4[4] = {-1, 1, 0, 0};
                    const int dy4[4] = {0, 0, -1, 1};
                    for (int k = 0; k < 4; ++k) {
                        int nx = x + dx4[k], ny = y + dy4[k];
                        if (nx < 0 || nx >= W || ny < 0 || ny >= H) continue;
                        size_t nidx = (size_t)ny * (size_t)W + (size_t)nx;
                        if (hit_hi[nidx] && depth_hi[nidx] < best_d) {
                            best_d = depth_hi[nidx];
                            best_n = nidx;
                            best_dx = x - nx;
                            best_dy = y - ny;
                            found = 1;
                        }
                    }
                    if (found) {
                        float er = em_hi ? em_hi[best_n*3+0] : 0.0f;
                        float eg = em_hi ? em_hi[best_n*3+1] : 0.0f;
                        float eb = em_hi ? em_hi[best_n*3+2] : 0.0f;
                        if (er + eg + eb > 0.65f) {
                            post_rgb[idx*3+0] = (uint8_t)clampf(14.0f + er * 52.0f, 0.0f, 255.0f);
                            post_rgb[idx*3+1] = (uint8_t)clampf(18.0f + eg * 58.0f, 0.0f, 255.0f);
                            post_rgb[idx*3+2] = (uint8_t)clampf(28.0f + eb * 64.0f, 0.0f, 255.0f);
                        } else if (best_dy < 0 || best_dx < 0) {
                            post_rgb[idx*3+0] = (uint8_t)clampf(18.0f + (float)raw_rgb[best_n*3+0] * 0.34f, 0.0f, 255.0f);
                            post_rgb[idx*3+1] = (uint8_t)clampf(16.0f + (float)raw_rgb[best_n*3+1] * 0.34f, 0.0f, 255.0f);
                            post_rgb[idx*3+2] = (uint8_t)clampf(26.0f + (float)raw_rgb[best_n*3+2] * 0.38f, 0.0f, 255.0f);
                        } else {
                            post_rgb[idx*3+0] = (uint8_t)clampf(10.0f + (float)raw_rgb[best_n*3+0] * 0.14f, 0.0f, 255.0f);
                            post_rgb[idx*3+1] = (uint8_t)clampf(10.0f + (float)raw_rgb[best_n*3+1] * 0.14f, 0.0f, 255.0f);
                            post_rgb[idx*3+2] = (uint8_t)clampf(20.0f + (float)raw_rgb[best_n*3+2] * 0.20f, 0.0f, 255.0f);
                        }
                        post_a[idx] = 255;
                    }
                }
            }
        }
        // Selective emissive bloom strictly on em_hi
        if (em_hi && has_em && hx1 >= hx0) {
            const int rad = 2;
            const float bloom_gain = 0.58f;
            int bx0 = hx0 - rad; if (bx0 < 0) bx0 = 0;
            int by0 = hy0 - rad; if (by0 < 0) by0 = 0;
            int bx1 = hx1 + rad; if (bx1 >= W) bx1 = W - 1;
            int by1 = hy1 + rad; if (by1 >= H) by1 = H - 1;
            if (!scratch) tmp_em = (float*)calloc(N * 3, sizeof(float));
            for (int y = by0; y <= by1; ++y) {
                for (int x = bx0; x <= bx1; ++x) {
                    float sr = 0.0f, sg = 0.0f, sb = 0.0f, ws = 0.0f;
                    for (int dx = -rad; dx <= rad; ++dx) {
                        int nx = x + dx;
                        if (nx < 0 || nx >= W) continue;
                        float w = (float)(rad + 1 - abs(dx));
                        size_t nidx = (size_t)y * (size_t)W + (size_t)nx;
                        sr += em_hi[nidx*3+0] * w;
                        sg += em_hi[nidx*3+1] * w;
                        sb += em_hi[nidx*3+2] * w;
                        ws += w;
                    }
                    size_t idx = (size_t)y * (size_t)W + (size_t)x;
                    tmp_em[idx*3+0] = sr / ws;
                    tmp_em[idx*3+1] = sg / ws;
                    tmp_em[idx*3+2] = sb / ws;
                }
            }
            for (int y = by0; y <= by1; ++y) {
                for (int x = bx0; x <= bx1; ++x) {
                    float sr = 0.0f, sg = 0.0f, sb = 0.0f, ws = 0.0f;
                    for (int dy = -rad; dy <= rad; ++dy) {
                        int ny = y + dy;
                        if (ny < by0 || ny > by1) continue;
                        float w = (float)(rad + 1 - abs(dy));
                        size_t nidx = (size_t)ny * (size_t)W + (size_t)x;
                        sr += tmp_em[nidx*3+0] * w;
                        sg += tmp_em[nidx*3+1] * w;
                        sb += tmp_em[nidx*3+2] * w;
                        ws += w;
                    }
                    sr = (sr / ws) * bloom_gain;
                    sg = (sg / ws) * bloom_gain;
                    sb = (sb / ws) * bloom_gain;
                    float m_glow = maxf(sr, maxf(sg, sb));
                    if (m_glow > 0.04f) {
                        size_t idx = (size_t)y * (size_t)W + (size_t)x;
                        post_rgb[idx*3+0] = (uint8_t)clampf((float)post_rgb[idx*3+0] + sr * 255.0f, 0.0f, 255.0f);
                        post_rgb[idx*3+1] = (uint8_t)clampf((float)post_rgb[idx*3+1] + sg * 255.0f, 0.0f, 255.0f);
                        post_rgb[idx*3+2] = (uint8_t)clampf((float)post_rgb[idx*3+2] + sb * 255.0f, 0.0f, 255.0f);
                        int ga = (int)clampf(m_glow * 185.0f, 0.0f, 255.0f);
                        if (ga > post_a[idx]) post_a[idx] = (uint8_t)ga;
                    }
                }
            }
            if (!scratch) { free(tmp_em); tmp_em = NULL; }
        }
        for (int y = 0; y < H_out; ++y) {
            for (int x = 0; x < W_out; ++x) {
                size_t idx = (size_t)y * (size_t)W_out + (size_t)x;
                out_rgba[idx*4+0] = post_rgb[idx*3+0];
                out_rgba[idx*4+1] = post_rgb[idx*3+1];
                out_rgba[idx*4+2] = post_rgb[idx*3+2];
                out_rgba[idx*4+3] = post_a[idx];
                if (out_depth) out_depth[idx] = hit_hi[idx] ? depth_hi[idx] : 1e6f;
                if (out_mat) out_mat[idx] = hit_hi[idx] ? mat_hi[idx] : -1;
                if (out_normal_xyz) {
                    if (hit_hi[idx] && normal_hi) {
                        out_normal_xyz[idx*3+0] = normal_hi[idx*3+0];
                        out_normal_xyz[idx*3+1] = normal_hi[idx*3+1];
                        out_normal_xyz[idx*3+2] = normal_hi[idx*3+2];
                    } else {
                        out_normal_xyz[idx*3+0] = 0.0f;
                        out_normal_xyz[idx*3+1] = 0.0f;
                        out_normal_xyz[idx*3+2] = 0.0f;
                    }
                }
                if (out_albedo_rgba) {
                    if (hit_hi[idx] && albedo_hi) {
                        out_albedo_rgba[idx*4+0] = albedo_hi[idx*4+0];
                        out_albedo_rgba[idx*4+1] = albedo_hi[idx*4+1];
                        out_albedo_rgba[idx*4+2] = albedo_hi[idx*4+2];
                        out_albedo_rgba[idx*4+3] = 255;
                    } else {
                        out_albedo_rgba[idx*4+0] = out_rgba[idx*4+0];
                        out_albedo_rgba[idx*4+1] = out_rgba[idx*4+1];
                        out_albedo_rgba[idx*4+2] = out_rgba[idx*4+2];
                        out_albedo_rgba[idx*4+3] = out_rgba[idx*4+3];
                    }
                }
                if (out_emissive_rgb) {
                    if (hit_hi[idx] && em_hi) {
                        out_emissive_rgb[idx*3+0] = em_hi[idx*3+0];
                        out_emissive_rgb[idx*3+1] = em_hi[idx*3+1];
                        out_emissive_rgb[idx*3+2] = em_hi[idx*3+2];
                    } else {
                        out_emissive_rgb[idx*3+0] = 0.0f;
                        out_emissive_rgb[idx*3+1] = 0.0f;
                        out_emissive_rgb[idx*3+2] = 0.0f;
                    }
                }
            }
        }
        if (!scratch) { free(post_rgb); free(post_a); post_rgb = NULL; post_a = NULL; }
    } else {
        // Stylized 2.5D: style-aware silhouette outline + internal creases + emissive bloom
        int r_ink = (ssaa == 2) ? 2 : 1;
        float crease_thr = 0.14f;
        float crease_blend = 0.58f;
        float bloom_gain = 0.65f;
        uint8_t ink_r = 20, ink_g = 16, ink_b = 28;
        if (style == 2) { // cel: crisp ink + sharp internal line
            crease_thr = 0.11f; crease_blend = 0.68f; bloom_gain = 0.45f;
            ink_r = 22; ink_g = 18; ink_b = 30;
        } else if (style == 3) { // painterly: thinner softer warm-dark contour
            r_ink = 1; crease_thr = 0.14f; crease_blend = 0.36f; bloom_gain = 0.48f;
            ink_r = 26; ink_g = 22; ink_b = 28;
        } else if (style == 4) { // clay: no black comic outline, subtle depth crease
            r_ink = 0; crease_thr = 0.18f; crease_blend = 0.18f; bloom_gain = 0.30f;
            ink_r = 38; ink_g = 34; ink_b = 36;
        } else if (style == 5) { // ink: bold pure-black comic outline + heavy internal ink
            r_ink = (ssaa == 2) ? 3 : 2; crease_thr = 0.09f; crease_blend = 0.86f; bloom_gain = 0.42f;
            ink_r = 12; ink_g = 10; ink_b = 16;
        } else if (style == 6) { // watercolor: pigment edge pooling (tinted by neighbor)
            r_ink = (ssaa == 2) ? 2 : 1; crease_thr = 0.13f; crease_blend = 0.46f; bloom_gain = 0.36f;
        }
        if (!scratch) {
            post_rgb = (uint8_t*)malloc(N * 3);
            post_a = (uint8_t*)malloc(N);
        }
        memcpy(post_rgb, raw_rgb, N * 3);
        memcpy(post_a, raw_a, N);

        int32_t hx0 = W, hy0 = H, hx1 = -1, hy1 = -1;
        int has_em = 0;
        for (int32_t y = 0; y < H; ++y) {
            const uint8_t* hrow = hit_hi + y * W;
            const uint8_t* arow = raw_a + y * W;
            for (int32_t x = 0; x < W; ++x) {
                if (hrow[x] || arow[x] > 16) {
                    if (x < hx0) hx0 = x;
                    if (x > hx1) hx1 = x;
                    if (y < hy0) hy0 = y;
                    if (y > hy1) hy1 = y;
                    if (em_hi && !has_em) {
                        int32_t idx = y * W + x;
                        if (em_hi[idx*3+0] > 1e-4f || em_hi[idx*3+1] > 1e-4f || em_hi[idx*3+2] > 1e-4f) {
                            has_em = 1;
                        }
                    }
                }
            }
        }

        if (hx1 >= hx0) {
            int32_t ix0 = hx0 - r_ink; if (ix0 < 0) ix0 = 0;
            int32_t iy0 = hy0 - r_ink; if (iy0 < 0) iy0 = 0;
            int32_t ix1 = hx1 + r_ink; if (ix1 >= W) ix1 = W - 1;
            int32_t iy1 = hy1 + r_ink; if (iy1 >= H) iy1 = H - 1;

            for (int32_t y = iy0; y <= iy1; ++y) {
                for (int32_t x = ix0; x <= ix1; ++x) {
                    int32_t idx = y * W + x;
                    if (!hit_hi[idx]) {
                        if (r_ink <= 0) continue;
                        int nidx = -1;
                        for (int dy = -r_ink; dy <= r_ink && nidx < 0; ++dy) {
                            int yy = y + dy;
                            if (yy < 0 || yy >= H) continue;
                            for (int dx = -r_ink; dx <= r_ink; ++dx) {
                                if (dx*dx + dy*dy > r_ink*r_ink) continue;
                                int xx = x + dx;
                                if (xx >= 0 && xx < W && hit_hi[yy * W + xx]) { nidx = yy * W + xx; break; }
                            }
                        }
                        if (nidx >= 0) {
                            uint8_t or_ = ink_r, og_ = ink_g, ob_ = ink_b;
                            if (style == 6) {
                                or_ = (uint8_t)(raw_rgb[nidx*3+0] * 0.38f + 18.0f);
                                og_ = (uint8_t)(raw_rgb[nidx*3+1] * 0.36f + 16.0f);
                                ob_ = (uint8_t)(raw_rgb[nidx*3+2] * 0.42f + 22.0f);
                            } else if (style == 3) {
                                or_ = (uint8_t)(raw_rgb[nidx*3+0] * 0.25f + ink_r * 0.75f);
                                og_ = (uint8_t)(raw_rgb[nidx*3+1] * 0.25f + ink_g * 0.75f);
                                ob_ = (uint8_t)(raw_rgb[nidx*3+2] * 0.25f + ink_b * 0.75f);
                            }
                            if (raw_a[idx] > 0) {
                                float fa = (float)raw_a[idx] / 255.0f;
                                post_rgb[idx*3+0] = (uint8_t)clampf((float)raw_rgb[idx*3+0] * fa + (float)or_ * (1.0f - fa), 0.0f, 255.0f);
                                post_rgb[idx*3+1] = (uint8_t)clampf((float)raw_rgb[idx*3+1] * fa + (float)og_ * (1.0f - fa), 0.0f, 255.0f);
                                post_rgb[idx*3+2] = (uint8_t)clampf((float)raw_rgb[idx*3+2] * fa + (float)ob_ * (1.0f - fa), 0.0f, 255.0f);
                                uint8_t oa = (style == 6) ? 215 : 255;
                                if (oa > post_a[idx]) post_a[idx] = oa;
                            } else {
                                post_rgb[idx*3+0] = or_; post_rgb[idx*3+1] = og_; post_rgb[idx*3+2] = ob_;
                                post_a[idx] = (style == 6) ? 215 : 255;
                            }
                            if (albedo_hi) {
                                albedo_hi[idx*4+0] = or_; albedo_hi[idx*4+1] = og_; albedo_hi[idx*4+2] = ob_; albedo_hi[idx*4+3] = post_a[idx];
                            }
                        }
                    } else {
                        float d0 = depth_hi[idx];
                        int32_t m0 = mat_hi[idx] & 0xffff;
                        float max_dz = 0.0f;
                        int mat_edge = 0;
                        int norm_edge = 0;
                        if (y > 0) { float dz = fabsf(d0 - depth_hi[(y-1)*W+x]); max_dz = maxf(max_dz, dz); if ((mat_hi[(y-1)*W+x] & 0xffff) != m0 && dz > 0.03f) mat_edge = 1; }
                        if (y < H-1) { float dz = fabsf(d0 - depth_hi[(y+1)*W+x]); max_dz = maxf(max_dz, dz); if ((mat_hi[(y+1)*W+x] & 0xffff) != m0 && dz > 0.03f) mat_edge = 1; }
                        if (x > 0) { float dz = fabsf(d0 - depth_hi[y*W+x-1]); max_dz = maxf(max_dz, dz); if ((mat_hi[y*W+x-1] & 0xffff) != m0 && dz > 0.03f) mat_edge = 1; }
                        if (x < W-1) { float dz = fabsf(d0 - depth_hi[y*W+x+1]); max_dz = maxf(max_dz, dz); if ((mat_hi[y*W+x+1] & 0xffff) != m0 && dz > 0.03f) mat_edge = 1; }
                        if (normal_hi && (style == 2 || style == 3 || style == 5)) {
                            float nx0 = normal_hi[idx*3+0], ny0 = normal_hi[idx*3+1], nz0 = normal_hi[idx*3+2];
                            float min_ndot = 1.0f;
                            const int nbs[4] = {
                                (y > 0) ? (y-1)*W+x : -1,
                                (y < H-1) ? (y+1)*W+x : -1,
                                (x > 0) ? y*W+x-1 : -1,
                                (x < W-1) ? y*W+x+1 : -1
                            };
                            for (int k = 0; k < 4; ++k) {
                                int nidx = nbs[k];
                                if (nidx >= 0 && hit_hi[nidx]) {
                                    float nd = nx0 * normal_hi[nidx*3+0] + ny0 * normal_hi[nidx*3+1] + nz0 * normal_hi[nidx*3+2];
                                    if (nd < min_ndot) min_ndot = nd;
                                }
                            }
                            float nd_thr = (style == 5) ? 0.62f : ((style == 2) ? 0.58f : 0.48f);
                            if (min_ndot < nd_thr) norm_edge = 1;
                        }
                        if (max_dz > crease_thr || ((style == 2 || style == 5) && mat_edge) || norm_edge) {
                            if (style == 6) {
                                post_rgb[idx*3+0] = (uint8_t)(post_rgb[idx*3+0] * 0.62f);
                                post_rgb[idx*3+1] = (uint8_t)(post_rgb[idx*3+1] * 0.60f);
                                post_rgb[idx*3+2] = (uint8_t)(post_rgb[idx*3+2] * 0.66f);
                            } else if (style == 3) {
                                post_rgb[idx*3+0] = (uint8_t)(post_rgb[idx*3+0] * 0.58f);
                                post_rgb[idx*3+1] = (uint8_t)(post_rgb[idx*3+1] * 0.55f);
                                post_rgb[idx*3+2] = (uint8_t)(post_rgb[idx*3+2] * 0.65f);
                            } else {
                                float keep = 1.0f - crease_blend;
                                post_rgb[idx*3+0] = (uint8_t)(post_rgb[idx*3+0] * keep + ink_r * crease_blend);
                                post_rgb[idx*3+1] = (uint8_t)(post_rgb[idx*3+1] * keep + ink_g * crease_blend);
                                post_rgb[idx*3+2] = (uint8_t)(post_rgb[idx*3+2] * keep + ink_b * crease_blend);
                            }
                        }
                    }
                }
            }

            // Fast 2-pass separable bloom on emissive buffer (tight hit bbox only)
            if (em_hi && has_em) {
                int rad = 2 * ssaa;
                int32_t bx0 = hx0 - rad; if (bx0 < 0) bx0 = 0;
                int32_t bx1 = hx1 + rad; if (bx1 >= W) bx1 = W - 1;
                int32_t by0 = hy0 - rad; if (by0 < 0) by0 = 0;
                int32_t by1 = hy1 + rad; if (by1 >= H) by1 = H - 1;
                if (!scratch) tmp_em = (float*)calloc(N * 3, sizeof(float));
                for (int32_t y = hy0; y <= hy1; ++y) {
                    for (int32_t x = bx0; x <= bx1; ++x) {
                        float sr=0, sg=0, sb=0, sw=0;
                        for (int k = -rad; k <= rad; ++k) {
                            int xx = x + k;
                            if (xx < 0 || xx >= W) continue;
                            float w = 1.0f - fabsf((float)k) / (float)(rad + 1);
                            sw += w;
                            if (xx >= hx0 && xx <= hx1) {
                                int id = (y * W + xx) * 3;
                                sr += em_hi[id]*w; sg += em_hi[id+1]*w; sb += em_hi[id+2]*w;
                            }
                        }
                        int id = (y * W + x) * 3;
                        tmp_em[id] = sr/sw; tmp_em[id+1] = sg/sw; tmp_em[id+2] = sb/sw;
                    }
                }
                for (int32_t y = by0; y <= by1; ++y) {
                    for (int32_t x = bx0; x <= bx1; ++x) {
                        float sr=0, sg=0, sb=0, sw=0;
                        for (int k = -rad; k <= rad; ++k) {
                            int yy = y + k;
                            if (yy < 0 || yy >= H) continue;
                            float w = 1.0f - fabsf((float)k) / (float)(rad + 1);
                            sw += w;
                            if (yy >= hy0 && yy <= hy1) {
                                int id = (yy * W + x) * 3;
                                sr += tmp_em[id]*w; sg += tmp_em[id+1]*w; sb += tmp_em[id+2]*w;
                            }
                        }
                        int idx = y * W + x;
                        float br = (sr/sw) * bloom_gain, bg = (sg/sw) * bloom_gain, bb = (sb/sw) * bloom_gain;
                        float m_glow = maxf(br, maxf(bg, bb));
                        if (m_glow > 0.04f) {
                            post_rgb[idx*3+0] = (uint8_t)clampf((float)post_rgb[idx*3+0] + br * 255.0f, 0.0f, 255.0f);
                            post_rgb[idx*3+1] = (uint8_t)clampf((float)post_rgb[idx*3+1] + bg * 255.0f, 0.0f, 255.0f);
                            post_rgb[idx*3+2] = (uint8_t)clampf((float)post_rgb[idx*3+2] + bb * 255.0f, 0.0f, 255.0f);
                            uint8_t ga = (uint8_t)clampf(m_glow * 185.0f, 0.0f, 255.0f);
                            if (ga > post_a[idx]) post_a[idx] = ga;
                        }
                    }
                }
                if (!scratch) free(tmp_em);
            }
        }

        // Downsample ssaa x ssaa -> output
        for (int32_t y = 0; y < H_out; ++y) {
            for (int32_t x = 0; x < W_out; ++x) {
                int32_t oidx = y * W_out + x;
                if (ssaa == 1) {
                    out_rgba[oidx*4+0] = post_rgb[oidx*3+0];
                    out_rgba[oidx*4+1] = post_rgb[oidx*3+1];
                    out_rgba[oidx*4+2] = post_rgb[oidx*3+2];
                    out_rgba[oidx*4+3] = post_a[oidx];
                    if (out_depth) out_depth[oidx] = depth_hi[oidx];
                    if (out_mat) out_mat[oidx] = mat_hi[oidx];
                    if (out_normal_xyz) {
                        if (hit_hi[oidx]) {
                            out_normal_xyz[oidx*3+0] = normal_hi[oidx*3+0];
                            out_normal_xyz[oidx*3+1] = normal_hi[oidx*3+1];
                            out_normal_xyz[oidx*3+2] = normal_hi[oidx*3+2];
                        } else {
                            out_normal_xyz[oidx*3+0] = 0.0f;
                            out_normal_xyz[oidx*3+1] = 0.0f;
                            out_normal_xyz[oidx*3+2] = 0.0f;
                        }
                    }
                    if (out_albedo_rgba) {
                        out_albedo_rgba[oidx*4+0] = albedo_hi[oidx*4+0];
                        out_albedo_rgba[oidx*4+1] = albedo_hi[oidx*4+1];
                        out_albedo_rgba[oidx*4+2] = albedo_hi[oidx*4+2];
                        out_albedo_rgba[oidx*4+3] = albedo_hi[oidx*4+3];
                    }
                    if (out_emissive_rgb) {
                        if (hit_hi[oidx] && em_hi) {
                            out_emissive_rgb[oidx*3+0] = em_hi[oidx*3+0];
                            out_emissive_rgb[oidx*3+1] = em_hi[oidx*3+1];
                            out_emissive_rgb[oidx*3+2] = em_hi[oidx*3+2];
                        } else {
                            out_emissive_rgb[oidx*3+0] = 0.0f;
                            out_emissive_rgb[oidx*3+1] = 0.0f;
                            out_emissive_rgb[oidx*3+2] = 0.0f;
                        }
                    }
                } else {
                    float sr=0, sg=0, sb=0, sa=0;
                    float ar=0, ag=0, ab=0, aa=0;
                    float nx=0, ny=0, nz=0;
                    int hit_cnt = 0;
                    float min_d = 1e9f;
                    int32_t m_rep = 0;
                    for (int dy = 0; dy < ssaa; ++dy) {
                        for (int dx = 0; dx < ssaa; ++dx) {
                            int32_t sidx = (y * ssaa + dy) * W + (x * ssaa + dx);
                            float a = (float)post_a[sidx] / 255.0f;
                            sr += (float)post_rgb[sidx*3+0] * a;
                            sg += (float)post_rgb[sidx*3+1] * a;
                            sb += (float)post_rgb[sidx*3+2] * a;
                            sa += a;
                            if (depth_hi[sidx] < min_d) { min_d = depth_hi[sidx]; m_rep = mat_hi[sidx]; }
                            if (normal_hi && hit_hi[sidx]) {
                                nx += normal_hi[sidx*3+0];
                                ny += normal_hi[sidx*3+1];
                                nz += normal_hi[sidx*3+2];
                                hit_cnt++;
                            }
                            if (albedo_hi) {
                                float ala = (float)albedo_hi[sidx*4+3] / 255.0f;
                                ar += (float)albedo_hi[sidx*4+0] * ala;
                                ag += (float)albedo_hi[sidx*4+1] * ala;
                                ab += (float)albedo_hi[sidx*4+2] * ala;
                                aa += ala;
                            }
                        }
                    }
                    float n_sub = (float)(ssaa * ssaa);
                    float avg_a = sa / n_sub;
                    if (avg_a > 1e-4f) {
                        out_rgba[oidx*4+0] = (uint8_t)clampf(sr / sa, 0.0f, 255.0f);
                        out_rgba[oidx*4+1] = (uint8_t)clampf(sg / sa, 0.0f, 255.0f);
                        out_rgba[oidx*4+2] = (uint8_t)clampf(sb / sa, 0.0f, 255.0f);
                        out_rgba[oidx*4+3] = (uint8_t)clampf(avg_a * 255.0f, 0.0f, 255.0f);
                    } else {
                        out_rgba[oidx*4+0] = 0; out_rgba[oidx*4+1] = 0; out_rgba[oidx*4+2] = 0; out_rgba[oidx*4+3] = 0;
                    }
                    if (out_depth) out_depth[oidx] = min_d;
                    if (out_mat) out_mat[oidx] = m_rep;
                    if (out_normal_xyz) {
                        if (hit_cnt > 0) {
                            float nlen = sqrtf(nx*nx + ny*ny + nz*nz);
                            if (nlen > 1e-6f) {
                                out_normal_xyz[oidx*3+0] = nx / nlen;
                                out_normal_xyz[oidx*3+1] = ny / nlen;
                                out_normal_xyz[oidx*3+2] = nz / nlen;
                            } else {
                                out_normal_xyz[oidx*3+0] = 0.0f; out_normal_xyz[oidx*3+1] = 0.0f; out_normal_xyz[oidx*3+2] = 1.0f;
                            }
                        } else {
                            out_normal_xyz[oidx*3+0] = 0.0f; out_normal_xyz[oidx*3+1] = 0.0f; out_normal_xyz[oidx*3+2] = 0.0f;
                        }
                    }
                    if (out_albedo_rgba) {
                        float avg_aa = aa / n_sub;
                        if (avg_aa > 1e-4f) {
                            out_albedo_rgba[oidx*4+0] = (uint8_t)clampf(ar / aa, 0.0f, 255.0f);
                            out_albedo_rgba[oidx*4+1] = (uint8_t)clampf(ag / aa, 0.0f, 255.0f);
                            out_albedo_rgba[oidx*4+2] = (uint8_t)clampf(ab / aa, 0.0f, 255.0f);
                            out_albedo_rgba[oidx*4+3] = (uint8_t)clampf(avg_aa * 255.0f, 0.0f, 255.0f);
                        } else {
                            out_albedo_rgba[oidx*4+0] = 0; out_albedo_rgba[oidx*4+1] = 0;
                            out_albedo_rgba[oidx*4+2] = 0; out_albedo_rgba[oidx*4+3] = 0;
                        }
                    }
                    if (out_emissive_rgb) {
                        float er=0, eg=0, eb=0;
                        if (em_hi && hit_cnt > 0) {
                            for (int dy = 0; dy < ssaa; ++dy) {
                                for (int dx = 0; dx < ssaa; ++dx) {
                                    int32_t sidx = (y * ssaa + dy) * W + (x * ssaa + dx);
                                    if (hit_hi[sidx]) {
                                        er += em_hi[sidx*3+0];
                                        eg += em_hi[sidx*3+1];
                                        eb += em_hi[sidx*3+2];
                                    }
                                }
                            }
                            er /= (float)hit_cnt; eg /= (float)hit_cnt; eb /= (float)hit_cnt;
                        }
                        out_emissive_rgb[oidx*3+0] = er;
                        out_emissive_rgb[oidx*3+1] = eg;
                        out_emissive_rgb[oidx*3+2] = eb;
                    }
                }
            }
        }
        if (!scratch) {
            free(post_rgb);
            free(post_a);
        }
    }

    if (!scratch) {
        free(raw_rgb); free(raw_a); free(depth_hi); free(mat_hi); free(hit_hi);
        if (em_hi) free(em_hi);
        if (normal_hi) free(normal_hi);
        if (albedo_hi) free(albedo_hi);
    }
}

void ff_render_scene_ex_em(
    const FFOp* ops, int32_t n_ops,
    const float* cam_params, const float* aabb_min, const float* aabb_max,
    int32_t style, int32_t ssaa, float contrast_gain, float rim_gain, int32_t n_threads,
    uint8_t* out_rgba, float* out_depth, int32_t* out_mat,
    float* out_normal_xyz, uint8_t* out_albedo_rgba, float* out_emissive_rgb
) {
    render_scene_impl(ops, n_ops, NULL, NULL, cam_params, aabb_min, aabb_max,
                      style, ssaa, contrast_gain, rim_gain, n_threads,
                      out_rgba, out_depth, out_mat, out_normal_xyz, out_albedo_rgba, out_emissive_rgb);
}

void ff_render_scene_ex(
    const FFOp* ops, int32_t n_ops,
    const float* cam_params, const float* aabb_min, const float* aabb_max,
    int32_t style, int32_t ssaa, float contrast_gain, float rim_gain, int32_t n_threads,
    uint8_t* out_rgba, float* out_depth, int32_t* out_mat,
    float* out_normal_xyz, uint8_t* out_albedo_rgba
) {
    render_scene_impl(ops, n_ops, NULL, NULL, cam_params, aabb_min, aabb_max,
                      style, ssaa, contrast_gain, rim_gain, n_threads,
                      out_rgba, out_depth, out_mat, out_normal_xyz, out_albedo_rgba, NULL);
}

void ff_render_scene_cached_em(
    const FFFieldCache* cache,
    FFRenderScratch* scratch,
    const float* cam_params, const float* aabb_min, const float* aabb_max,
    int32_t style, int32_t ssaa, float contrast_gain, float rim_gain,
    int32_t n_threads, uint8_t* out_rgba, float* out_depth, int32_t* out_mat,
    float* out_normal_xyz, uint8_t* out_albedo_rgba, float* out_emissive_rgb
) {
    render_scene_impl(cache ? cache->ops_owned : NULL, cache ? cache->n_ops : 0,
                      cache, scratch, cam_params, aabb_min, aabb_max,
                      style, ssaa, contrast_gain, rim_gain, n_threads,
                      out_rgba, out_depth, out_mat, out_normal_xyz, out_albedo_rgba, out_emissive_rgb);
}

void ff_render_scene_cached(
    const FFFieldCache* cache,
    FFRenderScratch* scratch,
    const float* cam_params, const float* aabb_min, const float* aabb_max,
    int32_t style, int32_t ssaa, float contrast_gain, float rim_gain,
    int32_t n_threads, uint8_t* out_rgba, float* out_depth, int32_t* out_mat,
    float* out_normal_xyz, uint8_t* out_albedo_rgba
) {
    render_scene_impl(cache ? cache->ops_owned : NULL, cache ? cache->n_ops : 0,
                      cache, scratch, cam_params, aabb_min, aabb_max,
                      style, ssaa, contrast_gain, rim_gain, n_threads,
                      out_rgba, out_depth, out_mat, out_normal_xyz, out_albedo_rgba, NULL);
}

void ff_render_scene(
    const FFOp* ops, int32_t n_ops,
    const float* cam_params, const float* aabb_min, const float* aabb_max,
    int32_t style, int32_t ssaa, float contrast_gain, float rim_gain, int32_t n_threads,
    uint8_t* out_rgba, float* out_depth, int32_t* out_mat
) {
    ff_render_scene_ex(ops, n_ops, cam_params, aabb_min, aabb_max,
                       style, ssaa, contrast_gain, rim_gain, n_threads,
                       out_rgba, out_depth, out_mat, NULL, NULL);
}

int ff_parse_channels(const char* spec, uint32_t* out_mask) {
    if (!spec || !spec[0] || !out_mask) return 0;
    uint32_t mask = 0;
    const char* p = spec;
    while (*p) {
        while (*p == ' ' || *p == '\t' || *p == ',') p++;
        if (!*p) break;
        const char* s = p;
        while (*p && *p != ',') p++;
        const char* e = p;
        while (e > s && (e[-1] == ' ' || e[-1] == '\t')) e--;
        size_t len = (size_t)(e - s);
        if (len == 0) return 0;
        if (len == 3 && strncmp(s, "all", 3) == 0) mask |= 0x3Fu;
        else if (len == 6 && strncmp(s, "normal", 6) == 0) mask |= (1u << 0);
        else if (len == 5 && strncmp(s, "depth", 5) == 0) mask |= (1u << 1);
        else if (len == 4 && strncmp(s, "mask", 4) == 0) mask |= (1u << 2);
        else if (len == 2 && strncmp(s, "id", 2) == 0) mask |= (1u << 3);
        else if (len == 6 && strncmp(s, "albedo", 6) == 0) mask |= (1u << 4);
        else if (len == 8 && strncmp(s, "emissive", 8) == 0) mask |= (1u << 5);
        else return 0;
        if (*p == ',') p++;
    }
    if (mask == 0) return 0;
    *out_mask = mask;
    return 1;
}

void ff_compute_depth_range(const float* depth, int32_t n_px, float* io_near, float* io_far) {
    if (!depth || n_px <= 0 || !io_near || !io_far) return;
    for (int32_t i = 0; i < n_px; ++i) {
        float d = depth[i];
        if (d < 1e8f) {
            if (d < *io_near) *io_near = d;
            if (d > *io_far) *io_far = d;
        }
    }
}

void ff_encode_normal_rgba(const float* normal_xyz, const uint8_t* rgba, int32_t n_px, uint8_t* out_rgba) {
    for (int32_t i = 0; i < n_px; ++i) {
        uint8_t a = rgba ? rgba[i * 4 + 3] : 255;
        float nx = normal_xyz[i * 3 + 0];
        float ny = normal_xyz[i * 3 + 1];
        float nz = normal_xyz[i * 3 + 2];
        float l2 = nx * nx + ny * ny + nz * nz;
        if (a > 0 && l2 > 1e-6f) {
            out_rgba[i * 4 + 0] = (uint8_t)clampf((nx * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f);
            out_rgba[i * 4 + 1] = (uint8_t)clampf((ny * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f);
            out_rgba[i * 4 + 2] = (uint8_t)clampf((nz * 0.5f + 0.5f) * 255.0f, 0.0f, 255.0f);
            out_rgba[i * 4 + 3] = a;
        } else {
            out_rgba[i * 4 + 0] = 128;
            out_rgba[i * 4 + 1] = 128;
            out_rgba[i * 4 + 2] = 255;
            out_rgba[i * 4 + 3] = a;
        }
    }
}

void ff_encode_depth_rgba(const float* depth, const uint8_t* rgba, int32_t n_px, float d_near, float d_far, uint8_t* out_rgba) {
    float span = d_far - d_near;
    for (int32_t i = 0; i < n_px; ++i) {
        uint8_t a = rgba ? rgba[i * 4 + 3] : 255;
        float d = depth[i];
        if (d < 1e8f && a > 0) {
            uint8_t v = 200;
            if (span > 1e-4f) {
                float u = 1.0f - clampf((d - d_near) / span, 0.0f, 1.0f);
                v = (uint8_t)clampf(36.0f + u * 219.0f, 36.0f, 255.0f);
            }
            out_rgba[i * 4 + 0] = v;
            out_rgba[i * 4 + 1] = v;
            out_rgba[i * 4 + 2] = v;
            out_rgba[i * 4 + 3] = 255;
        } else {
            out_rgba[i * 4 + 0] = 0;
            out_rgba[i * 4 + 1] = 0;
            out_rgba[i * 4 + 2] = 0;
            out_rgba[i * 4 + 3] = 255;
        }
    }
}

void ff_encode_mask_rgba(const uint8_t* rgba, int32_t n_px, uint8_t* out_rgba) {
    for (int32_t i = 0; i < n_px; ++i) {
        uint8_t v = rgba[i * 4 + 3];
        out_rgba[i * 4 + 0] = v;
        out_rgba[i * 4 + 1] = v;
        out_rgba[i * 4 + 2] = v;
        out_rgba[i * 4 + 3] = 255;
    }
}

void ff_encode_id_rgba(const int32_t* mat_ids, const float* depth, int32_t n_px, uint8_t* out_rgba) {
    for (int32_t i = 0; i < n_px; ++i) {
        float d = depth ? depth[i] : 0.0f;
        int32_t raw = mat_ids[i];
        if (d >= 1e8f || raw == 0) {
            out_rgba[i * 4 + 0] = 0;
            out_rgba[i * 4 + 1] = 0;
            out_rgba[i * 4 + 2] = 0;
            out_rgba[i * 4 + 3] = 0;
            continue;
        }
        int32_t key = (raw >> 16) ? (raw >> 16) : (raw & 0xFFFF);
        float h = fmodf((float)key * 0.61803398875f, 1.0f);
        if (h < 0.0f) h += 1.0f;
        float s = 0.78f;
        float v = (key & 1) ? 0.94f : 0.78f;
        float hf = h * 6.0f;
        int sector = (int)hf;
        float f = hf - (float)sector;
        float p = v * (1.0f - s);
        float q = v * (1.0f - s * f);
        float t = v * (1.0f - s * (1.0f - f));
        float r = 0, g = 0, b = 0;
        switch (sector % 6) {
            case 0: r = v; g = t; b = p; break;
            case 1: r = q; g = v; b = p; break;
            case 2: r = p; g = v; b = t; break;
            case 3: r = p; g = q; b = v; break;
            case 4: r = t; g = p; b = v; break;
            case 5: r = v; g = p; b = q; break;
        }
        out_rgba[i * 4 + 0] = (uint8_t)clampf(r * 255.0f, 0.0f, 255.0f);
        out_rgba[i * 4 + 1] = (uint8_t)clampf(g * 255.0f, 0.0f, 255.0f);
        out_rgba[i * 4 + 2] = (uint8_t)clampf(b * 255.0f, 0.0f, 255.0f);
        out_rgba[i * 4 + 3] = 255;
    }
}

void ff_encode_emissive_rgba(const float* em_rgb, const uint8_t* rgba, int32_t n_px, uint8_t* out_rgba) {
    for (int32_t i = 0; i < n_px; ++i) {
        uint8_t a = rgba ? rgba[i * 4 + 3] : 255;
        if (a > 0 && em_rgb) {
            out_rgba[i * 4 + 0] = (uint8_t)clampf(em_rgb[i * 3 + 0] * 255.0f, 0.0f, 255.0f);
            out_rgba[i * 4 + 1] = (uint8_t)clampf(em_rgb[i * 3 + 1] * 255.0f, 0.0f, 255.0f);
            out_rgba[i * 4 + 2] = (uint8_t)clampf(em_rgb[i * 3 + 2] * 255.0f, 0.0f, 255.0f);
            out_rgba[i * 4 + 3] = a;
        } else {
            out_rgba[i * 4 + 0] = 0;
            out_rgba[i * 4 + 1] = 0;
            out_rgba[i * 4 + 2] = 0;
            out_rgba[i * 4 + 3] = 0;
        }
    }
}

// --- Native SDF-Coupled Aegis Shield VFX ---
typedef struct {
    const FFOp* ops;
    int32_t n_ops;
    const float* hero_depth;
    vec3 eye, right, up, fwd;
    float ortho_w, ortho_h;
    int32_t W, H;
    vec3 bmin, bmax;
    float t_phase;
    uint8_t* out_rgba;
    int32_t y_start, y_end;
} AegisJob;

static void* worker_aegis(void* arg) {
    AegisJob* j = (AegisJob*)arg;
    const float tau = 6.2831853f * j->t_phase;
    const int N_SLICE = 44;

    for (int32_t y = j->y_start; y < j->y_end; ++y) {
        float py = 0.5f - ((float)y + 0.5f) / (float)j->H;
        for (int32_t x = 0; x < j->W; ++x) {
            int32_t idx = y * j->W + x;
            float px = ((float)x + 0.5f) / (float)j->W - 0.5f;
            vec3 orig = v_add(j->eye, v_add(v_mul(j->right, px * j->ortho_w), v_mul(j->up, py * j->ortho_h)));
            float tmin, tmax;
            if (!ray_aabb(orig, j->fwd, j->bmin, j->bmax, &tmin, &tmax)) continue;
            float t1 = minf(tmax, j->hero_depth[idx]);
            if (t1 <= tmin) continue;

            float ar=0, ag=0, ab=0, aa=0;
            for (int s = 0; s < N_SLICE; ++s) {
                float frac = ((float)s + 0.5f) / (float)N_SLICE;
                float ts = tmin + (t1 - tmin) * frac;
                vec3 p = v_add(orig, v_mul(j->fwd, ts));
                float d_hero = eval_sdf(p, j->ops, j->n_ops, NULL);
                float sh_err = fabsf(d_hero - 0.13f) / 0.028f;
                float shell = expf(-sh_err * sh_err);

                float wave = 0.55f + 0.45f * sinf(p.y * 14.0f - tau * 2.0f + sinf(p.x * 8.0f));
                float lat = 0.65f + 0.35f * cosf((p.x + p.z) * 18.0f + tau);
                float r_xz = sqrtf(p.x * p.x + p.z * p.z);
                float ring_r = (r_xz - 0.68f) / 0.042f;
                float ring_y = (p.y - 0.04f) / 0.038f;
                float ring = expf(-ring_r * ring_r) * expf(-ring_y * ring_y);

                float dens = clampf(shell * wave * lat * 0.22f + ring * 0.58f, 0.0f, 0.85f);
                if (dens < 0.005f) continue;

                float gf = clampf(ring * 0.70f + shell * 0.18f, 0.0f, 1.0f);
                float cr = 0.22f * (1.0f - gf) + 1.00f * gf;
                float cg = 0.88f * (1.0f - gf) + 0.86f * gf;
                float cb = 1.00f * (1.0f - gf) + 0.36f * gf;

                float tr = 1.0f - aa;
                ar += tr * cr * dens;
                ag += tr * cg * dens;
                ab += tr * cb * dens;
                aa += tr * dens * 0.82f;
            }
            float ac = clampf(aa, 0.0f, 0.92f);
            if (ac > 1e-4f) {
                float div = maxf(ac, 0.15f);
                j->out_rgba[idx*4+0] = (uint8_t)clampf((ar / div) * 255.0f, 0.0f, 255.0f);
                j->out_rgba[idx*4+1] = (uint8_t)clampf((ag / div) * 255.0f, 0.0f, 255.0f);
                j->out_rgba[idx*4+2] = (uint8_t)clampf((ab / div) * 255.0f, 0.0f, 255.0f);
                j->out_rgba[idx*4+3] = (uint8_t)clampf(ac * 255.0f, 0.0f, 255.0f);
            }
        }
    }
    return NULL;
}

void ff_render_vfx_aegis(
    const FFOp* hero_ops, int32_t n_ops, const float* hero_depth,
    const float* cam_params, const float* aabb_min, const float* aabb_max,
    float t_phase, int32_t n_threads, uint8_t* out_rgba
) {
    int32_t W = (int32_t)cam_params[14], H = (int32_t)cam_params[15];
    memset(out_rgba, 0, (size_t)W * (size_t)H * 4);
    n_threads = ff_thread_budget(n_threads);

    vec3 eye = v3(cam_params[0], cam_params[1], cam_params[2]);
    vec3 right = v3(cam_params[3], cam_params[4], cam_params[5]);
    vec3 up = v3(cam_params[6], cam_params[7], cam_params[8]);
    vec3 fwd = v3(cam_params[9], cam_params[10], cam_params[11]);
    vec3 bmin = v3(aabb_min[0] - 0.28f, aabb_min[1] - 0.05f, aabb_min[2] - 0.28f);
    vec3 bmax = v3(aabb_max[0] + 0.28f, aabb_max[1] + 0.28f, aabb_max[2] + 0.28f);

    pthread_t th[10];
    AegisJob jobs[10];
    int32_t rows = (H + n_threads - 1) / n_threads;
    int used = 0;
    for (int t = 0; t < n_threads; ++t) {
        int32_t ys = t * rows;
        if (ys >= H) break;
        int32_t ye = minf(ys + rows, H);
        jobs[used] = (AegisJob){hero_ops, n_ops, hero_depth, eye, right, up, fwd, cam_params[12], cam_params[13], W, H, bmin, bmax, t_phase, out_rgba, ys, ye};
        if (pthread_create(&th[used], NULL, worker_aegis, &jobs[used]) == 0) used++;
        else worker_aegis(&jobs[used]);
    }
    for (int t = 0; t < used; ++t) pthread_join(th[t], NULL);
}

// --- Native Depth-Occluded 4D Ember Slash VFX ---
typedef struct {
    const float* hero_depth;
    vec3 eye, right, up, fwd;
    float ortho_w, ortho_h;
    int32_t W, H;
    vec3 pivot;
    float head_ang, prog, tilt, radius;
    uint8_t* out_rgba;
    int32_t y_start, y_end;
} SlashJob;

static void* worker_slash(void* arg) {
    SlashJob* j = (SlashJob*)arg;
    const vec3 bmin = v3(-1.35f, 0.0f, -1.10f);
    const vec3 bmax = v3(1.35f, 2.05f, 1.45f);
    const int N_SLICE = 36;
    const float arc_len = 1.65f;

    for (int32_t y = j->y_start; y < j->y_end; ++y) {
        float py = 0.5f - ((float)y + 0.5f) / (float)j->H;
        for (int32_t x = 0; x < j->W; ++x) {
            int32_t idx = y * j->W + x;
            float px = ((float)x + 0.5f) / (float)j->W - 0.5f;
            vec3 orig = v_add(j->eye, v_add(v_mul(j->right, px * j->ortho_w), v_mul(j->up, py * j->ortho_h)));
            float tmin, tmax;
            if (!ray_aabb(orig, j->fwd, bmin, bmax, &tmin, &tmax)) continue;
            float t1 = minf(tmax, j->hero_depth[idx] + 0.02f);
            if (t1 <= tmin) continue;

            float ar=0, ag=0, ab=0, aa=0;
            for (int s = 0; s < N_SLICE; ++s) {
                float frac = ((float)s + 0.5f) / (float)N_SLICE;
                float ts = tmin + (t1 - tmin) * frac;
                vec3 p = v_add(orig, v_mul(j->fwd, ts));
                vec3 q = v_sub(p, j->pivot);

                float ang = atan2f(-q.x, q.z);
                float plane_y = q.y - (j->tilt * q.x + 0.05f);
                float r_xz = sqrtf(q.x * q.x + q.z * q.z);

                float d_ang = fmodf(j->head_ang - ang + 3.1415926f + 6.2831853f, 6.2831853f) - 3.1415926f;
                if (d_ang < -0.18f || d_ang > arc_len + 0.25f) continue;

                float lead_e = maxf(0.0f, -d_ang) / 0.09f;
                float tail_e = maxf(0.0f, d_ang - arc_len) / 0.16f;
                float in_arc = expf(-lead_e * lead_e) * expf(-tail_e * tail_e);

                float trail_u = clampf(d_ang / arc_len, 0.0f, 1.0f);
                float r_mid = j->radius - 0.12f * trail_u;
                float r_thick = 0.21f * (1.0f - 0.55f * trail_u);
                float rad_e = (r_xz - r_mid) / maxf(r_thick, 0.04f);
                float radial = expf(-rad_e * rad_e);
                float py_e = plane_y / (0.075f + 0.065f * trail_u);
                float flat_y = expf(-py_e * py_e);

                float turb = fbm3(v_add(v_mul(p, 4.4f), v3(0, j->prog * 3.0f, 0)), 2);
                float erode = clampf(1.0f - trail_u * 0.62f + turb * 0.55f, 0.0f, 1.2f);
                float dens = clampf(in_arc * radial * flat_y * erode * 0.52f, 0.0f, 0.95f);
                if (dens < 0.005f) continue;

                float heat = clampf((1.0f - trail_u * 0.85f) * (0.6f + 0.6f * radial), 0.0f, 1.0f);
                float cr = clampf(0.88f + 0.35f * heat, 0.0f, 1.0f);
                float cg = clampf(0.16f + 0.84f * powf(heat, 1.55f), 0.0f, 1.0f);
                float cb = clampf(0.04f + 0.68f * powf(heat, 3.1f), 0.0f, 1.0f);

                float tr = 1.0f - aa;
                ar += tr * cr * dens;
                ag += tr * cg * dens;
                ab += tr * cb * dens;
                aa += tr * dens * 0.88f;
            }
            float ac = clampf(aa, 0.0f, 0.95f);
            if (ac > 1e-4f) {
                float div = maxf(ac, 0.18f);
                j->out_rgba[idx*4+0] = (uint8_t)clampf((ar / div) * 255.0f, 0.0f, 255.0f);
                j->out_rgba[idx*4+1] = (uint8_t)clampf((ag / div) * 255.0f, 0.0f, 255.0f);
                j->out_rgba[idx*4+2] = (uint8_t)clampf((ab / div) * 255.0f, 0.0f, 255.0f);
                j->out_rgba[idx*4+3] = (uint8_t)clampf(ac * 255.0f, 0.0f, 255.0f);
            }
        }
    }
    return NULL;
}

void ff_render_vfx_slash(
    const float* cam_params, const float* hero_depth,
    const float* pivot_xyz, float head_ang, float prog, float tilt, float radius,
    int32_t n_threads, uint8_t* out_rgba
) {
    int32_t W = (int32_t)cam_params[14], H = (int32_t)cam_params[15];
    memset(out_rgba, 0, (size_t)W * (size_t)H * 4);
    n_threads = ff_thread_budget(n_threads);

    vec3 eye = v3(cam_params[0], cam_params[1], cam_params[2]);
    vec3 right = v3(cam_params[3], cam_params[4], cam_params[5]);
    vec3 up = v3(cam_params[6], cam_params[7], cam_params[8]);
    vec3 fwd = v3(cam_params[9], cam_params[10], cam_params[11]);
    vec3 piv = v3(pivot_xyz[0], pivot_xyz[1], pivot_xyz[2]);

    pthread_t th[10];
    SlashJob jobs[10];
    int32_t rows = (H + n_threads - 1) / n_threads;
    int used = 0;
    for (int t = 0; t < n_threads; ++t) {
        int32_t ys = t * rows;
        if (ys >= H) break;
        int32_t ye = minf(ys + rows, H);
        jobs[used] = (SlashJob){hero_depth, eye, right, up, fwd, cam_params[12], cam_params[13], W, H, piv, head_ang, prog, tilt, radius, out_rgba, ys, ye};
        if (pthread_create(&th[used], NULL, worker_slash, &jobs[used]) == 0) used++;
        else worker_slash(&jobs[used]);
    }
    for (int t = 0; t < used; ++t) pthread_join(th[t], NULL);
}

// --- Native Voxel Grid Sampler ---
void ff_sample_voxels(
    const FFOp* ops, int32_t n_ops,
    const float* aabb_min, const float* aabb_max,
    int32_t rx, int32_t ry, int32_t rz,
    uint8_t* out_occ, int32_t* out_mat, uint8_t* out_rgb
) {
    DistanceField field=prepare_field(ops,n_ops,1);
    float dx = (aabb_max[0] - aabb_min[0]) / maxf((float)(rx - 1), 1.0f);
    float dy = (aabb_max[1] - aabb_min[1]) / maxf((float)(ry - 1), 1.0f);
    float dz = (aabb_max[2] - aabb_min[2]) / maxf((float)(rz - 1), 1.0f);
    float thresh = sqrtf(dx*dx + dy*dy + dz*dz) * 0.28f;

    for (int32_t ix = 0; ix < rx; ++ix) {
        float px = aabb_min[0] + dx * ix;
        for (int32_t iy = 0; iy < ry; ++iy) {
            float py = aabb_min[1] + dy * iy;
            for (int32_t iz = 0; iz < rz; ++iz) {
                float pz = aabb_min[2] + dz * iz;
                int32_t idx = (ix * ry + iy) * rz + iz;
                int32_t m = 0;
                vec3 p = v3(px, py, pz);
                float d = query_sdf(p, &field, &m);
                if (d <= thresh) {
                    out_occ[idx] = 1;
                    out_mat[idx] = m;
                    MatProp mp;
                    eval_mat(p, v3(0, 1, 0), m, 0.0f, &mp);
                    out_rgb[idx*3+0] = (uint8_t)clampf((mp.base.x + mp.emissive.x * 0.45f) * 255.0f, 0.0f, 255.0f);
                    out_rgb[idx*3+1] = (uint8_t)clampf((mp.base.y + mp.emissive.y * 0.45f) * 255.0f, 0.0f, 255.0f);
                    out_rgb[idx*3+2] = (uint8_t)clampf((mp.base.z + mp.emissive.z * 0.45f) * 255.0f, 0.0f, 255.0f);
                } else {
                    out_occ[idx] = 0;
                    out_mat[idx] = 0;
                }
            }
        }
    }
    free(field.tree);
}

// --- Native 2.5D Battleground Arena Renderer ---
void ff_render_arena(int32_t W, int32_t H, uint8_t* out_rgb) {
    for (int32_t y = 0; y < H; ++y) {
        float ny = -2.0f + 4.0f * ((float)y / (float)maxf((float)(H - 1), 1.0f));
        float wz = ny * 1.65f;
        for (int32_t x = 0; x < W; ++x) {
            float wx = -3.2f + 6.4f * ((float)x / (float)maxf((float)(W - 1), 1.0f));
            vec3 p = v3(wx, 0.0f, wz);

            float row = floorf(wz * 1.4f);
            float shift = fmodf(fabsf(row), 2.0f) * 0.45f;
            float fx = fabsf(fmodf(fabsf(wx * 1.4f + shift), 1.0f) - 0.5f);
            float fz = fabsf(fmodf(fabsf(wz * 1.4f), 1.0f) - 0.5f);
            int mortar = (fx > 0.46f || fz > 0.46f);

            float tid = floorf(wx * 1.4f + shift) * 13.7f + floorf(wz * 1.4f) * 31.3f;
            float tvar = (sinf(tid) * 0.5f + 0.5f) * 0.045f;
            float sn = fbm3(v_mul(p, 2.2f), 2) * 0.035f;

            float cr = 0.115f + tvar + sn;
            float cg = 0.125f + tvar + sn;
            float cb = 0.160f + tvar + sn;
            if (mortar) { cr *= 0.58f; cg *= 0.58f; cb *= 0.58f; }

            float rc = sqrtf((wx * 0.92f)*(wx * 0.92f) + (wz * 0.92f)*(wz * 0.92f));
            float r1 = expf(-powf((rc - 1.25f) / 0.042f, 2.0f));
            float r2 = expf(-powf((rc - 1.65f) / 0.028f, 2.0f));
            float ang = atan2f(wz, wx);
            float ticks = (cosf(ang * 12.0f) > 0.65f) ? expf(-powf((rc - 1.45f) / 0.08f, 2.0f)) : 0.0f;
            float rg = clampf(r1 * 0.34f + r2 * 0.24f + ticks * 0.28f, 0.0f, 0.55f);
            cr += rg * 0.55f; cg += rg * 0.26f; cb += rg * 0.08f;

            float combat_mask = expf(-powf(rc / 2.2f, 2.0f));
            const float lxs[3] = {-1.85f, 1.95f, 0.0f};
            const float lzs[3] = {-1.10f, -0.95f, -1.75f};
            const float lrads[3] = {1.05f, 1.05f, 1.25f};
            const float lcols[3][3] = {{0.48f,0.20f,0.06f},{0.45f,0.18f,0.06f},{0.28f,0.14f,0.07f}};
            for (int k = 0; k < 3; ++k) {
                float d2 = (wx - lxs[k])*(wx - lxs[k]) + (wz - lzs[k])*(wz - lzs[k]);
                float pool = expf(-d2 / (lrads[k] * lrads[k])) * (1.0f - 0.55f * combat_mask);
                cr += pool * lcols[k][0]; cg += pool * lcols[k][1]; cb += pool * lcols[k][2];
            }

            float ed = maxf(fabsf(wx) / 3.0f, fabsf(wz) / 3.1f);
            float bn = value_noise3(v_mul(p, 3.1f)) * 0.12f;
            float rb = clampf((ed + bn - 0.82f) / 0.18f, 0.0f, 1.0f);
            float r_col_r = 0.075f + clampf(sn * 1.4f, -0.02f, 0.03f);
            float r_col_g = 0.080f + clampf(sn * 1.4f, -0.02f, 0.03f);
            float r_col_b = 0.105f + clampf(sn * 1.4f, -0.02f, 0.03f);
            cr = cr * (1.0f - rb) + r_col_r * rb;
            cg = cg * (1.0f - rb) + r_col_g * rb;
            cb = cb * (1.0f - rb) + r_col_b * rb;

            float vig = 1.0f - 0.35f * clampf((ed - 0.65f) / 0.5f, 0.0f, 1.0f);
            int32_t idx = (y * W + x) * 3;
            out_rgb[idx+0] = (uint8_t)clampf(cr * vig * 255.0f, 0.0f, 255.0f);
            out_rgb[idx+1] = (uint8_t)clampf(cg * vig * 255.0f, 0.0f, 255.0f);
            out_rgb[idx+2] = (uint8_t)clampf(cb * vig * 255.0f, 0.0f, 255.0f);
        }
    }
}

// --- Pure-C Seamless Dark-Fantasy Pixel Tiles, Props & VFX Pack ---
static inline float tile_hash_2d(int ix, int iy, int period, int seed) {
    int wx = ((ix % period) + period) % period;
    int wy = ((iy % period) + period) % period;
    uint32_t h = (uint32_t)(wx * 73856093u) ^ (uint32_t)(wy * 19349663u) ^ (uint32_t)(seed * 83492791u);
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    return (float)(h & 0xFFFFu) / 65535.0f;
}

static inline float tile_periodic_noise(float u, float v, int freq, int seed) {
    float fx = u * (float)freq;
    float fy = v * (float)freq;
    int ix = (int)floorf(fx);
    int iy = (int)floorf(fy);
    float tx = fx - (float)ix;
    float ty = fy - (float)iy;
    tx = tx * tx * (3.0f - 2.0f * tx);
    ty = ty * ty * (3.0f - 2.0f * ty);
    float c00 = tile_hash_2d(ix, iy, freq, seed);
    float c10 = tile_hash_2d(ix + 1, iy, freq, seed);
    float c01 = tile_hash_2d(ix, iy + 1, freq, seed);
    float c11 = tile_hash_2d(ix + 1, iy + 1, freq, seed);
    float a = c00 + (c10 - c00) * tx;
    float b = c01 + (c11 - c01) * tx;
    return a + (b - a) * ty;
}

void ff_render_pixel_tile(int32_t theme_id, int32_t W, int32_t H, uint8_t* out_rgb) {
    // Themes: 0=crypt, 1=forest, 2=blood, 3=sanctum, 4=heaven
    static const float BASE_C[5][3] = {
        {0.14f, 0.15f, 0.21f}, // crypt slate
        {0.11f, 0.17f, 0.14f}, // forest mossy stone
        {0.18f, 0.11f, 0.15f}, // blood crimson brick
        {0.14f, 0.12f, 0.22f}, // sanctum obsidian-violet
        {0.21f, 0.20f, 0.19f}  // heaven weathered dark marble (kept muted for gameplay readability)
    };
    static const float ACC_C[5][3] = {
        {0.58f, 0.40f, 0.16f}, // amber rune mortar / dust
        {0.20f, 0.56f, 0.28f}, // emerald moss
        {0.62f, 0.16f, 0.22f}, // dried blood vein
        {0.46f, 0.24f, 0.68f}, // arcane violet crack
        {0.72f, 0.56f, 0.24f}  // golden inlay
    };
    int tid = (theme_id >= 0 && theme_id < 5) ? theme_id : 0;

    for (int32_t y = 0; y < H; ++y) {
        float v = (float)y / (float)H;
        // 4 rows of staggered bricks/flagstones per tile so opposite edges tile cleanly
        int row = (int)floorf(v * 4.0f);
        float stagger = (row & 1) ? 0.5f : 0.0f;
        float gy = v * 4.0f - (float)row;
        for (int32_t x = 0; x < W; ++x) {
            float u = (float)x / (float)W;
            float gx_raw = u * 4.0f + stagger;
            int col = ((int)floorf(gx_raw)) & 3;
            float gx = gx_raw - floorf(gx_raw);

            float n1 = tile_periodic_noise(u, v, 8, 17 + tid * 7);
            float n2 = tile_periodic_noise(u, v, 16, 53 + tid * 11);
            float n3 = tile_periodic_noise(u, v, 32, 91 + tid * 13);

            float r = BASE_C[tid][0];
            float g = BASE_C[tid][1];
            float b = BASE_C[tid][2];

            if (tid == 1) {
                // Organic mossy meadow & soft dirt patches (no stone brick grid!)
                float n_lo = tile_periodic_noise(u, v, 4, 211);
                float patch = n_lo * 0.55f + n1 * 0.30f + n2 * 0.15f;
                float soil = clampf((0.40f - patch) * 2.8f, 0.0f, 1.0f);
                float bright = clampf((patch - 0.58f) * 2.6f, 0.0f, 1.0f);

                r = 0.09f + patch * 0.07f;
                g = 0.17f + patch * 0.13f;
                b = 0.11f + patch * 0.05f;

                // Soft soil blotches
                r = r * (1.0f - soil) + 0.15f * soil;
                g = g * (1.0f - soil) + 0.12f * soil;
                b = b * (1.0f - soil) + 0.08f * soil;

                // Gentle sunlit moss highlights
                r += bright * 0.03f;
                g += bright * 0.07f;
                b += bright * 0.02f;

                // Subtle 1px grass tuft flecks (deterministic periodic hash)
                float tuft = tile_hash_2d(x, y, W, 733);
                if (tuft > 0.965f && soil < 0.45f) {
                    r *= 1.32f; g *= 1.38f; b *= 1.22f;
                } else if (tuft < 0.045f) {
                    r *= 0.80f; g *= 0.82f; b *= 0.86f;
                }
            } else {
                float warp = (n2 - 0.5f) * 0.055f;
                float bx = gx + warp;
                float by = gy - warp;

                int is_mortar = (bx < 0.048f || bx > 0.952f || by < 0.052f || by > 0.948f);
                int is_hilite = !is_mortar && (bx < 0.095f || by < 0.10f) && (bx < 0.92f && by < 0.92f);
                int is_shadow = !is_mortar && (bx > 0.90f || by > 0.89f);

                float stone_id = tile_hash_2d(col, row, 4, 301 + tid * 19);
                float shade = 0.86f + stone_id * 0.28f + (n1 - 0.5f) * 0.16f + (n3 - 0.5f) * 0.10f;

                float crack = fabsf((gx - 0.5f) * 0.9f + (gy - 0.5f) * 0.5f + (n2 - 0.5f) * 0.35f);
                int has_crack = (!is_mortar && stone_id > 0.55f && crack < 0.022f);

                r = BASE_C[tid][0] * shade;
                g = BASE_C[tid][1] * shade;
                b = BASE_C[tid][2] * shade;

                if (is_mortar) {
                    r *= 0.42f; g *= 0.42f; b *= 0.46f;
                    if (n2 > 0.72f) {
                        r += ACC_C[tid][0] * 0.10f; g += ACC_C[tid][1] * 0.10f; b += ACC_C[tid][2] * 0.10f;
                    }
                } else {
                    if (is_hilite) { r *= 1.24f; g *= 1.22f; b *= 1.20f; }
                    if (is_shadow) { r *= 0.70f; g *= 0.68f; b *= 0.78f; }
                    if (has_crack) { r *= 0.55f; g *= 0.52f; b *= 0.60f; }
                }

                if (tid == 2 && has_crack) {
                    r += ACC_C[2][0] * 0.22f; g += ACC_C[2][1] * 0.08f; b += ACC_C[2][2] * 0.10f;
                } else if (tid == 3 && is_mortar && n2 > 0.68f) {
                    r += ACC_C[3][0] * 0.18f; g += ACC_C[3][1] * 0.12f; b += ACC_C[3][2] * 0.24f;
                } else if (tid == 4 && is_mortar && n2 > 0.55f) {
                    r += ACC_C[4][0] * 0.18f; g += ACC_C[4][1] * 0.15f; b += ACC_C[4][2] * 0.08f;
                } else if (tid == 0 && stone_id < 0.15f && fabsf(gx - 0.5f) < 0.05f && fabsf(gy - 0.5f) < 0.05f) {
                    r += ACC_C[0][0] * 0.20f; g += ACC_C[0][1] * 0.14f; b += ACC_C[0][2] * 0.06f;
                }
            }

            // Ordered Bayer dither + dark-fantasy palette snap
            float dv = BAYER4[y & 3][x & 3] * (tid == 1 ? 6.0f : 10.0f);
            uint8_t q[3];
            pix_quantize_rgb((int)(r * 255.0f + dv), (int)(g * 255.0f + dv), (int)(b * 255.0f + dv), 0, q);
            size_t o = ((size_t)y * (size_t)W + (size_t)x) * 3;
            out_rgb[o+0] = q[0];
            out_rgb[o+1] = q[1];
            out_rgb[o+2] = q[2];
        }
    }
}

static void add_cell_outline(uint8_t* rgba, int W, int H, int ox, int oy, int cw, int ch) {
    uint8_t* occ = (uint8_t*)malloc((size_t)cw * (size_t)ch);
    for (int y = 0; y < ch; ++y) {
        for (int x = 0; x < cw; ++x) {
            occ[y * cw + x] = rgba[((oy + y) * W + (ox + x)) * 4 + 3] > 128 ? 1 : 0;
        }
    }
    for (int y = 0; y < ch; ++y) {
        for (int x = 0; x < cw; ++x) {
            int i = y * cw + x;
            if (occ[i]) continue;
            int nb = (y > 0 && occ[(y-1)*cw+x]) || (y < ch-1 && occ[(y+1)*cw+x]) ||
                     (x > 0 && occ[y*cw+x-1]) || (x < cw-1 && occ[y*cw+x+1]);
            if (nb) {
                int id = ((oy + y) * W + (ox + x)) * 4;
                rgba[id+0] = 14; rgba[id+1] = 10; rgba[id+2] = 22; rgba[id+3] = 255;
            }
        }
    }
    free(occ);
}

static void add_prop_outline(uint8_t* rgba, int W, int H) {
    add_cell_outline(rgba, W, H, 0, 0, W, H);
}

static void stamp_pix_quant(uint8_t* rgba, int W, int H, int x, int y, float rf, float gf, float bf, uint8_t a) {
    if (x < 0 || x >= W || y < 0 || y >= H) return;
    float dv = BAYER4[y & 3][x & 3] * 10.0f;
    uint8_t q[3];
    pix_quantize_rgb((int)(rf * 255.0f + dv), (int)(gf * 255.0f + dv), (int)(bf * 255.0f + dv), 0, q);
    int i = (y * W + x) * 4;
    rgba[i+0] = q[0]; rgba[i+1] = q[1]; rgba[i+2] = q[2]; rgba[i+3] = a;
}

static void draw_pixel_flame(uint8_t* rgba, int W, int H, int ox, int oy, int cell,
                             float bx, float by, float fw, float fh, float tau,
                             const float fl_col[3], float rim_boost) {
    // Multi-tongue curling looping fire + hot white-gold core + rising pixel sparks
    for (int py = 0; py < cell; ++py) {
        float v = (float)py / (float)(cell - 1);
        float fy = (by - v) / maxf(fh, 0.05f); // 0 at bowl base, 1 at flame tip
        if (fy < -0.06f || fy > 1.38f) continue;
        for (int px = 0; px < cell; ++px) {
            float u = (float)px / (float)(cell - 1);
            float dx = u - bx;

            // Main center tongue + left & right dynamic tongues curling upward
            float sway0 = sinf(fy * 7.5f - tau) * 0.068f * clampf(fy, 0.0f, 1.0f)
                        + cosf(fy * 13.0f - tau * 2.0f) * 0.025f * fy;
            float env0 = (fy >= 0.0f && fy <= 1.04f)
                ? (1.0f - fabsf(dx - sway0) / maxf(fw * (1.0f - fy * 0.72f), 0.012f))
                : -1.0f;

            float f1 = fy * 1.18f;
            float sway1 = -fw * 0.42f + sinf(f1 * 6.5f - tau + 1.8f) * 0.048f;
            float env1 = (f1 >= 0.0f && f1 <= 0.92f)
                ? (1.0f - fabsf(dx - sway1) / maxf(fw * 0.56f * (1.0f - f1 * 0.78f), 0.01f))
                : -1.0f;

            float f2 = fy * 1.12f;
            float sway2 = fw * 0.40f + cosf(f2 * 7.0f - tau + 0.7f) * 0.048f;
            float env2 = (f2 >= 0.0f && f2 <= 0.95f)
                ? (1.0f - fabsf(dx - sway2) / maxf(fw * 0.54f * (1.0f - f2 * 0.76f), 0.01f))
                : -1.0f;

            // Bowl base ember pool rounding the bottom
            float base_d = 1.0f - sqrtf((dx / maxf(fw * 1.05f, 0.02f))*(dx / maxf(fw * 1.05f, 0.02f)) + maxf(-fy, 0.0f) * 28.0f);
            float heat = maxf(maxf(env0, env1), maxf(env2, (fy <= 0.25f) ? base_d : -1.0f));
            heat *= clampf(1.06f - fy * 0.48f, 0.0f, 1.0f);

            // Detached rising pixel ember sparks (3 periodic looping sparks)
            int is_spark = 0;
            for (int sk = 0; sk < 3; ++sk) {
                float sp_t = fmodf(tau / 6.2831853f + (float)sk * 0.34f, 1.0f);
                float sp_y = by - fh * (0.68f + sp_t * 0.62f);
                float sp_x = bx + sinf(sp_t * 6.2831853f + (float)sk * 2.1f) * fw * 0.68f;
                int sx_px = (int)roundf(sp_x * (float)(cell - 1));
                int sy_px = (int)roundf(sp_y * (float)(cell - 1));
                if (abs(px - sx_px) <= (sk == 0 ? 1 : 0) && py == sy_px && sp_t < 0.88f) {
                    is_spark = 1;
                    heat = maxf(heat, 0.72f);
                }
            }

            if (heat > 0.14f || is_spark) {
                float core = clampf((heat - 0.56f) * 2.2f, 0.0f, 1.0f);
                float mid  = clampf((heat - 0.28f) * 2.0f, 0.0f, 1.0f);
                float r = fl_col[0] * (0.48f + 0.55f * mid) + core * (1.0f - fl_col[0]) * 0.88f + core * 0.22f;
                float g = fl_col[1] * (0.38f + 0.65f * mid) + core * (0.96f - fl_col[1]) * 0.86f + core * 0.18f;
                float b = fl_col[2] * (0.28f + 0.72f * mid) + core * (0.78f - fl_col[2]) * 0.80f;
                if (is_spark && heat < 0.82f) {
                    r = minf(1.0f, fl_col[0] * 1.15f + 0.2f);
                    g = minf(1.0f, fl_col[1] * 1.15f + 0.15f);
                    b = minf(1.0f, fl_col[2] * 1.1f);
                }
                int id = ((oy + py) * W + (ox + px)) * 4;
                rgba[id+0] = (uint8_t)clampf(r * 255.0f, 0.0f, 255.0f);
                rgba[id+1] = (uint8_t)clampf(g * 255.0f, 0.0f, 255.0f);
                rgba[id+2] = (uint8_t)clampf(b * 255.0f, 0.0f, 255.0f);
                rgba[id+3] = 255;
            }
        }
    }
    (void)rim_boost;
}

void ff_render_pixel_props(int32_t theme_id, int32_t cell, int32_t n_frames, uint8_t* out_rgba) {
    if (n_frames < 1) n_frames = 1;
    int W = cell * 4;
    int H = cell * n_frames;
    memset(out_rgba, 0, (size_t)W * (size_t)H * 4);
    int tid = (theme_id >= 0 && theme_id < 5) ? theme_id : 0;

    static const float STONE_C[5][3] = {
        {0.34f, 0.36f, 0.46f}, {0.28f, 0.38f, 0.34f}, {0.38f, 0.25f, 0.30f}, {0.30f, 0.26f, 0.44f}, {0.62f, 0.58f, 0.50f}
    };
    static const float FLAME_C[5][3] = {
        {1.00f, 0.56f, 0.14f}, {0.36f, 0.96f, 0.54f}, {1.00f, 0.24f, 0.22f}, {0.74f, 0.42f, 1.00f}, {1.00f, 0.88f, 0.42f}
    };
    float sr = STONE_C[tid][0], sg = STONE_C[tid][1], sb = STONE_C[tid][2];
    float fr = FLAME_C[tid][0], fg = FLAME_C[tid][1], fb = FLAME_C[tid][2];

    for (int f = 0; f < n_frames; ++f) {
        int oy = f * cell;
        float phase = (float)f / (float)n_frames;
        float tau = 6.2831853f * phase;
        float pulse = 0.72f + 0.28f * sinf(tau);

        for (int c = 0; c < 4; ++c) {
            int ox = c * cell;
            for (int py = 0; py < cell; ++py) {
                float v = (float)py / (float)(cell - 1);
                int gy = oy + py;
                for (int px = 0; px < cell; ++px) {
                    float u = (float)px / (float)(cell - 1);
                    float dx = u - 0.5f;
                    int gx = ox + px;

                    if (c == 0) {
                        // Cell 0: Gothic stone pillar with pulsing runes & upward mote shimmer
                        int is_base = (v >= 0.78f && v <= 0.94f && fabsf(dx) < 0.26f);
                        int is_cap  = (v >= 0.14f && v <= 0.24f && fabsf(dx) < 0.24f && (dx < 0.08f || v > 0.18f));
                        int is_shaft = (v >= 0.22f && v <= 0.80f && fabsf(dx) < 0.17f);
                        if (is_base || is_cap || is_shaft) {
                            float cyl = 1.0f - clampf((dx + 0.10f) * 1.4f, -0.25f, 0.48f);
                            float hband = (v < 0.24f && v > 0.14f) ? 1.15f : 1.0f;
                            float fluting = (is_shaft && ((px + 1) % 3 == 0)) ? 0.82f : 1.0f;
                            float r = sr * cyl * hband * fluting;
                            float g = sg * cyl * hband * fluting;
                            float b = sb * cyl * hband * fluting;
                            if (is_shaft && fabsf(dx) < 0.06f && v > 0.40f && v < 0.60f && ((px + py) & 1)) {
                                r += fr * 0.55f * pulse; g += fg * 0.55f * pulse; b += fb * 0.55f * pulse;
                            }
                            stamp_pix_quant(out_rgba, W, H, gx, gy, r, g, b, 255);
                        } else if (v > 0.26f && v < 0.72f) {
                            // Two floating ambient wisps circling pillar
                            float wy = 0.54f - fmodf(phase + 0.25f, 1.0f) * 0.32f;
                            float wx = ((px < cell/2) ? -0.24f : 0.24f) + sinf(tau + v * 6.0f) * 0.025f;
                            if (fabsf(dx - wx) < 0.025f && fabsf(v - wy) < 0.025f) {
                                int id = (gy * W + gx) * 4;
                                out_rgba[id+0] = (uint8_t)(fr * 255); out_rgba[id+1] = (uint8_t)(fg * 255);
                                out_rgba[id+2] = (uint8_t)(fb * 255); out_rgba[id+3] = 255;
                            }
                        }
                    } else if (c == 1) {
                        // Cell 1: Iron brazier stand & bowl with animated fire rim bounce
                        int is_stand = (v >= 0.54f && v <= 0.92f && fabsf(dx) < (0.10f + (v - 0.54f) * 0.34f));
                        int is_bowl  = (v >= 0.42f && v <= 0.56f && fabsf(dx) < 0.26f - (v - 0.42f) * 0.48f);
                        if (is_bowl || is_stand) {
                            float sh = 0.72f - dx * 0.95f;
                            float flicker = (v < 0.50f) ? (0.28f + 0.22f * pulse) : 0.0f;
                            float r = 0.20f * sh + fr * flicker * 0.60f;
                            float g = 0.20f * sh + fg * flicker * 0.50f;
                            float b = 0.26f * sh + fb * flicker * 0.30f;
                            stamp_pix_quant(out_rgba, W, H, gx, gy, r, g, b, 255);
                        }
                    } else if (c == 2) {
                        // Cell 2: Obsidian monolith & side crystal with sweeping rune shimmer
                        float m_w = 0.22f * clampf(1.0f - (0.88f - v) * 0.85f, 0.0f, 1.0f);
                        int in_mono = (v >= 0.16f && v <= 0.90f && fabsf(dx) < m_w);
                        int in_shard = (v >= 0.48f && v <= 0.88f && fabsf(dx - 0.18f) < (0.88f - v) * 0.28f);
                        if (in_mono || in_shard) {
                            float edge = in_shard ? (1.15f + 0.22f * pulse) : (0.95f - dx * 1.1f);
                            float r = sr * 0.78f * edge;
                            float g = sg * 0.78f * edge;
                            float b = sb * 0.86f * edge;
                            float wave_band = 0.5f + 0.5f * sinf(v * 12.0f + tau);
                            if (in_shard || (fabsf(dx) < 0.045f && v > 0.32f && v < 0.68f)) {
                                float em = 0.55f + 0.48f * wave_band;
                                r = r * 0.35f + fr * em;
                                g = g * 0.35f + fg * em;
                                b = b * 0.35f + fb * em;
                            }
                            stamp_pix_quant(out_rgba, W, H, gx, gy, r, g, b, 255);
                        }
                    } else {
                        // Cell 3: Rotating pulsing floor arcane rune ring
                        float ry = (v - 0.56f) * 1.38f;
                        float r_dist = sqrtf(dx * dx + ry * ry);
                        float ang = atan2f(ry, dx);
                        if (r_dist < 0.36f && r_dist > 0.23f) {
                            float ticks = 0.48f + 0.52f * sinf(ang * 6.0f + tau);
                            float gmul = (0.45f + 0.55f * ticks) * pulse;
                            stamp_pix_quant(out_rgba, W, H, gx, gy, fr * gmul, fg * gmul, fb * gmul, 230);
                        } else if (r_dist < 0.11f) {
                            stamp_pix_quant(out_rgba, W, H, gx, gy, fr * 0.65f * pulse, fg * 0.65f * pulse, fb * 0.65f * pulse, 215);
                        }
                    }
                }
            }
            if (c == 1) {
                draw_pixel_flame(out_rgba, W, H, ox, oy, cell, 0.50f, 0.44f, 0.21f, 0.34f, tau, FLAME_C[tid], pulse);
            }
            add_cell_outline(out_rgba, W, H, ox, oy, cell, cell);
        }
    }
}

void ff_render_pixel_fx_sheet(int32_t kind, int32_t cell, int32_t n_frames, const float tint[3], uint8_t* out_rgba) {
    if (cell < 16) cell = 16;
    if (n_frames < 1) n_frames = 1;
    int W = cell * n_frames;
    int H = cell;
    memset(out_rgba, 0, (size_t)W * (size_t)H * 4);
    float tr = tint ? tint[0] : 1.0f;
    float tg = tint ? tint[1] : 0.5f;
    float tb = tint ? tint[2] : 0.2f;
    const float tc[3] = {tr, tg, tb};

    for (int f = 0; f < n_frames; ++f) {
        int ox = f * cell;
        float p = (float)f / (float)n_frames;
        float tau = 6.2831853f * p;

        if (kind == 0) {
            // Standalone curling torch/brazier flame
            draw_pixel_flame(out_rgba, W, H, ox, 0, cell, 0.50f, 0.86f, 0.26f, 0.62f, tau, tc, 1.0f);
            add_cell_outline(out_rgba, W, H, ox, 0, cell, cell);
            continue;
        }

        for (int py = 0; py < cell; ++py) {
            float v = (float)py / (float)(cell - 1);
            for (int px = 0; px < cell; ++px) {
                float u = (float)px / (float)(cell - 1);
                float dx = u - 0.5f;
                float dy = v - 0.5f;
                int gx = ox + px;

                if (kind == 1) {
                    // Ground burning fire bed: wide floor ember base + 4 swaying flame licks + sparks
                    float fl = -1.0f;
                    for (int k = 0; k < 4; ++k) {
                        float bx = -0.24f + (float)k * 0.16f + sinf(tau + (float)k * 1.7f) * 0.03f;
                        float fy = (0.76f - v) / 0.50f;
                        if (fy >= 0.0f && fy <= 1.0f) {
                            float sw = sinf(fy * 8.0f - tau + (float)k * 2.1f) * 0.045f * fy;
                            float e = 1.0f - fabsf(dx - bx - sw) / maxf(0.105f * (1.0f - fy * 0.72f), 0.01f);
                            if (e > fl) fl = e * (1.05f - fy * 0.45f);
                        }
                    }
                    float bed = 1.0f - sqrtf((dx / 0.40f)*(dx / 0.40f) + ((v - 0.72f) / 0.16f)*((v - 0.72f) / 0.16f));
                    float heat = maxf(fl, bed * 0.88f);
                    if (heat > 0.16f) {
                        float core = clampf((heat - 0.55f) * 2.1f, 0.0f, 1.0f);
                        float r = clampf(tr * (0.5f + 0.55f * heat) + core * 0.45f, 0.0f, 1.0f);
                        float g = clampf(tg * (0.4f + 0.65f * heat) + core * 0.55f, 0.0f, 1.0f);
                        float b = clampf(tb * (0.3f + 0.65f * heat) + core * 0.35f, 0.0f, 1.0f);
                        stamp_pix_quant(out_rgba, W, H, gx, py, r, g, b, (uint8_t)clampf(heat * 280.0f, 140.0f, 255.0f));
                    }
                } else if (kind == 2) {
                    // Swirling wind/arcane tornado funnel
                    float h = (0.86f - v) / 0.72f;
                    if (h >= 0.0f && h <= 1.0f) {
                        float rad = 0.08f + h * 0.28f;
                        float cx = sinf(h * 7.0f - tau) * 0.055f;
                        float band = sinf(h * 18.0f + tau * 2.0f + atan2f(0.2f, dx - cx) * 2.0f);
                        float dens = (1.0f - fabsf(dx - cx) / maxf(rad, 0.02f)) * (0.68f + 0.32f * band);
                        if (dens > 0.18f) {
                            float core = clampf((dens - 0.55f) * 2.0f, 0.0f, 1.0f);
                            stamp_pix_quant(out_rgba, W, H, gx, py, tr + core*0.4f, tg + core*0.4f, tb + core*0.4f, (uint8_t)clampf(dens * 270.0f, 128.0f, 255.0f));
                        }
                    }
                } else if (kind == 3) {
                    // Bubbling poison/acid cloud with rising bubbles
                    float dens = 0.0f;
                    for (int k = 0; k < 5; ++k) {
                        float phasek = tau + (float)k * 1.256f;
                        float bx = -0.22f + (float)k * 0.11f + sinf(phasek) * 0.05f;
                        float by = 0.62f - fmodf(p + (float)k * 0.21f, 1.0f) * 0.36f;
                        float br = 0.14f + 0.04f * sinf(phasek * 2.0f);
                        float d = 1.0f - sqrtf((dx - bx)*(dx - bx) + (v - by)*(v - by)) / br;
                        if (d > dens) dens = d;
                    }
                    if (dens > 0.15f) {
                        float core = clampf((dens - 0.55f) * 2.2f, 0.0f, 1.0f);
                        stamp_pix_quant(out_rgba, W, H, gx, py, tr*(0.6f+0.5f*dens)+core*0.35f, tg*(0.6f+0.5f*dens)+core*0.35f, tb*(0.6f+0.5f*dens)+core*0.25f, 235);
                    }
                } else if (kind == 4) {
                    // Rotating isometric arcane rune ring
                    float ey = dy * 1.48f;
                    float rad = sqrtf(dx * dx + ey * ey);
                    float ang = atan2f(ey, dx);
                    float pulse = 0.78f + 0.22f * sinf(tau);
                    int outer = (rad > 0.35f && rad < 0.44f);
                    int ticks = (rad > 0.25f && rad <= 0.35f && cosf(ang * 8.0f - tau) > 0.35f);
                    int inner = (rad > 0.17f && rad < 0.23f && cosf(ang * 4.0f + tau) > -0.1f);
                    if (outer || ticks || inner) {
                        float lum = (outer ? 0.95f : 1.15f) * pulse;
                        stamp_pix_quant(out_rgba, W, H, gx, py, tr * lum, tg * lum, tb * lum, 240);
                    }
                } else if (kind == 5) {
                    // One-shot sweeping glowing crescent slash arc
                    float ang = atan2f(dy, dx);
                    float rad = sqrtf(dx * dx + dy * dy);
                    float head = -1.6f + p * 3.4f;
                    float diff = head - ang;
                    if (diff >= -0.25f && diff <= 1.55f && rad > 0.24f && rad < 0.46f) {
                        float arc = 1.0f - fabsf(rad - 0.36f) / 0.11f;
                        float fade = clampf(1.0f - maxf(0.0f, diff) / 1.55f, 0.0f, 1.0f) * (1.0f - p * 0.25f);
                        float inten = arc * fade;
                        if (inten > 0.18f) {
                            float core = clampf((inten - 0.5f) * 2.0f, 0.0f, 1.0f);
                            stamp_pix_quant(out_rgba, W, H, gx, py, tr + core*0.5f, tg + core*0.5f, tb + core*0.5f, (uint8_t)clampf(inten * 300.0f, 135.0f, 255.0f));
                        }
                    }
                } else {
                    // Kind 6: Looping crackling horizontal energy/lightning beam segment
                    float wave = sinf(u * 18.0f - tau) * 0.08f + sinf(u * 34.0f + tau * 2.0f) * 0.045f;
                    float core = 1.0f - fabsf(dy - wave) / 0.16f;
                    if (core > 0.18f) {
                        float hot = clampf((core - 0.55f) * 2.1f, 0.0f, 1.0f);
                        stamp_pix_quant(out_rgba, W, H, gx, py, tr*(0.7f+0.4f*core)+hot*0.5f, tg*(0.7f+0.4f*core)+hot*0.5f, tb*(0.7f+0.4f*core)+hot*0.5f, 255);
                    }
                }
            }
        }
        add_cell_outline(out_rgba, W, H, ox, 0, cell, cell);
    }
}

void ff_render_pixel_vfx_pack(int32_t cell_proj, uint8_t* out_proj_rgba, int32_t cell_pick, uint8_t* out_pick_rgba) {
    // 1. Projectiles sheet: 4 cols x 7 rows (0=fire,1=ice,2=wind,3=storm,4=light,5=plague,6=necro)
    // Oriented facing +X (right) so atan2(vy, vx) rotates smoothly.
    static const float P_COL[7][3] = {
        {1.00f, 0.42f, 0.14f}, // fire
        {0.34f, 0.88f, 1.00f}, // ice
        {0.46f, 0.96f, 0.74f}, // wind
        {0.74f, 0.52f, 1.00f}, // storm
        {1.00f, 0.90f, 0.44f}, // light
        {0.54f, 0.92f, 0.32f}, // plague
        {0.84f, 0.48f, 1.00f}  // necro
    };
    int pw = cell_proj * 4, ph = cell_proj * 7;
    memset(out_proj_rgba, 0, (size_t)pw * (size_t)ph * 4);
    for (int row = 0; row < 7; ++row) {
        float cr = P_COL[row][0], cg = P_COL[row][1], cb = P_COL[row][2];
        for (int col = 0; col < 4; ++col) {
            int ox = col * cell_proj, oy = row * cell_proj;
            float phase = (float)col * 1.570796f;
            for (int py = 0; py < cell_proj; ++py) {
                float dy = ((float)py + 0.5f) / (float)cell_proj - 0.5f;
                for (int px = 0; px < cell_proj; ++px) {
                    float dx = ((float)px + 0.5f) / (float)cell_proj - 0.5f;
                    // Tear-drop / bolt pointing +X
                    float head_d = sqrtf((dx - 0.14f)*(dx - 0.14f)*1.3f + dy*dy*1.8f);
                    float tail_w = (dx < 0.16f && dx > -0.44f) ? (0.20f * clampf((dx + 0.44f) / 0.60f, 0.0f, 1.0f)) : 0.0f;
                    float wave = 0.03f * sinf(dx * 22.0f + phase);
                    if (row == 3) wave = 0.055f * ((sinf(dx * 28.0f + phase) > 0.0f) ? 1.0f : -1.0f);
                    float in_tail = (tail_w > 0.0f) ? (1.0f - fabsf(dy - wave) / maxf(tail_w, 0.01f)) : 0.0f;
                    float core = maxf(1.0f - head_d / 0.26f, in_tail * 0.85f);
                    if (core > 0.12f) {
                        float hot = clampf((core - 0.48f) * 2.0f, 0.0f, 1.0f);
                        float rr = clampf(cr * (0.65f + 0.45f * core) + hot * 0.55f, 0.0f, 1.0f);
                        float gg = clampf(cg * (0.65f + 0.45f * core) + hot * 0.55f, 0.0f, 1.0f);
                        float bb = clampf(cb * (0.65f + 0.45f * core) + hot * 0.55f, 0.0f, 1.0f);
                        int id = ((oy + py) * pw + (ox + px)) * 4;
                        out_proj_rgba[id+0] = (uint8_t)(rr * 255.0f);
                        out_proj_rgba[id+1] = (uint8_t)(gg * 255.0f);
                        out_proj_rgba[id+2] = (uint8_t)(bb * 255.0f);
                        out_proj_rgba[id+3] = (uint8_t)clampf(core * 310.0f, 120.0f, 255.0f);
                    }
                }
            }
        }
    }
    add_prop_outline(out_proj_rgba, pw, ph);

    // 2. Pickups sheet: 4 cols x 4 rows (0=cyan XP, 1=gold XP, 2=chest, 3=ember shard)
    int kw = cell_pick * 4, kh = cell_pick * 4;
    memset(out_pick_rgba, 0, (size_t)kw * (size_t)kh * 4);
    for (int row = 0; row < 4; ++row) {
        for (int col = 0; col < 4; ++col) {
            int ox = col * cell_pick, oy = row * cell_pick;
            float bob = (col == 1 || col == 2) ? -0.045f : 0.0f;
            float shine = (col == 2) ? 1.24f : 1.0f;
            for (int py = 0; py < cell_pick; ++py) {
                float dy = ((float)py + 0.5f) / (float)cell_pick - 0.5f - bob;
                for (int px = 0; px < cell_pick; ++px) {
                    float dx = ((float)px + 0.5f) / (float)cell_pick - 0.5f;
                    int gx = ox + px, gy = oy + py;
                    if (row == 0 || row == 1 || row == 3) {
                        // Faceted diamond / ember crystal
                        float rx = (row == 0) ? 0.22f : 0.27f;
                        float ry = (row == 0) ? 0.30f : 0.36f;
                        float d = fabsf(dx) / rx + fabsf(dy) / ry;
                        if (d < 1.0f) {
                            float facet = (dx < 0.0f ? 1.15f : 0.78f) * (dy < 0.0f ? 1.12f : 0.85f) * shine;
                            float cr = (row == 0) ? 0.28f : ((row == 1) ? 1.00f : 1.00f);
                            float cg = (row == 0) ? 0.86f : ((row == 1) ? 0.82f : 0.38f);
                            float cb = (row == 0) ? 1.00f : ((row == 1) ? 0.28f : 0.16f);
                            if (d < 0.35f) { cr = 1.0f; cg = 0.98f; cb = 0.90f; }
                            stamp_pix_quant(out_pick_rgba, kw, kh, gx, gy, cr * facet, cg * facet, cb * facet, 255);
                        }
                    } else {
                        // Ornate pixel treasure chest (row 2)
                        float cy = dy + bob; // grounded
                        if (fabsf(dx) < 0.34f && cy > -0.24f && cy < 0.30f) {
                            int is_trim = (fabsf(dx) > 0.28f || cy < -0.18f || cy > 0.24f || fabsf(cy) < 0.05f || fabsf(dx) < 0.06f);
                            if (fabsf(dx) < 0.06f && fabsf(cy) < 0.06f) {
                                stamp_pix_quant(out_pick_rgba, kw, kh, gx, gy, 1.0f, 0.92f, 0.45f, 255);
                            } else if (is_trim) {
                                float s = 0.95f - dx * 0.7f;
                                stamp_pix_quant(out_pick_rgba, kw, kh, gx, gy, 0.94f * s, 0.72f * s, 0.22f * s, 255);
                            } else {
                                float s = (cy < 0.0f ? 0.95f : 0.75f) - dx * 0.6f;
                                stamp_pix_quant(out_pick_rgba, kw, kh, gx, gy, 0.50f * s, 0.26f * s, 0.16f * s, 255);
                            }
                        }
                    }
                }
            }
        }
    }
    add_prop_outline(out_pick_rgba, kw, kh);
}

#ifdef __cplusplus
}
#endif

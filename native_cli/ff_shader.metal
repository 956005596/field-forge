#include <metal_stdlib>
using namespace metal;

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

struct FFOpGPU {
    int opcode;
    int mat_id;
    int flags;
    int reserved;
    float p[12];
};

struct FFTreeNodeGPU {
    float center[3];
    float half_ext[3];
    float inv_growth[3];
    int first;
    int count;
};

struct FFCustomMatGPU {
    float base[3];
    float metallic;
    float roughness;
    float emissive[3];
    float rim[3];
    int pattern;
    float pattern_scale;
    float pattern_amp;
    float crack_col[3];
    float specular_gain;
};

struct FFUniforms {
    float4 eye;
    float4 right;
    float4 up;
    float4 fwd;
    float4 bmin;
    float4 bmax;
    float ortho_w;
    float ortho_h;
    float contrast_gain;
    float rim_gain;
    float hit_flash;
    float dissolve;
    int W;
    int H;
    int style;
    int n_ops;
    int has_tree;
    int n_custom_mats;
    int want_normal;
    int want_albedo;
};

static inline float safe_pow(float x, float y) {
    return x > 1e-6f ? pow(x, y) : 0.0f;
}

static inline float3 rot_xyz_inv(float3 q, float rx, float ry, float rz) {
    if (rz != 0.0f) {
        float c = cos(-rz), s = sin(-rz);
        float nx = q.x * c - q.y * s;
        float ny = q.x * s + q.y * c;
        q.x = nx; q.y = ny;
    }
    if (ry != 0.0f) {
        float c = cos(-ry), s = sin(-ry);
        float nx = q.x * c + q.z * s;
        float nz = -q.x * s + q.z * c;
        q.x = nx; q.z = nz;
    }
    if (rx != 0.0f) {
        float c = cos(-rx), s = sin(-rx);
        float ny = q.y * c - q.z * s;
        float nz = q.y * s + q.z * c;
        q.y = ny; q.z = nz;
    }
    return q;
}

static inline float hash3_int(int ix, int iy, int iz) {
    int n = (ix * 15731 + iy * 789221 + iz * 1376312589) & 0x7fffffff;
    n = (n << 13) ^ n;
    int m = (n * (n * n * 15731 + 789221) + 1376312589) & 0x7fffffff;
    return 1.0f - (float)m / 1073741824.0f;
}

static inline float value_noise3(float3 p) {
    float3 fp = floor(p);
    int ix = (int)fp.x, iy = (int)fp.y, iz = (int)fp.z;
    float3 t = p - fp;
    float3 u = t * t * (3.0f - 2.0f * t);

    float c000 = hash3_int(ix, iy, iz);
    float c100 = hash3_int(ix + 1, iy, iz);
    float c010 = hash3_int(ix, iy + 1, iz);
    float c110 = hash3_int(ix + 1, iy + 1, iz);
    float c001 = hash3_int(ix, iy, iz + 1);
    float c101 = hash3_int(ix + 1, iy, iz + 1);
    float c011 = hash3_int(ix, iy + 1, iz + 1);
    float c111 = hash3_int(ix + 1, iy + 1, iz + 1);

    float x00 = c000 + (c100 - c000) * u.x;
    float x10 = c010 + (c110 - c010) * u.x;
    float x01 = c001 + (c101 - c001) * u.x;
    float x11 = c011 + (c111 - c011) * u.x;
    float y0 = x00 + (x10 - x00) * u.y;
    float y1 = x01 + (x11 - x01) * u.y;
    return y0 + (y1 - y0) * u.z;
}

static inline float fbm3(float3 p, int octaves) {
    float val = 0.0f, amp = 0.5f, freq = 1.0f;
    for (int i = 0; i < octaves; ++i) {
        val += amp * value_noise3(p * freq);
        freq *= 2.03f;
        amp *= 0.5f;
    }
    return val;
}

static inline float sd_sphere(float3 p, float3 c, float r) {
    return length(p - c) - r;
}

static inline float sd_ellipsoid(float3 p, float3 c, float3 r) {
    float3 q = p - c;
    float3 qr = q / r;
    float3 qr2 = q / (r * r);
    float k0 = length(qr);
    float k1 = length(qr2);
    return k1 > 1e-6f ? k0 * (k0 - 1.0f) / k1 : -min(r.x, min(r.y, r.z));
}

static inline float sd_round_box(float3 p, float3 c, float3 b, float rad) {
    float3 q = abs(p - c) - (b - rad);
    float3 o = max(q, 0.0f);
    float inside = min(max(q.x, max(q.y, q.z)), 0.0f);
    return length(o) + inside - rad;
}

static inline float sd_capsule(float3 p, float3 a, float3 b, float r) {
    float3 pa = p - a;
    float3 ba = b - a;
    float denom = dot(ba, ba);
    float h = denom > 1e-8f ? clamp(dot(pa, ba) / denom, 0.0f, 1.0f) : 0.0f;
    return length(pa - ba * h) - r;
}

static inline float sd_tapered_capsule(float3 p, float3 a, float3 b, float ra, float rb) {
    float3 pa = p - a;
    float3 ba = b - a;
    float denom = dot(ba, ba);
    float h = denom > 1e-8f ? clamp(dot(pa, ba) / denom, 0.0f, 1.0f) : 0.0f;
    float r = ra + (rb - ra) * h;
    return length(pa - ba * h) - r;
}

static inline float sd_cone(float3 p, float3 base, float h, float r1, float r2) {
    float3 q = p - base;
    float pxz = sqrt(q.x * q.x + q.z * q.z);
    float half_h = 0.5f * h;
    float py = q.y - half_h;
    float k1x = r2, k1y = half_h;
    float k2x = r2 - r1, k2y = 2.0f * half_h;
    float ca_x = pxz - min(pxz, py < 0.0f ? r1 : r2);
    float ca_y = fabs(py) - half_h;
    float k2_dot = k2x * k2x + k2y * k2y;
    float t = clamp(((k1x - pxz) * k2x + (k1y - py) * k2y) / max(k2_dot, 1e-6f), 0.0f, 1.0f);
    float cb_x = pxz - k1x + k2x * t;
    float cb_y = py - k1y + k2y * t;
    float s = (cb_x < 0.0f && ca_y < 0.0f) ? -1.0f : 1.0f;
    return s * sqrt(min(ca_x * ca_x + ca_y * ca_y, cb_x * cb_x + cb_y * cb_y));
}

static inline float sd_octahedron(float3 p, float3 c, float s) {
    float3 q = abs(p - c);
    return (q.x + q.y + q.z - s) * 0.57735027f;
}

static inline float sd_torus(float3 p, float3 c, float maj_r, float min_r) {
    float3 q = p - c;
    float xz = sqrt(q.x * q.x + q.z * q.z) - maj_r;
    return sqrt(xz * xz + q.y * q.y) - min_r;
}

static inline float sd_hex_prism(float3 p, float3 c, float r, float hh) {
    float px = fabs(p.x - c.x);
    float py = fabs(p.y - c.y);
    float pz = fabs(p.z - c.z);
    const float kx = -0.8660254f, ky = 0.5f, kz = 0.57735027f;
    float dot_k = min(kx * px + ky * pz, 0.0f);
    px -= 2.0f * dot_k * kx;
    pz -= 2.0f * dot_k * ky;
    px -= clamp(px, -kz * r, kz * r);
    pz -= r;
    float d_xz = sqrt(px * px + pz * pz) * (pz >= 0.0f ? 1.0f : -1.0f);
    float d_y = py - hh;
    return min(max(d_xz, d_y), 0.0f) + sqrt(max(d_xz, 0.0f) * max(d_xz, 0.0f) + max(d_y, 0.0f) * max(d_y, 0.0f));
}

static inline float sd_blade(float3 p, float3 orig, float z0, float z1, float bw, float tip_taper, float thick) {
    float3 q = p - orig;
    float len = max(z1 - z0, 1e-4f);
    float t = clamp((q.z - z0) / len, 0.0f, 1.0f);
    float w = bw * (1.0f - tip_taper * safe_pow(t, 2.2f));
    float dx = fabs(q.x) - w;
    float edge_u = clamp(fabs(q.x) / max(w, 1e-4f), 0.0f, 1.0f);
    float th = thick * (1.0f - 0.55f * edge_u) * (1.0f - 0.3f * t);
    float dy = fabs(q.y) - th;
    float dz = max(z0 - q.z, q.z - z1);
    float3 o = float3(max(dx, 0.0f), max(dy, 0.0f), max(dz, 0.0f));
    return min(max(dx, max(dy, dz)), 0.0f) + length(o) - 0.005f;
}

static inline float sd_cape_sheet(float3 p, float3 anchor, float drop_len, float top_hw, float bot_hw, float z_curve_amp, float wave_amp, float wave_phase) {
    float3 q = p - anchor;
    float drop = clamp(-q.y, 0.0f, drop_len);
    float u = drop / max(drop_len, 1e-4f);
    float hw = top_hw + (bot_hw - top_hw) * u;
    float xn = clamp(q.x / max(hw, 0.05f), -1.0f, 1.0f);
    float z_wrap = 0.055f * (1.0f - xn * xn) * (0.40f + 0.60f * u);
    float pleat = 0.018f * (0.30f + 0.70f * u) * sin(q.x * 16.0f + u * 2.2f);
    float zc = -0.17f - z_curve_amp * safe_pow(drop, 1.15f) - wave_amp * sin(drop * 4.5f - wave_phase) * drop - z_wrap + pleat;
    float dx = fabs(q.x) - hw;
    float eff_drop = drop_len - 0.025f * sin(xn * 6.2831853f) * sin(xn * 3.1415926f);
    float dy = max(q.y - 0.04f, -eff_drop - q.y);
    float dz = fabs(q.z - zc) - 0.024f;
    float3 o = float3(max(dx, 0.0f), max(dy, 0.0f), max(dz, 0.0f));
    return min(max(dx, max(dy, dz)), 0.0f) + length(o) - 0.010f;
}

static inline float sd_axe_head(float3 p, float3 orig, float r_out, float r_in, float half_th, float ang_span) {
    float3 q = p - orig;
    float rx = sqrt(q.x * q.x + q.z * q.z);
    float az = fabs(q.z);
    float ang = (az == 0.0f && q.x == 0.0f) ? 0.0f : atan2(az, q.x);
    float d_rad = max(rx - r_out, r_in - rx);
    float d_ang = (ang - ang_span) * rx;
    float edge_u = clamp((rx - r_in) / max(r_out - r_in, 1e-4f), 0.0f, 1.0f);
    float th = half_th * (1.0f - 0.72f * edge_u);
    float d_y = fabs(q.y) - th;
    float d_2d = max(d_rad, d_ang);
    float3 o = float3(max(d_2d, 0.0f), max(d_y, 0.0f), 0.0f);
    return min(max(d_2d, d_y), 0.0f) + length(o) - 0.004f;
}

static inline float segment_dist_sq(float3 p, float3 e) {
    float ee = max(dot(e, e), 1e-12f);
    float3 q = p - e * clamp(dot(p, e) / ee, 0.0f, 1.0f);
    return dot(q, q);
}

struct SDVal {
    float d;
    int m;
};

static float eval_sdf(float3 world_p, device const FFOpGPU* ops, int n_ops, thread int* out_mat) {
    float3 pstack[16];
    pstack[0] = world_p;
    int sp = 0;

    SDVal vstack[32];
    int vp = 0;

    for (int i = 0; i < n_ops; ++i) {
        device const FFOpGPU& op = ops[i];
        float3 cp = pstack[sp];
        switch (op.opcode) {
            case OP_PUSH_MIRROR_X: {
                if (sp < 15) pstack[++sp] = float3(fabs(cp.x - op.p[0]), cp.y - op.p[1], cp.z - op.p[2]);
                break;
            }
            case OP_PUSH_TRANSFORM: {
                if (sp < 15) {
                    float3 rel = cp - float3(op.p[0], op.p[1], op.p[2]);
                    pstack[++sp] = float3(
                        rel.x * op.p[3] + rel.y * op.p[4] + rel.z * op.p[5],
                        rel.x * op.p[6] + rel.y * op.p[7] + rel.z * op.p[8],
                        rel.x * op.p[9] + rel.y * op.p[10] + rel.z * op.p[11]
                    );
                }
                break;
            }
            case OP_PUSH_EULER: {
                if (sp < 15) {
                    float3 rel = cp - float3(op.p[0], op.p[1], op.p[2]);
                    pstack[++sp] = rot_xyz_inv(rel, op.p[3], op.p[4], op.p[5]);
                }
                break;
            }
            case OP_PUSH_EAVE_LIFT: {
                if (sp < 15) {
                    float3 q = cp - float3(op.p[0], op.p[1], op.p[2]);
                    float lift = op.p[4] * max(fabs(q.x) - op.p[3], 0.0f) + op.p[5] * max(fabs(q.z) - op.p[3], 0.0f);
                    q.y -= lift;
                    pstack[++sp] = q;
                }
                break;
            }
            case OP_PUSH_SCALE: {
                if (sp < 15) pstack[++sp] = cp * (1.0f / op.p[0]);
                break;
            }
            case OP_POP_P: {
                if (op.p[0] > 0.0f && vp > 0) vstack[vp - 1].d *= op.p[0];
                if (sp > 0) sp--;
                break;
            }
            case OP_ROOF: {
                float3 q = cp - float3(op.p[0], op.p[1], op.p[2]);
                float h = 0.5f * op.p[4];
                float sx = (op.p[3] - op.p[6]) / (2.0f * op.p[4]);
                float sz = (op.p[5] - op.p[7]) / (2.0f * op.p[4]);
                float dx = (fabs(q.x) - op.p[3] * 0.5f + (q.y + h) * sx) / sqrt(1.0f + sx * sx);
                float dz = (fabs(q.z) - op.p[5] * 0.5f + (q.y + h) * sz) / sqrt(1.0f + sz * sz);
                vstack[vp++] = { max(fabs(q.y) - h, max(dx, dz)), op.mat_id };
                break;
            }
            case OP_MEMBRANE_TRI: {
                float3 va = float3(op.p[0], op.p[1], op.p[2]);
                float3 vb = float3(op.p[3], op.p[4], op.p[5]);
                float3 vc = float3(op.p[6], op.p[7], op.p[8]);
                float3 ab = vb - va, bc = vc - vb, ca = va - vc;
                float3 pa = cp - va, pb = cp - vb, pc = cp - vc;
                float3 n = cross(ab, vc - va);
                float d2;
                if (dot(cross(ab, pa), n) >= 0.0f && dot(cross(bc, pb), n) >= 0.0f && dot(cross(ca, pc), n) >= 0.0f) {
                    float h = dot(pa, n);
                    d2 = (h * h) / max(dot(n, n), 1e-12f);
                } else {
                    d2 = min(segment_dist_sq(pa, ab), min(segment_dist_sq(pb, bc), segment_dist_sq(pc, ca)));
                }
                vstack[vp++] = { sqrt(d2) - op.p[9], op.mat_id };
                break;
            }
            case OP_SPHERE:
                vstack[vp++] = { sd_sphere(cp, float3(op.p[0], op.p[1], op.p[2]), op.p[3]), op.mat_id };
                break;
            case OP_ELLIPSOID:
                vstack[vp++] = { sd_ellipsoid(cp, float3(op.p[0], op.p[1], op.p[2]), float3(op.p[3], op.p[4], op.p[5])), op.mat_id };
                break;
            case OP_ROUND_BOX:
                vstack[vp++] = { sd_round_box(cp, float3(op.p[0], op.p[1], op.p[2]), float3(op.p[3], op.p[4], op.p[5]), op.p[6]), op.mat_id };
                break;
            case OP_CAPSULE:
                vstack[vp++] = { sd_capsule(cp, float3(op.p[0], op.p[1], op.p[2]), float3(op.p[3], op.p[4], op.p[5]), op.p[6]), op.mat_id };
                break;
            case OP_TAPERED_CAPSULE:
                vstack[vp++] = { sd_tapered_capsule(cp, float3(op.p[0], op.p[1], op.p[2]), float3(op.p[3], op.p[4], op.p[5]), op.p[6], op.p[7]), op.mat_id };
                break;
            case OP_CONE:
                vstack[vp++] = { sd_cone(cp, float3(op.p[0], op.p[1], op.p[2]), op.p[3], op.p[4], op.p[5]), op.mat_id };
                break;
            case OP_OCTAHEDRON:
                vstack[vp++] = { sd_octahedron(cp, float3(op.p[0], op.p[1], op.p[2]), op.p[3]), op.mat_id };
                break;
            case OP_TORUS:
                vstack[vp++] = { sd_torus(cp, float3(op.p[0], op.p[1], op.p[2]), op.p[3], op.p[4]), op.mat_id };
                break;
            case OP_HEX_PRISM:
                vstack[vp++] = { sd_hex_prism(cp, float3(op.p[0], op.p[1], op.p[2]), op.p[3], op.p[4]), op.mat_id };
                break;
            case OP_BLADE:
                vstack[vp++] = { sd_blade(cp, float3(op.p[0], op.p[1], op.p[2]), op.p[3], op.p[4], op.p[5], op.p[6], op.p[7]), op.mat_id };
                break;
            case OP_CAPE_SHEET:
                vstack[vp++] = { sd_cape_sheet(cp, float3(op.p[0], op.p[1], op.p[2]), op.p[3], op.p[4], op.p[5], op.p[6], op.p[7], op.p[8]), op.mat_id };
                break;
            case OP_AXE_HEAD:
                vstack[vp++] = { sd_axe_head(cp, float3(op.p[0], op.p[1], op.p[2]), op.p[3], op.p[4], op.p[5], op.p[6]), op.mat_id };
                break;
            case OP_DISPLACE_FBM:
                if (vp > 0) {
                    int oct = clamp((int)op.p[2], 1, 4);
                    vstack[vp - 1].d += fbm3(cp * op.p[0], oct) * op.p[1];
                }
                break;
            case OP_SHELL:
                if (vp > 0) vstack[vp - 1].d = fabs(vstack[vp - 1].d) - op.p[0];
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
                    float k = max(op.p[0], 1e-5f);
                    float h = max(k - fabs(a.d - b.d), 0.0f) / k;
                    float d = min(a.d, b.d) - h * h * k * 0.25f;
                    vstack[vp - 1] = { d, (a.d <= b.d) ? a.m : b.m };
                }
                break;
            case OP_SUB:
                if (vp >= 2) {
                    SDVal b = vstack[--vp];
                    SDVal a = vstack[vp - 1];
                    vstack[vp - 1] = { max(a.d, -b.d), a.m };
                }
                break;
            case OP_SSUB:
                if (vp >= 2) {
                    SDVal b = vstack[--vp];
                    SDVal a = vstack[vp - 1];
                    float k = max(op.p[0], 1e-5f);
                    float h = clamp(0.5f - 0.5f * (a.d + b.d) / k, 0.0f, 1.0f);
                    float d = a.d * (1.0f - h) + (-b.d) * h + k * h * (1.0f - h);
                    vstack[vp - 1] = { d, a.m };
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
    if (vp <= 0) { *out_mat = 0; return 1e5f; }
    *out_mat = vstack[0].m;
    return vstack[0].d;
}

static inline float lower_bound(device const FFTreeNodeGPU& node, float3 p) {
    float x = (fabs(p.x - node.center[0]) - node.half_ext[0]) * node.inv_growth[0];
    float y = (fabs(p.y - node.center[1]) - node.half_ext[1]) * node.inv_growth[1];
    float z = (fabs(p.z - node.center[2]) - node.half_ext[2]) * node.inv_growth[2];
    return max(x, max(y, z));
}

static inline bool ray_aabb(float3 orig, float3 dir, float3 bmin, float3 bmax, thread float* tmin_out, thread float* tmax_out) {
    float tmin = 0.0f, tmax = 1e9f;
    float o[3] = { orig.x, orig.y, orig.z };
    float d[3] = { dir.x, dir.y, dir.z };
    float mn[3] = { bmin.x, bmin.y, bmin.z };
    float mx[3] = { bmax.x, bmax.y, bmax.z };
    for (int k = 0; k < 3; ++k) {
        if (fabs(d[k]) < 1e-6f) {
            if (o[k] < mn[k] || o[k] > mx[k]) return false;
        } else {
            float inv = 1.0f / d[k];
            float t0 = (mn[k] - o[k]) * inv;
            float t1 = (mx[k] - o[k]) * inv;
            if (t0 > t1) { float tmp = t0; t0 = t1; t1 = tmp; }
            if (t0 > tmin) tmin = t0;
            if (t1 < tmax) tmax = t1;
            if (tmax < tmin) return false;
        }
    }
    *tmin_out = max(tmin, 0.0f);
    *tmax_out = tmax;
    return tmax >= max(tmin, 0.0f);
}

static bool may_hit(device const FFTreeNodeGPU* tree, float3 origin, float3 dir, float tmax, float epsilon) {
    int stack[18];
    int top = 0;
    stack[top++] = 0;
    float guard = 4e-6f * (1.0f + fabs(origin.x) + fabs(origin.y) + fabs(origin.z) + fabs(tmax));
    while (top > 0) {
        int index = stack[--top];
        device const FFTreeNodeGPU& node = tree[index];
        float3 c = float3(node.center[0], node.center[1], node.center[2]);
        float3 h = float3(
            node.half_ext[0] + epsilon / node.inv_growth[0] + guard,
            node.half_ext[1] + epsilon / node.inv_growth[1] + guard,
            node.half_ext[2] + epsilon / node.inv_growth[2] + guard
        );
        float near_t, far_t;
        if (!ray_aabb(origin, dir, c - h, c + h, &near_t, &far_t)) continue;
        if (node.count == 0) {
            stack[top++] = node.first;
            stack[top++] = index + 1;
        } else {
            return true;
        }
    }
    return false;
}

static float query_sdf(float3 p, device const FFOpGPU* ops, int n_ops, device const FFTreeNodeGPU* tree, int has_tree, thread int* out_mat) {
    if (!has_tree) return eval_sdf(p, ops, n_ops, out_mat);
    int todo_child[18];
    float todo_lower[18];
    int top = 0, index = 0, best_at = 0x7fffffff;
    int winner = 0;
    float best = FLT_MAX, limit = FLT_MAX;
    for (;;) {
        device const FFTreeNodeGPU& node = tree[index];
        if (node.count == 0) {
            int a = index + 1, b = node.first;
            float da = lower_bound(tree[a], p), db = lower_bound(tree[b], p);
            if (da > db) {
                int s = a; a = b; b = s;
                float d = da; da = db; db = d;
            }
            if (db <= limit) {
                todo_child[top] = b;
                todo_lower[top++] = db;
            }
            if (da <= limit) { index = a; continue; }
        } else {
            int mat = 0;
            float d = eval_sdf(p, ops + node.first, node.count, &mat);
            if (d < best || (d == best && node.first < best_at)) {
                best = d;
                best_at = node.first;
                winner = mat;
                limit = max(0.0f, d);
            }
        }
        while (top > 0 && todo_lower[top - 1] > limit) --top;
        if (top == 0) break;
        index = todo_child[--top];
    }
    *out_mat = winner;
    return best;
}

struct SDValLocal {
    float d;
    int m;
    float3 lp;
};

static float eval_sdf_local(float3 world_p, device const FFOpGPU* ops, int n_ops, thread int* out_mat, thread float3* out_local_p) {
    float3 pstack[16];
    pstack[0] = world_p;
    int sp = 0;

    SDValLocal vstack[32];
    int vp = 0;

    for (int i = 0; i < n_ops; ++i) {
        device const FFOpGPU& op = ops[i];
        float3 cp = pstack[sp];
        switch (op.opcode) {
            case OP_PUSH_MIRROR_X: {
                if (sp < 15) pstack[++sp] = float3(fabs(cp.x - op.p[0]), cp.y - op.p[1], cp.z - op.p[2]);
                break;
            }
            case OP_PUSH_TRANSFORM: {
                if (sp < 15) {
                    float3 rel = cp - float3(op.p[0], op.p[1], op.p[2]);
                    pstack[++sp] = float3(
                        rel.x * op.p[3] + rel.y * op.p[4] + rel.z * op.p[5],
                        rel.x * op.p[6] + rel.y * op.p[7] + rel.z * op.p[8],
                        rel.x * op.p[9] + rel.y * op.p[10] + rel.z * op.p[11]
                    );
                }
                break;
            }
            case OP_PUSH_EULER: {
                if (sp < 15) {
                    float3 rel = cp - float3(op.p[0], op.p[1], op.p[2]);
                    pstack[++sp] = rot_xyz_inv(rel, op.p[3], op.p[4], op.p[5]);
                }
                break;
            }
            case OP_PUSH_EAVE_LIFT: {
                if (sp < 15) {
                    float3 q = cp - float3(op.p[0], op.p[1], op.p[2]);
                    float lift = op.p[4] * max(fabs(q.x) - op.p[3], 0.0f) + op.p[5] * max(fabs(q.z) - op.p[3], 0.0f);
                    q.y -= lift;
                    pstack[++sp] = q;
                }
                break;
            }
            case OP_PUSH_SCALE: {
                if (sp < 15) pstack[++sp] = cp * (1.0f / op.p[0]);
                break;
            }
            case OP_POP_P: {
                if (op.p[0] > 0.0f && vp > 0) vstack[vp - 1].d *= op.p[0];
                if (sp > 0) sp--;
                break;
            }
            case OP_ROOF: {
                float3 q = cp - float3(op.p[0], op.p[1], op.p[2]);
                float h = 0.5f * op.p[4];
                float sx = (op.p[3] - op.p[6]) / (2.0f * op.p[4]);
                float sz = (op.p[5] - op.p[7]) / (2.0f * op.p[4]);
                float dx = (fabs(q.x) - op.p[3] * 0.5f + (q.y + h) * sx) / sqrt(1.0f + sx * sx);
                float dz = (fabs(q.z) - op.p[5] * 0.5f + (q.y + h) * sz) / sqrt(1.0f + sz * sz);
                vstack[vp++] = { max(fabs(q.y) - h, max(dx, dz)), op.mat_id, cp };
                break;
            }
            case OP_MEMBRANE_TRI: {
                float3 va = float3(op.p[0], op.p[1], op.p[2]);
                float3 vb = float3(op.p[3], op.p[4], op.p[5]);
                float3 vc = float3(op.p[6], op.p[7], op.p[8]);
                float3 ab = vb - va, bc = vc - vb, ca = va - vc;
                float3 pa = cp - va, pb = cp - vb, pc = cp - vc;
                float3 n = cross(ab, vc - va);
                float d2;
                if (dot(cross(ab, pa), n) >= 0.0f && dot(cross(bc, pb), n) >= 0.0f && dot(cross(ca, pc), n) >= 0.0f) {
                    float h = dot(pa, n);
                    d2 = (h * h) / max(dot(n, n), 1e-12f);
                } else {
                    d2 = min(segment_dist_sq(pa, ab), min(segment_dist_sq(pb, bc), segment_dist_sq(pc, ca)));
                }
                vstack[vp++] = { sqrt(d2) - op.p[9], op.mat_id, cp };
                break;
            }
            case OP_SPHERE:
                vstack[vp++] = { sd_sphere(cp, float3(op.p[0], op.p[1], op.p[2]), op.p[3]), op.mat_id, cp };
                break;
            case OP_ELLIPSOID:
                vstack[vp++] = { sd_ellipsoid(cp, float3(op.p[0], op.p[1], op.p[2]), float3(op.p[3], op.p[4], op.p[5])), op.mat_id, cp };
                break;
            case OP_ROUND_BOX:
                vstack[vp++] = { sd_round_box(cp, float3(op.p[0], op.p[1], op.p[2]), float3(op.p[3], op.p[4], op.p[5]), op.p[6]), op.mat_id, cp };
                break;
            case OP_CAPSULE:
                vstack[vp++] = { sd_capsule(cp, float3(op.p[0], op.p[1], op.p[2]), float3(op.p[3], op.p[4], op.p[5]), op.p[6]), op.mat_id, cp };
                break;
            case OP_TAPERED_CAPSULE:
                vstack[vp++] = { sd_tapered_capsule(cp, float3(op.p[0], op.p[1], op.p[2]), float3(op.p[3], op.p[4], op.p[5]), op.p[6], op.p[7]), op.mat_id, cp };
                break;
            case OP_CONE:
                vstack[vp++] = { sd_cone(cp, float3(op.p[0], op.p[1], op.p[2]), op.p[3], op.p[4], op.p[5]), op.mat_id, cp };
                break;
            case OP_OCTAHEDRON:
                vstack[vp++] = { sd_octahedron(cp, float3(op.p[0], op.p[1], op.p[2]), op.p[3]), op.mat_id, cp };
                break;
            case OP_TORUS:
                vstack[vp++] = { sd_torus(cp, float3(op.p[0], op.p[1], op.p[2]), op.p[3], op.p[4]), op.mat_id, cp };
                break;
            case OP_HEX_PRISM:
                vstack[vp++] = { sd_hex_prism(cp, float3(op.p[0], op.p[1], op.p[2]), op.p[3], op.p[4]), op.mat_id, cp };
                break;
            case OP_BLADE:
                vstack[vp++] = { sd_blade(cp, float3(op.p[0], op.p[1], op.p[2]), op.p[3], op.p[4], op.p[5], op.p[6], op.p[7]), op.mat_id, cp };
                break;
            case OP_CAPE_SHEET:
                vstack[vp++] = { sd_cape_sheet(cp, float3(op.p[0], op.p[1], op.p[2]), op.p[3], op.p[4], op.p[5], op.p[6], op.p[7], op.p[8]), op.mat_id, cp };
                break;
            case OP_AXE_HEAD:
                vstack[vp++] = { sd_axe_head(cp, float3(op.p[0], op.p[1], op.p[2]), op.p[3], op.p[4], op.p[5], op.p[6]), op.mat_id, cp };
                break;
            case OP_DISPLACE_FBM:
                if (vp > 0) {
                    int oct = clamp((int)op.p[2], 1, 4);
                    vstack[vp - 1].d += fbm3(cp * op.p[0], oct) * op.p[1];
                }
                break;
            case OP_SHELL:
                if (vp > 0) vstack[vp - 1].d = fabs(vstack[vp - 1].d) - op.p[0];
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
                    float k = max(op.p[0], 1e-5f);
                    float h = max(k - fabs(a.d - b.d), 0.0f) / k;
                    float d = min(a.d, b.d) - h * h * k * 0.25f;
                    vstack[vp - 1] = { d, (a.d <= b.d) ? a.m : b.m, (a.d <= b.d) ? a.lp : b.lp };
                }
                break;
            case OP_SUB:
                if (vp >= 2) {
                    SDValLocal b = vstack[--vp];
                    SDValLocal a = vstack[vp - 1];
                    vstack[vp - 1] = { max(a.d, -b.d), a.m, a.lp };
                }
                break;
            case OP_SSUB:
                if (vp >= 2) {
                    SDValLocal b = vstack[--vp];
                    SDValLocal a = vstack[vp - 1];
                    float k = max(op.p[0], 1e-5f);
                    float h = clamp(0.5f - 0.5f * (a.d + b.d) / k, 0.0f, 1.0f);
                    float d = a.d * (1.0f - h) + (-b.d) * h + k * h * (1.0f - h);
                    vstack[vp - 1] = { d, a.m, a.lp };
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
    if (vp <= 0) { *out_mat = 0; *out_local_p = world_p; return 1e5f; }
    *out_mat = vstack[0].m;
    *out_local_p = vstack[0].lp;
    return vstack[0].d;
}

static float query_sdf_local(float3 p, device const FFOpGPU* ops, int n_ops, device const FFTreeNodeGPU* tree, int has_tree, thread int* out_mat, thread float3* out_local_p) {
    if (!has_tree) return eval_sdf_local(p, ops, n_ops, out_mat, out_local_p);
    int todo_child[18];
    float todo_lower[18];
    int top = 0, index = 0, best_at = 0x7fffffff;
    int winner = 0;
    float3 best_lp = p;
    float best = FLT_MAX, limit = FLT_MAX;
    for (;;) {
        device const FFTreeNodeGPU& node = tree[index];
        if (node.count == 0) {
            int a = index + 1, b = node.first;
            float da = lower_bound(tree[a], p), db = lower_bound(tree[b], p);
            if (da > db) {
                int s = a; a = b; b = s;
                float d = da; da = db; db = d;
            }
            if (db <= limit) {
                todo_child[top] = b;
                todo_lower[top++] = db;
            }
            if (da <= limit) { index = a; continue; }
        } else {
            int mat = 0;
            float3 lp = p;
            float d = eval_sdf_local(p, ops + node.first, node.count, &mat, &lp);
            if (d < best || (d == best && node.first < best_at)) {
                best = d;
                best_at = node.first;
                winner = mat;
                best_lp = lp;
                limit = max(0.0f, d);
            }
        }
        while (top > 0 && todo_lower[top - 1] > limit) --top;
        if (top == 0) break;
        index = todo_child[--top];
    }
    *out_mat = winner;
    *out_local_p = best_lp;
    return best;
}

static inline float3 calc_normal(float3 p, device const FFOpGPU* ops, int n_ops, device const FFTreeNodeGPU* tree, int has_tree, float dc, thread float* out_curv) {
    const float e = 0.0032f;
    int dummy = 0;
    float d0 = query_sdf(p + float3(e, -e, -e), ops, n_ops, tree, has_tree, &dummy);
    float d1 = query_sdf(p + float3(-e, -e, e), ops, n_ops, tree, has_tree, &dummy);
    float d2 = query_sdf(p + float3(-e, e, -e), ops, n_ops, tree, has_tree, &dummy);
    float d3 = query_sdf(p + float3(e, e, e), ops, n_ops, tree, has_tree, &dummy);
    float3 n = float3(d0 - d1 - d2 + d3, -d0 - d1 + d2 + d3, -d0 + d1 - d2 + d3);
    *out_curv = clamp(((d0 + d1 + d2 + d3) * 0.25f - dc) / e, 0.0f, 1.0f);
    float l = length(n);
    return l > 1e-6f ? (n / l) : float3(0.0f, 1.0f, 0.0f);
}

static inline float calc_ao(float3 p, float3 n, device const FFOpGPU* ops, int n_ops, device const FFTreeNodeGPU* tree, int has_tree) {
    const float hs[5] = { 0.03f, 0.08f, 0.16f, 0.28f, 0.42f };
    float ao = 0.0f, w = 0.45f;
    int dummy = 0;
    for (int i = 0; i < 5; ++i) {
        float d = query_sdf(p + n * hs[i], ops, n_ops, tree, has_tree, &dummy);
        ao += w * clamp(d / hs[i], 0.0f, 1.0f);
        w *= 0.62f;
    }
    return clamp(0.26f + 0.78f * ao, 0.22f, 1.0f);
}

static inline float calc_soft_shadow(float3 p, float3 ldir, device const FFOpGPU* ops, int n_ops, device const FFTreeNodeGPU* tree, int has_tree) {
    float res = 1.0f;
    float t = 0.035f;
    int dummy = 0;
    for (int i = 0; i < 16; ++i) {
        float d = query_sdf(p + ldir * t, ops, n_ops, tree, has_tree, &dummy);
        if (d < 0.002f) return 0.30f;
        res = min(res, 7.5f * d / t);
        t += clamp(d, 0.025f, 0.22f);
        if (t > 2.2f) break;
    }
    return clamp(0.30f + 0.70f * clamp(res, 0.0f, 1.0f), 0.30f, 1.0f);
}

static inline float scale_relief(float u, float v) {
    float row = floor(v);
    u += 0.5f * (row - 2.0f * floor(row * 0.5f));
    float x = fabs(u - floor(u) - 0.5f) * 2.0f, y = v - row;
    float e = y - (0.76f - 0.46f * x * x);
    float groove = 1.0f - clamp(fabs(e) * 12.0f, 0.0f, 1.0f);
    float edge = 1.0f - clamp(fabs(e - 0.135f) * 8.0f, 0.0f, 1.0f);
    return 1.0f - 0.43f * groove + 0.18f * edge;
}

struct MatProp {
    float3 base;
    float metallic;
    float roughness;
    float specular_gain;
    float3 emissive;
    float3 rim;
    float3 bump_n;
    float cavity;
    float ridge;
    int shading_mode;
    float hair_luster;
};

static inline float3 relief_bump_normal(float3 n, float3 grad, float strength) {
    float3 gt = grad - n * dot(grad, n);
    return normalize(n - gt * strength);
}

static inline void eval_cloth_relief(float3 p, float3 n, float sc, float amp, float str, thread MatProp& mp) {
    float a = clamp(amp, 0.0f, 1.8f);
    float f1 = sc * 2.85f;
    float f2 = sc * 1.75f;
    float sw_arg = p.y * f1 * 0.34f + p.z * f1 * 0.24f;
    float sw = sin(sw_arg) * 0.90f;
    float sw_c = cos(sw_arg) * 0.90f;
    float p1 = (p.x * 1.18f + p.z * 0.76f) * f1 + sw;
    float dp1_dx = 1.18f * f1;
    float dp1_dy = sw_c * (f1 * 0.34f);
    float dp1_dz = 0.76f * f1 + sw_c * (f1 * 0.24f);
    float s1 = sin(p1), c1 = cos(p1);
    float dh1_dp1 = c1 + 0.52f * cos(2.0f * p1 - 0.45f);
    float sx = (p.x >= 0.0f) ? 1.0f : -1.0f;
    float p2 = (p.y * 1.08f + fabs(p.x) * 0.52f - p.z * 0.42f) * f2 + 0.55f * s1;
    float c2 = cos(p2);
    float dp2_dx = 0.52f * sx * f2 + 0.55f * c1 * dp1_dx;
    float dp2_dy = 1.08f * f2 + 0.55f * c1 * dp1_dy;
    float dp2_dz = -0.42f * f2 + 0.55f * c1 * dp1_dz;
    float h = 0.68f * (s1 + 0.26f * sin(2.0f * p1 - 0.45f)) + 0.32f * sin(p2);
    float inv_f = 1.0f / max(f1, 1.0f);
    float3 grad = float3(
        (0.68f * dh1_dp1 * dp1_dx + 0.32f * c2 * dp2_dx) * inv_f,
        (0.68f * dh1_dp1 * dp1_dy + 0.32f * c2 * dp2_dy) * inv_f,
        (0.68f * dh1_dp1 * dp1_dz + 0.32f * c2 * dp2_dz) * inv_f
    );
    mp.bump_n = relief_bump_normal(n, grad, str * a);
    mp.cavity = clamp(1.0f - clamp(-h * 0.68f, 0.0f, 1.0f) * 0.44f * a, 0.42f, 1.0f);
    mp.ridge = clamp((h - 0.18f) * 0.55f * a, 0.0f, 0.42f);
}

static inline float chiseled_stone_h(float3 p, float sc) {
    float n1 = value_noise3(p * (sc * 0.95f));
    float n2 = value_noise3(p * (sc * 2.15f));
    float strata = sin(p.y * sc * 2.4f + n1 * 2.6f);
    float ridge1 = 1.0f - 2.0f * fabs(n1);
    float cut = 1.0f - 2.0f * fabs(n2);
    return 0.50f * ridge1 + 0.32f * cut + 0.18f * strata;
}

static inline void eval_stone_relief(float3 p, float3 n, float sc, float amp, float str, thread MatProp& mp) {
    float a = clamp(amp, 0.0f, 1.8f);
    float e = 0.032f / max(sc * 0.25f, 0.6f);
    float h0 = chiseled_stone_h(p, sc);
    float hx = chiseled_stone_h(p + float3(e, 0.0f, 0.0f), sc) - h0;
    float hy = chiseled_stone_h(p + float3(0.0f, e, 0.0f), sc) - h0;
    float hz = chiseled_stone_h(p + float3(0.0f, 0.0f, e), sc) - h0;
    float inv_es = 1.65f / max(e * sc, 0.04f);
    float3 grad = float3(hx * inv_es, hy * inv_es, hz * inv_es);
    mp.bump_n = relief_bump_normal(n, grad, str * a);
    mp.cavity = clamp(1.0f - clamp(-h0 * 0.85f + 0.12f, 0.0f, 1.0f) * 0.56f * a, 0.30f, 1.0f);
    mp.ridge = clamp((h0 - 0.14f) * 0.78f * a, 0.0f, 0.58f);
}

static inline void eval_hammered_relief(float3 p, float3 n, float sc, float amp, float str, float curv, thread MatProp& mp) {
    float a = clamp(amp, 0.0f, 1.8f);
    float f1 = sc * 3.4f;
    float sx = sin(p.x * f1), cx = cos(p.x * f1);
    float sy = sin(p.y * f1), cy = cos(p.y * f1);
    float sz = sin(p.z * f1), cz = cos(p.z * f1);
    float h1 = sx * sy * sz;
    float3 g1 = float3(cx * sy * sz, sx * cy * sz, sx * sy * cz);
    float f2 = f1 * 1.618f;
    float qx = (p.x * 0.80f - p.z * 0.60f) * f2;
    float qy = (p.y * 0.86f + p.x * 0.50f) * f2;
    float qz = (p.z * 0.80f + p.x * 0.60f) * f2;
    float sx2 = sin(qx), cx2 = cos(qx);
    float sy2 = sin(qy), cy2 = cos(qy);
    float sz2 = sin(qz), cz2 = cos(qz);
    float h2 = sx2 * sy2 * sz2;
    float g2x = cx2 * sy2 * sz2 * 0.80f + sx2 * cy2 * sz2 * 0.50f + sx2 * sy2 * cz2 * 0.60f;
    float g2y = sx2 * cy2 * sz2 * 0.86f;
    float g2z = -cx2 * sy2 * sz2 * 0.60f + sx2 * sy2 * cz2 * 0.80f;
    float h = 0.65f * h1 + 0.35f * h2;
    float3 grad = float3(0.65f * g1.x + 0.35f * g2x, 0.65f * g1.y + 0.35f * g2y, 0.65f * g1.z + 0.35f * g2z);
    mp.bump_n = relief_bump_normal(n, grad, str * a);
    mp.cavity = clamp(1.0f - clamp(-h * 0.85f, 0.0f, 1.0f) * 0.32f * a, 0.65f, 1.0f);
    mp.ridge = clamp((h * 0.35f + clamp(curv * 1.4f, 0.0f, 0.5f)) * a, 0.0f, 0.48f);
}

static inline MatProp eval_mat(float3 p, float3 n, int mid, float curv, device const FFCustomMatGPU* custom_mats, int n_custom_mats) {
    MatProp mp;
    float3 base = float3(0.5f, 0.5f, 0.5f), em = float3(0.0f), rim = float3(0.7f, 0.8f, 1.0f);
    float met = 0.1f, rgh = 0.6f;
    mp.specular_gain = 1.0f;
    mp.bump_n = n;
    mp.cavity = 1.0f;
    mp.ridge = 0.0f;
    mp.shading_mode = 0;
    mp.hair_luster = 0.0f;

    if (mid >= 64 && mid < 64 + n_custom_mats) {
        device const FFCustomMatGPU& cm = custom_mats[mid - 64];
        base = float3(cm.base[0], cm.base[1], cm.base[2]);
        met = cm.metallic;
        rgh = cm.roughness;
        mp.specular_gain = cm.specular_gain;
        em = float3(cm.emissive[0], cm.emissive[1], cm.emissive[2]);
        rim = float3(cm.rim[0], cm.rim[1], cm.rim[2]);
        float sc = cm.pattern_scale > 1e-3f ? cm.pattern_scale : 4.5f;
        float amp = cm.pattern_amp > 0.0f ? cm.pattern_amp : 1.0f;
        switch (cm.pattern) {
            case 1: {
                float cb = clamp(curv * 1.5f, 0.0f, 0.35f) * 0.45f * amp;
                float ng = value_noise3(p * (sc * 3.0f)) * 0.04f * amp;
                base = clamp(base + cb + ng, 0.0f, 1.0f);
                eval_hammered_relief(p, n, sc, amp, 0.28f, curv, mp);
                break;
            }
            case 2: {
                float w = sin(p.y * sc * 5.0f + p.x * sc * 2.5f) * 0.048f * amp;
                base = clamp(base + float3(w, w * 0.7f, w * 0.7f), 0.0f, 1.0f);
                eval_cloth_relief(p, n, sc, amp, 0.48f, mp);
                break;
            }
            case 3: {
                float vein = fabs(fbm3(p * sc, 3));
                float crack = clamp(1.0f - vein / 0.14f, 0.0f, 1.0f);
                crack = crack * crack * amp;
                float3 cc = float3(cm.crack_col[0], cm.crack_col[1], cm.crack_col[2]);
                float3 ccl = clamp(cc, 0.0f, 1.0f);
                base = base * (1.0f - crack * 0.85f) + ccl * (crack * 0.85f);
                em += cc * (crack * 1.4f);
                break;
            }
            case 4: {
                float vein = fabs(fbm3(p * sc, 2));
                float mv = clamp(1.0f - vein / 0.14f, 0.0f, 1.0f) * 0.12f * amp;
                base = clamp(base - float3(mv * 0.8f, mv * 0.9f, mv * 1.1f), 0.0f, 1.0f);
                break;
            }
            case 5: {
                float g = (fbm3(p * sc, 2) * 0.055f + clamp(n.y, 0.0f, 1.0f) * 0.06f) * amp;
                base = clamp(base + g, 0.0f, 1.0f);
                eval_stone_relief(p, n, sc, amp, 0.85f, mp);
                break;
            }
            case 6: {
                float band = 0.72f + 0.48f * amp * (0.5f + 0.5f * sin(p.y * sc * 2.0f + p.x * sc * 1.3f));
                em *= band;
                break;
            }
            case 7: {
                float sheen = (0.5f + 0.5f * sin(p.y * sc * 2.5f + p.x * sc * 1.3f)) * amp;
                em += base * (0.14f * sheen);
                break;
            }
            case 8: {
                float3 w = n * n;
                w = w * w;
                float wsum = w.x + w.y + w.z + 1e-8f;
                float gain = (w.x * scale_relief(p.y * sc, p.z * sc * 0.82f) +
                              w.y * scale_relief(p.x * sc, p.z * sc * 0.82f) +
                              w.z * scale_relief(p.x * sc, p.y * sc * 0.82f)) / wsum;
                float grain = value_noise3(p * (sc * 3.5f)) * 0.10f;
                float a_sc = clamp(amp, 0.0f, 1.5f);
                base *= 1.0f + a_sc * (gain - 1.0f + grain);
                float se = 0.018f / max(sc * 0.25f, 0.5f);
                float gx = (w.x * scale_relief((p.y + se) * sc, p.z * sc * 0.82f) +
                            w.y * scale_relief((p.x + se) * sc, p.z * sc * 0.82f) +
                            w.z * scale_relief((p.x + se) * sc, p.y * sc * 0.82f)) / wsum - gain;
                float gy = (w.x * scale_relief(p.y * sc, (p.z + se) * sc * 0.82f) +
                            w.y * scale_relief(p.x * sc, (p.z + se) * sc * 0.82f) +
                            w.z * scale_relief(p.x * sc, (p.y + se) * sc * 0.82f)) / wsum - gain;
                mp.bump_n = relief_bump_normal(n, float3(gx * 4.0f, gy * 4.0f, (gx - gy) * 2.0f), 0.35f * a_sc);
                mp.cavity = clamp(1.0f - clamp(1.0f - gain, 0.0f, 0.6f) * 0.85f * a_sc, 0.45f, 1.0f);
                mp.ridge = clamp((gain - 1.0f) * 1.4f * a_sc, 0.0f, 0.38f);
                break;
            }
            case 9: {
                eval_cloth_relief(p, n, sc, amp, 0.62f, mp);
                float fm = (mp.ridge - (1.0f - mp.cavity) * 0.45f) * 0.14f;
                base = clamp(base + float3(fm, fm * 0.85f, fm * 0.75f), 0.0f, 1.0f);
                break;
            }
            case 10: {
                eval_stone_relief(p, n, sc, amp, 1.05f, mp);
                float sm = (mp.ridge * 0.16f - (1.0f - mp.cavity) * 0.12f) + clamp(n.y, 0.0f, 1.0f) * 0.05f * amp;
                base = clamp(base + sm, 0.0f, 1.0f);
                break;
            }
            case 11: {
                eval_hammered_relief(p, n, sc, amp, 0.42f, curv, mp);
                float cb = clamp(curv * 1.5f, 0.0f, 0.35f) * 0.42f * amp + mp.ridge * 0.08f;
                base = clamp(base + cb, 0.0f, 1.0f);
                break;
            }
            case 12: {
                mp.shading_mode = 1;
                break;
            }
            case 13: {
                mp.shading_mode = 2;
                float ang = (p.x == 0.0f && p.z == 0.0f) ? 0.0f : atan2(p.x, p.z);
                float flute = sin(ang * sc * 3.2f + p.y * 4.0f);
                float grad_s = cos(ang * sc * 3.2f + p.y * 4.0f);
                mp.bump_n = relief_bump_normal(n, float3(grad_s * 0.45f, 0.0f, -grad_s * 0.45f), 0.32f * amp);
                mp.cavity = clamp(1.0f - clamp(-flute * 0.5f, 0.0f, 1.0f) * 0.24f * amp, 0.72f, 1.0f);
                mp.ridge = clamp(flute * 0.28f * amp, 0.0f, 0.32f);
                mp.hair_luster = clamp(amp, 0.25f, 1.5f);
                break;
            }
            default: break;
        }
        mp.base = base; mp.metallic = met; mp.roughness = rgh; mp.emissive = em; mp.rim = rim;
        return mp;
    }

    switch (mid) {
        case MAT_DARK_STEEL:   base=float3(0.42f,0.47f,0.58f); met=0.76f; rgh=0.25f; rim=float3(0.78f,0.90f,1.00f); break;
        case MAT_TRIM_GOLD:    base=float3(0.96f,0.76f,0.30f); met=0.88f; rgh=0.20f; em=float3(0.10f,0.05f,0.00f); rim=float3(1.00f,0.92f,0.55f); break;
        case MAT_CRIMSON_CAPE: base=float3(0.78f,0.14f,0.18f); met=0.05f; rgh=0.74f; rim=float3(1.00f,0.46f,0.34f); break;
        case MAT_LEATHER:      base=float3(0.28f,0.20f,0.15f); met=0.08f; rgh=0.70f; rim=float3(0.52f,0.42f,0.34f); break;
        case MAT_GLOW_EMBER:   base=float3(1.00f,0.52f,0.12f); met=0.10f; rgh=0.20f; em=float3(1.45f,0.56f,0.10f); rim=float3(1.00f,0.84f,0.36f); break;
        case MAT_OBSIDIAN:     base=float3(0.28f,0.32f,0.42f); met=0.30f; rgh=0.42f; rim=float3(0.52f,0.90f,1.00f); break;
        case MAT_CRYSTAL_CYAN: base=float3(0.30f,0.92f,1.00f); met=0.38f; rgh=0.14f; em=float3(0.44f,1.08f,1.25f); rim=float3(0.82f,1.00f,1.00f); break;
        case MAT_MAGMA_CRUST:  base=float3(0.22f,0.16f,0.16f); met=0.14f; rgh=0.64f; rim=float3(0.98f,0.44f,0.18f); break;
        case MAT_MAGMA_GLOW:   base=float3(1.00f,0.38f,0.08f); met=0.05f; rgh=0.25f; em=float3(1.52f,0.50f,0.08f); rim=float3(1.00f,0.68f,0.22f); break;
        case MAT_FROST_STONE:  base=float3(0.36f,0.46f,0.58f); met=0.20f; rgh=0.48f; rim=float3(0.68f,0.92f,1.00f); break;
        case MAT_FROST_ICE:    base=float3(0.55f,0.90f,1.00f); met=0.32f; rgh=0.12f; em=float3(0.26f,0.72f,1.10f); rim=float3(0.90f,0.98f,1.00f); break;
        case MAT_VOID_SHELL:   base=float3(0.24f,0.18f,0.36f); met=0.36f; rgh=0.36f; rim=float3(0.82f,0.52f,1.00f); break;
        case MAT_VOID_VIOLET:  base=float3(0.76f,0.32f,1.00f); met=0.18f; rgh=0.20f; em=float3(0.95f,0.36f,1.35f); rim=float3(0.95f,0.70f,1.00f); break;
        case MAT_JADE_STONE:   base=float3(0.22f,0.38f,0.34f); met=0.24f; rgh=0.45f; rim=float3(0.45f,0.95f,0.72f); break;
        case MAT_JADE_GLOW:    base=float3(0.28f,0.96f,0.62f); met=0.20f; rgh=0.18f; em=float3(0.28f,1.15f,0.64f); rim=float3(0.75f,1.00f,0.85f); break;
        case MAT_BLOOD_IRON:   base=float3(0.34f,0.20f,0.24f); met=0.65f; rgh=0.32f; rim=float3(1.00f,0.36f,0.42f); break;
        case MAT_BLOOD_GLOW:   base=float3(1.00f,0.22f,0.28f); met=0.10f; rgh=0.22f; em=float3(1.42f,0.26f,0.30f); rim=float3(1.00f,0.58f,0.58f); break;
        case MAT_STONE_WALL:   base=float3(0.42f,0.43f,0.50f); met=0.05f; rgh=0.80f; rim=float3(0.64f,0.70f,0.84f); break;
        case MAT_STONE_PLINTH: base=float3(0.31f,0.33f,0.40f); met=0.06f; rgh=0.78f; rim=float3(0.54f,0.60f,0.74f); break;
        case MAT_SLATE_ROOF:   base=float3(0.26f,0.32f,0.46f); met=0.22f; rgh=0.48f; rim=float3(0.58f,0.75f,1.00f); break;
        case MAT_HEARTH_GLOW:  base=float3(0.96f,0.34f,0.06f); met=0.00f; rgh=0.30f; em=float3(1.28f,0.38f,0.06f); rim=float3(1.00f,0.65f,0.22f); break;
        case MAT_ANVIL_IRON:   base=float3(0.42f,0.45f,0.53f); met=0.80f; rgh=0.28f; rim=float3(0.80f,0.88f,1.00f); break;
        case MAT_WOOD_CHAR:    base=float3(0.32f,0.21f,0.14f); met=0.04f; rgh=0.84f; rim=float3(0.58f,0.42f,0.26f); break;
        case MAT_ARCANE_GOLD:  base=float3(1.00f,0.84f,0.38f); met=0.48f; rgh=0.20f; em=float3(0.68f,0.48f,0.12f); rim=float3(1.00f,0.94f,0.60f); break;
        case MAT_IVORY_MARBLE: base=float3(0.91f,0.89f,0.84f); met=0.15f; rgh=0.34f; rim=float3(1.00f,0.94f,0.78f); break;
        case MAT_BONE:         base=float3(0.84f,0.80f,0.72f); met=0.06f; rgh=0.68f; rim=float3(0.96f,0.92f,0.80f); break;
        case MAT_SLIME_OOZE:   base=float3(0.20f,0.86f,0.44f); met=0.28f; rgh=0.10f; em=float3(0.08f,0.34f,0.14f); rim=float3(0.70f,1.00f,0.78f); break;
        case MAT_WARM_BRICK:   base=float3(0.56f,0.52f,0.46f); met=0.03f; rgh=0.86f; rim=float3(0.78f,0.74f,0.64f); break;
        case MAT_TILE_ROOF:    base=float3(0.54f,0.38f,0.22f); met=0.05f; rgh=0.72f; rim=float3(0.88f,0.72f,0.44f); break;
        case MAT_AWNING_BLUE:  base=float3(0.22f,0.36f,0.72f); met=0.02f; rgh=0.82f; rim=float3(0.72f,0.82f,0.98f); break;
        case MAT_AWNING_RED:   base=float3(0.72f,0.20f,0.18f); met=0.02f; rgh=0.82f; rim=float3(0.96f,0.74f,0.66f); break;
        default: break;
    }

    if (mid == MAT_IVORY_MARBLE) {
        float vein = fabs(fbm3(p * 5.5f, 2));
        float mv = clamp(1.0f - vein / 0.14f, 0.0f, 1.0f) * 0.10f;
        base = clamp(base - float3(mv * 0.8f, mv * 0.9f, mv * 1.1f), 0.0f, 1.0f);
    } else if (mid == MAT_SLIME_OOZE) {
        float sheen = 0.5f + 0.5f * sin(p.y * 12.0f + p.x * 6.0f);
        em.y += 0.14f * sheen;
    }

    if (mid == MAT_DARK_STEEL || mid == MAT_ANVIL_IRON || mid == MAT_BLOOD_IRON) {
        float cb = clamp(curv * 1.5f, 0.0f, 0.35f) * 0.45f;
        float ng = value_noise3(p * 14.0f) * 0.04f;
        base = clamp(base + cb + ng, 0.0f, 1.0f);
        eval_hammered_relief(p, n, 4.2f, 1.0f, 0.26f, curv, mp);
    } else if (mid == MAT_CRIMSON_CAPE) {
        float w = sin(p.y * 26.0f + p.x * 12.0f) * 0.045f;
        base.x = clamp(base.x + w, 0.0f, 1.0f);
        base.y = clamp(base.y + w * 0.4f, 0.0f, 1.0f);
        eval_cloth_relief(p, n, 3.8f, 1.0f, 0.52f, mp);
    } else if (mid == MAT_MAGMA_CRUST) {
        float vein = fabs(fbm3(p * 4.4f, 3));
        float crack = clamp(1.0f - vein / 0.14f, 0.0f, 1.0f);
        crack *= crack;
        base = base * (1.0f - crack) + float3(1.0f, 0.35f, 0.06f) * crack;
        em += float3(1.55f, 0.46f, 0.07f) * crack;
        eval_stone_relief(p, n, 4.4f, 1.0f, 0.68f, mp);
    } else if (mid == MAT_VOID_SHELL) {
        float vein = fabs(fbm3(p * 4.8f, 2));
        float crack = clamp(1.0f - vein / 0.11f, 0.0f, 1.0f);
        crack *= crack;
        em += float3(0.85f, 0.25f, 1.25f) * crack;
        eval_stone_relief(p, n, 4.8f, 0.9f, 0.58f, mp);
    } else if (mid == MAT_OBSIDIAN || mid == MAT_FROST_STONE || mid == MAT_JADE_STONE) {
        float g = fbm3(p * 4.8f, 2) * 0.055f + clamp(n.y, 0.0f, 1.0f) * 0.06f;
        base = clamp(base + g, 0.0f, 1.0f);
        eval_stone_relief(p, n, 4.8f, 1.0f, 0.68f, mp);
    } else if (mid == MAT_STONE_WALL || mid == MAT_STONE_PLINTH) {
        float row_i = floor(p.y * 3.2f);
        float shift = fmod(fabs(row_i), 2.0f) * 0.35f;
        float my = fabs(fmod(fabs(p.y) * 3.2f, 1.0f) - 0.5f);
        float mx = fabs(fmod(fabs(p.x + p.z) * 2.1f + shift, 1.0f) - 0.5f);
        float mortar = (my > 0.45f || mx > 0.45f) ? 1.0f : 0.0f;
        float spk = value_noise3(p * 8.0f) * 0.05f;
        float fac = 1.0f - mortar * 0.38f;
        base = clamp(base * fac + spk, 0.0f, 1.0f);
    } else if (mid == MAT_SLATE_ROOF) {
        float sh = fmod(fabs(p.y) * 6.5f, 1.0f);
        float edge = sh < 0.14f ? 0.25f : 0.0f;
        float spk = value_noise3(p * 7.0f) * 0.04f;
        base = clamp(base * (1.0f - edge) + spk, 0.0f, 1.0f);
    } else if (mid == MAT_WARM_BRICK) {
        float fy = fabs(p.y) * 6.0f;
        float row_i = floor(fy);
        float shift = fmod(row_i, 2.0f) * 0.5f;
        float fx = fabs(p.x + p.z) * 4.4f + shift;
        float my = fabs(fmod(fy, 1.0f) - 0.5f);
        float mx = fabs(fmod(fx, 1.0f) - 0.5f);
        float mortar = (my > 0.43f || mx > 0.43f) ? 1.0f : 0.0f;
        float bh = sin(floor(fx) * 12.9898f + row_i * 78.233f) * 43758.5453f;
        float jitter = (bh - floor(bh) - 0.5f) * 0.13f;
        float grime = clamp((0.45f - p.y) * 0.42f, 0.0f, 0.22f);
        float spk = value_noise3(p * 11.0f) * 0.035f;
        float fac = (1.0f - mortar * 0.40f) * (1.0f - grime);
        base.x = clamp((base.x + jitter) * fac + spk, 0.0f, 1.0f);
        base.y = clamp((base.y + jitter * 0.92f) * fac + spk + grime * 0.04f, 0.0f, 1.0f);
        base.z = clamp((base.z + jitter * 0.80f) * fac + spk, 0.0f, 1.0f);
    } else if (mid == MAT_TILE_ROOF) {
        float fy = fabs(p.y) * 9.5f;
        float fx = (p.x + p.z) * 6.5f;
        float sh = fmod(fy, 1.0f);
        float ridge = (sh < 0.20f) ? 0.34f : ((sh > 0.82f) ? -0.10f : 0.0f);
        float col_gap = (fabs(fmod(fabs(fx), 1.0f) - 0.5f) > 0.44f) ? 0.22f : 0.0f;
        float spk = value_noise3(p * 8.5f) * 0.04f;
        float fac = 1.0f - ridge - col_gap;
        base = clamp(base * fac + spk, 0.0f, 1.0f);
    } else if (mid == MAT_AWNING_BLUE || mid == MAT_AWNING_RED) {
        float st = fmod(fabs(p.x * 5.2f + 10.0f), 1.0f);
        if (st > 0.50f) {
            base = float3(0.88f, 0.84f, 0.74f);
            rim = float3(0.96f, 0.94f, 0.86f);
        }
        float weave = sin(p.z * 32.0f) * 0.025f;
        base = clamp(base + weave, 0.0f, 1.0f);
    } else if (mid == MAT_CRYSTAL_CYAN || mid == MAT_FROST_ICE || mid == MAT_JADE_GLOW) {
        float band = 0.7f + 0.5f * (0.5f + 0.5f * sin(p.y * 10.0f + p.x * 6.0f));
        em *= band;
    }

    mp.base = base; mp.metallic = met; mp.roughness = rgh; mp.emissive = em; mp.rim = rim;
    return mp;
}

static inline float hue_lerp_deg(float h, float target, float t) {
    float diff = target - h;
    if (diff > 180.0f) diff -= 360.0f;
    if (diff < -180.0f) diff += 360.0f;
    float out = h + diff * t;
    if (out < 0.0f) out += 360.0f;
    if (out >= 360.0f) out -= 360.0f;
    return out;
}

static inline float3 ff_hue_shift_ramp(float3 base, int band) {
    float r = clamp(base.x, 0.0f, 1.0f);
    float g = clamp(base.y, 0.0f, 1.0f);
    float b = clamp(base.z, 0.0f, 1.0f);
    float mx = max(r, max(g, b));
    float mn = min(r, min(g, b));
    float d = mx - mn;
    float h = 0.0f;
    if (d > 1e-5f) {
        if (mx == r) h = 60.0f * fmod(((g - b) / d) + 6.0f, 6.0f);
        else if (mx == g) h = 60.0f * (((b - r) / d) + 2.0f);
        else h = 60.0f * (((r - g) / d) + 4.0f);
    }
    float s = (mx > 1e-5f) ? (d / mx) : 0.0f;
    float v = mx;

    if (band <= 0) {
        if (s < 0.08f) { h = 245.0f; s = clamp(s + 0.16f, 0.0f, 0.24f); }
        else { h = hue_lerp_deg(h, 245.0f, 0.28f); s = clamp(s + 0.14f, 0.0f, 0.96f); }
        v = clamp(v * 0.38f, 0.05f, 1.0f);
    } else if (band == 1) {
        if (s < 0.08f) { h = 245.0f; s = clamp(s + 0.09f, 0.0f, 0.16f); }
        else { h = hue_lerp_deg(h, 245.0f, 0.14f); s = clamp(s + 0.07f, 0.0f, 0.96f); }
        v = clamp(v * 0.66f, 0.08f, 1.0f);
    } else if (band == 2) {
        s = clamp(s * 1.04f, 0.0f, 0.98f);
        v = clamp(v * 0.98f, 0.0f, 1.0f);
    } else {
        if (s < 0.08f) { h = 52.0f; s = clamp(s + 0.05f, 0.0f, 0.10f); }
        else { h = hue_lerp_deg(h, 52.0f, 0.18f); s = clamp(s * 0.84f, 0.0f, 0.95f); }
        v = clamp(v * 1.24f + 0.09f, 0.0f, 1.0f);
    }

    float c = v * s;
    float x = c * (1.0f - fabs(fmod(h / 60.0f, 2.0f) - 1.0f));
    float m = v - c;
    float3 rgb = float3(0.0f);
    if (h < 60.0f)       rgb = float3(c, x, 0.0f);
    else if (h < 120.0f) rgb = float3(x, c, 0.0f);
    else if (h < 180.0f) rgb = float3(0.0f, c, x);
    else if (h < 240.0f) rgb = float3(0.0f, x, c);
    else if (h < 300.0f) rgb = float3(x, 0.0f, c);
    else                 rgb = float3(c, 0.0f, x);
    return rgb + float3(m);
}

static inline float3 ff_hue_shift_ramp_warm(float3 base, int band) {
    float r = clamp(base.x, 0.0f, 1.0f);
    float g = clamp(base.y, 0.0f, 1.0f);
    float b = clamp(base.z, 0.0f, 1.0f);
    float mx = max(r, max(g, b));
    float mn = min(r, min(g, b));
    float d = mx - mn;
    float h = 0.0f;
    if (d > 1e-5f) {
        if (mx == r) h = 60.0f * fmod(((g - b) / d) + 6.0f, 6.0f);
        else if (mx == g) h = 60.0f * (((b - r) / d) + 2.0f);
        else h = 60.0f * (((r - g) / d) + 4.0f);
    }
    float s = (mx > 1e-5f) ? (d / mx) : 0.0f;
    float v = mx;
    if (band <= 0) {
        h = hue_lerp_deg(h, 8.0f, 0.35f);
        s = clamp(s + 0.14f, 0.0f, 0.85f);
        v = clamp(v * 0.64f, 0.06f, 1.0f);
    } else if (band == 1) {
        h = hue_lerp_deg(h, 8.0f, 0.20f);
        s = clamp(s + 0.08f, 0.0f, 0.85f);
        v = clamp(v * 0.84f, 0.10f, 1.0f);
    } else if (band == 2) {
        v = clamp(v * 1.00f, 0.12f, 1.0f);
    } else {
        h = hue_lerp_deg(h, 42.0f, 0.16f);
        s = clamp(s * 0.82f, 0.0f, 1.0f);
        v = clamp(v * 1.10f, 0.0f, 1.0f);
    }
    float c = v * s;
    float x = c * (1.0f - fabs(fmod(h / 60.0f, 2.0f) - 1.0f));
    float m = v - c;
    float3 rgb = float3(0.0f);
    if (h < 60.0f)       rgb = float3(c, x, 0.0f);
    else if (h < 120.0f) rgb = float3(x, c, 0.0f);
    else if (h < 180.0f) rgb = float3(0.0f, c, x);
    else if (h < 240.0f) rgb = float3(0.0f, x, c);
    else if (h < 300.0f) rgb = float3(x, 0.0f, c);
    else                 rgb = float3(c, 0.0f, x);
    return rgb + float3(m);
}

kernel void ff_render_kernel(
    constant FFUniforms& u [[buffer(0)]],
    device const FFOpGPU* ops [[buffer(1)]],
    device const FFTreeNodeGPU* tree [[buffer(2)]],
    device const FFCustomMatGPU* custom_mats [[buffer(3)]],
    device uchar4* out_raw_rgba [[buffer(4)]],
    device float* out_depth [[buffer(5)]],
    device int* out_mat [[buffer(6)]],
    device uchar* out_hit [[buffer(7)]],
    device float4* out_em [[buffer(8)]],
    device float4* out_normal [[buffer(9)]],
    device uchar4* out_albedo [[buffer(10)]],
    uint2 gid [[thread_position_in_grid]]
) {
    int x = int(gid.x), y = int(gid.y);
    if (x >= u.W || y >= u.H) return;
    int idx = y * u.W + x;

    float px = ((float)x + 0.5f) / (float)u.W - 0.5f;
    float py = 0.5f - ((float)y + 0.5f) / (float)u.H;
    float3 orig = u.eye.xyz + u.right.xyz * (px * u.ortho_w) + u.up.xyz * (py * u.ortho_h);
    float3 fwd = u.fwd.xyz;
    const float eps = 0.0022f;
    const float hit_eps = (u.style == 1 || u.style == 7)
        ? max(eps, 0.22f * min(u.ortho_w / (float)u.W, u.ortho_h / (float)u.H))
        : eps;

    float tmin = 0.0f, tmax = 0.0f;
    if (!ray_aabb(orig, fwd, u.bmin.xyz, u.bmax.xyz, &tmin, &tmax) ||
        (u.has_tree != 0 && !may_hit(tree, orig, fwd, tmax, hit_eps))) {
        out_raw_rgba[idx] = uchar4(0, 0, 0, 0);
        out_depth[idx] = 1e9f;
        out_mat[idx] = 0;
        out_hit[idx] = 0;
        out_em[idx] = float4(0.0f);
        if (u.want_normal) out_normal[idx] = float4(0.0f);
        if (u.want_albedo) out_albedo[idx] = uchar4(0, 0, 0, 0);
        return;
    }

    float t = tmin;
    bool hit = false;
    int hit_mat = 0;
    float3 hit_p = orig;
    float hit_distance = 0.0f;
    for (int step = 0; step < 72; ++step) {
        float3 p = orig + fwd * t;
        int m = 0;
        float d = query_sdf(p, ops, u.n_ops, tree, u.has_tree, &m);
        if (d <= hit_eps) {
            hit = true;
            hit_mat = m;
            hit_p = p;
            hit_distance = d;
            break;
        }
        t += max(d * 0.90f, hit_eps * 0.75f);
        if (t > tmax) break;
    }

    if (!hit) {
        out_raw_rgba[idx] = uchar4(0, 0, 0, 0);
        out_depth[idx] = 1e9f;
        out_mat[idx] = 0;
        out_hit[idx] = 0;
        out_em[idx] = float4(0.0f);
        if (u.want_normal) out_normal[idx] = float4(0.0f);
        if (u.want_albedo) out_albedo[idx] = uchar4(0, 0, 0, 0);
        return;
    }

    float d_edge = 0.0f;
    if (u.dissolve > 0.001f) {
        float dn = 0.5f + 0.5f * fbm3(hit_p * 4.6f, 2);
        float thr = u.dissolve * 1.12f - clamp(hit_p.y * 0.14f, 0.0f, 0.22f);
        if (dn < thr) {
            out_raw_rgba[idx] = uchar4(0, 0, 0, 0);
            out_depth[idx] = 1e9f;
            out_mat[idx] = 0;
            out_hit[idx] = 0;
            out_em[idx] = float4(0.0f);
            if (u.want_normal) out_normal[idx] = float4(0.0f);
            if (u.want_albedo) out_albedo[idx] = uchar4(0, 0, 0, 0);
            return;
        }
        if (dn < thr + 0.14f) d_edge = 1.0f - (dn - thr) / 0.14f;
    }

    float curv = 0.0f;
    float3 n = calc_normal(hit_p, ops, u.n_ops, tree, u.has_tree, hit_distance, &curv);
    const float3 ldir = normalize(float3(-0.55f, 0.78f, 0.45f));
    const float3 vdir = -fwd;
    const float3 half_v = normalize(ldir + vdir);

    float ao = calc_ao(hit_p, n, ops, u.n_ops, tree, u.has_tree);
    float sh = (u.style != 1) ? calc_soft_shadow(hit_p, ldir, ops, u.n_ops, tree, u.has_tree) : 1.0f;

    float3 local_p = hit_p;
    int dummy_m = 0;
    query_sdf_local(hit_p, ops, u.n_ops, tree, u.has_tree, &dummy_m, &local_p);

    MatProp mp = eval_mat(local_p, n, hit_mat & 0xffff, curv, custom_mats, u.n_custom_mats);

    // Style 3 (painterly): subtle anisotropic brushstroke normal micro-bump (skip emissives)
    float3 n_shade = (u.style >= 2) ? mp.bump_n : n;
    float ao_eff = (u.style >= 2) ? clamp(ao * mp.cavity, 0.14f, 1.0f) : ao;
    if (u.style == 3) {
        float em_s = mp.emissive.x + mp.emissive.y + mp.emissive.z;
        float em_fade = clamp(1.0f - em_s * 0.75f, 0.0f, 1.0f);
        const float be = 0.028f;
        float3 bp = float3(local_p.x * 4.8f, local_p.y * 9.5f, local_p.z * 4.8f);
        float b0 = fbm3(bp, 2);
        float bx = fbm3(bp + float3(be * 4.8f, 0.0f, 0.0f), 2) - b0;
        float by = fbm3(bp + float3(0.0f, be * 9.5f, 0.0f), 2) - b0;
        float bz = fbm3(bp + float3(0.0f, 0.0f, be * 4.8f), 2) - b0;
        float b_amp = (0.008f + 0.012f * mp.roughness) * em_fade;
        n_shade = normalize(n_shade + float3(bx, by, bz) * (b_amp / be));
    }

    float ndotl = dot(n_shade, ldir);
    float ndotv = clamp(dot(n_shade, vdir), 0.0f, 1.0f);
    float ndoth = clamp(dot(n_shade, half_v), 0.0f, 1.0f);

    float cel = (ndotl > 0.42f) ? 1.08f : ((ndotl > -0.05f) ? 0.72f : 0.42f);
    cel = (0.75f * cel + 0.25f * (0.45f + 0.60f * clamp(ndotl * 0.5f + 0.5f, 0.0f, 1.0f))) * (0.45f + 0.55f * sh);

    float sky_f = 0.14f + 0.12f * clamp(n_shade.y, -0.4f, 1.0f);
    float gnd_b = clamp(-n_shade.y, 0.0f, 1.0f);
    float shine = 8.0f + (1.0f - mp.roughness) * 48.0f;
    float spec = safe_pow(ndoth, shine) * (0.25f + 0.85f * mp.metallic) * sh * mp.specular_gain;
    float rim = safe_pow(1.0f - ndotv, 2.3f) * (0.35f + 0.65f * clamp(n_shade.y * 0.5f + 0.5f, 0.0f, 1.0f)) * 0.68f * u.rim_gain;

    float cg = u.contrast_gain;
    float3 sc_col = mp.base * mp.metallic + (1.0f - mp.metallic);
    float3 lit;
    if (u.style == 1) {
        // Crisp 4-band per-material hue-shifting pixel clusters + quantized metal glint + upward rim
        float p_key = ndotl * 0.88f + (ao - 0.65f) * (mp.shading_mode == 1 ? 0.14f : 0.34f);
        int p_band = (p_key > 0.42f) ? 3 : ((p_key > 0.04f) ? 2 : ((p_key > -0.26f) ? 1 : 0));
        float3 ramp = (mp.shading_mode == 1) ? ff_hue_shift_ramp_warm(mp.base, p_band) : ff_hue_shift_ramp(mp.base, p_band);
        float cav = (mp.shading_mode == 1) ? (0.92f + 0.08f * ao) : ((p_band <= 1) ? (0.82f + 0.18f * ao) : (0.94f + 0.06f * ao));
        float raw_spec = (mp.shading_mode == 1) ? 0.0f : (safe_pow(ndoth, shine) * (0.30f + 0.85f * mp.metallic) * mp.specular_gain);
        float pspec = (raw_spec > 0.42f) ? 0.92f : ((raw_spec > 0.22f && mp.metallic > 0.35f) ? 0.46f : 0.0f);
        float hl_band = (mp.shading_mode == 2 && fabs(n_shade.y - 0.36f) < 0.22f && ndotl > -0.15f) ? (mp.hair_luster * 0.42f) : 0.0f;
        float raw_rim = safe_pow(1.0f - ndotv, 2.4f) * clamp(n_shade.y * 0.65f + 0.35f, 0.0f, 1.0f) * u.rim_gain;
        float prim = (raw_rim > 0.48f) ? 0.52f : 0.0f;
        lit = ramp * (cg * cav) + sc_col * pspec + (mp.base * 0.45f + 0.55f) * hl_band + mp.rim * prim + mp.emissive * 1.08f;
    } else if (u.style == 2) {
        // High-contrast Dry Cel / Anime Vector
        float l_band = ndotl * (0.35f + 0.65f * sh) + mp.ridge * 0.22f;
        float band_v = (l_band > 0.30f) ? 1.24f : ((l_band > -0.06f) ? 0.84f : 0.38f);
        float3 tint = (l_band > 0.30f) ? float3(1.08f, 1.03f, 0.90f)
                    : ((l_band > -0.06f) ? float3(1.00f, 0.99f, 1.02f) : float3(0.62f, 0.68f, 1.18f));
        float lum = dot(mp.base, float3(0.299f, 0.587f, 0.114f));
        float3 sat_base = clamp(mix(float3(lum), mp.base, 1.24f) + mp.ridge * 0.14f, 0.0f, 1.0f);
        float ao_c = (ao_eff < 0.48f) ? 0.66f : (0.82f + 0.18f * mp.cavity);
        float c_spec = 0.0f;
        if (mp.metallic > 0.28f || mp.roughness < 0.35f) {
            float cut = 0.89f - 0.10f * mp.metallic;
            if (ndoth > cut && sh > 0.50f) c_spec = (0.55f + 0.55f * mp.metallic) * mp.specular_gain;
        }
        float c_rim = ((1.0f - ndotv) > 0.70f && n_shade.y > -0.05f && l_band > -0.12f) ? (0.45f * u.rim_gain) : 0.0f;
        lit = sat_base * cg * (band_v * ao_c * tint + float3(sky_f * 0.14f, sky_f * 0.16f, sky_f * 0.24f))
            + sc_col * c_spec + mp.rim * c_rim + mp.emissive * 0.90f;
    } else if (u.style == 3) {
        // Painterly / Hand-painted Impasto
        float wrap = clamp((ndotl + 0.22f) / 1.22f, 0.0f, 1.0f);
        float dab1 = fbm3(float3(local_p.x * 7.5f, local_p.y * 15.0f, local_p.z * 7.5f), 2);
        float dab2 = value_noise3(float3(local_p.x * 16.0f, local_p.y * 30.0f, local_p.z * 16.0f));
        float brush = dab1 * 0.14f + dab2 * 0.05f;
        float plane = floor(clamp(wrap + brush * 0.45f, 0.0f, 0.99f) * 5.0f) / 4.0f;
        float diff = (0.24f + 0.92f * (0.55f * wrap + 0.45f * plane)) * (0.36f + 0.64f * sh);
        float wc_t = clamp(wrap * sh + brush * 0.25f + mp.ridge * 0.22f - (1.0f - mp.cavity) * 0.30f, 0.0f, 1.0f);
        float3 warm_cool = mix(float3(0.54f, 0.66f, 1.06f), float3(1.20f, 1.05f, 0.82f), wc_t);
        float ao_paint = 0.16f + 0.84f * safe_pow(ao_eff, 1.85f);
        float edge_wear = clamp(curv * 2.25f, 0.0f, 0.55f) * (0.32f + 0.68f * mp.metallic) + mp.ridge * 0.28f;
        float rough_gate = (1.0f - mp.roughness) * (1.0f - mp.roughness);
        float shine_p = 20.0f + (1.0f - mp.roughness) * 64.0f;
        float spec_p = safe_pow(ndoth, shine_p) * rough_gate * (0.08f + 0.92f * mp.metallic) * sh * mp.specular_gain;
        float3 base_w = clamp(mp.base + float3(edge_wear * 0.52f + brush * 0.10f, edge_wear * 0.46f + brush * 0.06f, edge_wear * 0.34f - brush * 0.08f), 0.0f, 1.0f);
        lit = base_w * cg * (diff * ao_paint * warm_cool + float3(sky_f * 0.30f + gnd_b * 0.26f, sky_f * 0.36f + gnd_b * 0.18f, sky_f * 0.58f + gnd_b * 0.12f))
            + sc_col * (spec_p * ao_eff * 0.65f) + mp.emissive * 0.85f;
    } else if (u.style == 4) {
        // Matte Clay / Toy Diorama
        float wrap = clamp((ndotl + 0.58f) / 1.58f, 0.0f, 1.0f);
        float diff = (0.44f + 0.68f * wrap) * (0.50f + 0.50f * sh);
        float ao_clay = safe_pow(ao_eff, 1.70f);
        float grain = value_noise3(local_p * 38.0f) * 0.026f;
        float avg = (mp.base.x + mp.base.y + mp.base.z) * 0.3333f;
        float3 dbase = mix(mp.base, float3(avg), 0.22f);
        float3 matte_base = clamp(dbase * 0.74f + float3(0.24f + grain, 0.23f + grain, 0.21f + grain), 0.0f, 1.0f);
        float3 sky_bounce = float3(sky_f * 0.48f + gnd_b * 0.30f, sky_f * 0.48f + gnd_b * 0.26f, sky_f * 0.52f + gnd_b * 0.22f);
        lit = matte_base * (diff * ao_clay * float3(1.08f, 1.04f, 0.98f) + sky_bounce * ao_clay)
            + mp.emissive * 0.35f;
    } else if (u.style == 5) {
        // Dark Comic / Mignola Ink
        float l_ink = ndotl * (0.30f + 0.70f * sh) + mp.ridge * 0.16f;
        float shade = clamp(l_ink * 0.5f + 0.5f, 0.0f, 1.0f) * (0.28f + 0.72f * ao_eff);
        float lum = dot(mp.base, float3(0.299f, 0.587f, 0.114f));
        float3 gritty = clamp(mix(float3(lum), mp.base, 0.62f) * float3(1.15f, 1.12f, 1.06f) + float3(0.04f, 0.03f, 0.02f) + mp.ridge * 0.12f, 0.0f, 1.0f);
        float band = (shade > 0.64f) ? 1.28f : ((shade > 0.42f) ? 0.84f : 0.0f);
        float s_px = max((float)u.W / 512.0f, 0.5f);
        float h1 = fmod(((float)x + (float)y) / s_px, 7.0f);
        float h2 = fmod(((float)x - (float)y + (float)u.H * 2.0f) / s_px, 7.0f);
        float hatch = 1.0f;
        if (shade < 0.66f && h1 < 2.4f) hatch = 0.0f;
        if (shade < 0.50f && h2 < 2.2f) hatch = 0.0f;
        if (l_ink < 0.02f || ao_eff < 0.40f || shade < 0.42f) hatch = 0.0f;
        float i_spec = (mp.metallic > 0.35f && ndoth > 0.90f && sh > 0.55f) ? (0.85f * mp.specular_gain) : 0.0f;
        float3 ink_col = float3(0.03f, 0.03f, 0.05f);
        lit = mix(ink_col, gritty * cg * band * float3(1.06f, 1.00f, 0.90f), hatch) + sc_col * i_spec + mp.emissive * 0.75f;
    } else if (u.style == 6) {
        // Watercolor / Paper Illustration
        float wt = clamp(ndotl * 0.5f + 0.5f, 0.0f, 1.0f);
        float diff = (0.58f + 0.44f * wt) * (0.64f + 0.36f * sh);
        float3 wash_tint = mix(float3(0.82f, 0.88f, 1.12f), float3(1.12f, 1.06f, 0.94f), wt);
        float gran = fbm3(local_p * 6.2f, 2) * 0.16f;
        float ps = 210.0f / max((float)u.W, 1.0f);
        float paper = value_noise3(float3((float)x * ps, (float)y * ps, 1.7f)) * 0.095f;
        float pool = safe_pow(1.0f - ndotv, 1.75f);
        float3 soft_base = clamp(mix(mp.base, float3(0.96f, 0.94f, 0.88f), 0.34f) + float3(gran + paper, gran * 0.9f + paper, -gran * 0.4f + paper), 0.0f, 1.0f);
        float ao_wc = 0.62f + 0.38f * ao_eff;
        lit = soft_base * (diff * ao_wc * wash_tint + float3(0.10f, 0.10f, 0.12f)) * (1.0f - 0.54f * pool)
            + mp.emissive * 0.45f;
    } else if (u.style == 7) {
        // HD-2D (Octopath-grade): crisp 4-band hue-shifted clusters, quantized metal-only spec, upward rim, selective bloom
        float h_l = ndotl * (0.42f + 0.58f * sh) + mp.ridge * 0.16f + (ao_eff - 0.68f) * (mp.shading_mode == 1 ? 0.12f : 0.26f);
        int h_band = (h_l > 0.38f) ? 3 : ((h_l > 0.04f) ? 2 : ((h_l > -0.24f) ? 1 : 0));
        float3 ramp = (mp.shading_mode == 1) ? ff_hue_shift_ramp_warm(mp.base, h_band) : ff_hue_shift_ramp(mp.base, h_band);
        float cav = (mp.shading_mode == 1) ? (0.92f + 0.08f * ao_eff) : ((h_band <= 1) ? (0.80f + 0.20f * ao_eff) : (0.94f + 0.06f * ao_eff));
        float raw_spec = (mp.shading_mode == 1) ? 0.0f : ((mp.metallic > 0.40f)
            ? (safe_pow(ndoth, 18.0f + (1.0f - mp.roughness) * 32.0f) * (mp.metallic - 0.32f) * 0.85f * sh * mp.specular_gain)
            : 0.0f);
        float h_spec = (raw_spec > 0.36f) ? 0.80f : ((raw_spec > 0.18f) ? 0.38f : 0.0f);
        float hl_band = (mp.shading_mode == 2 && fabs(n_shade.y - 0.36f) < 0.22f && ndotl > -0.15f) ? (mp.hair_luster * 0.42f) : 0.0f;
        float raw_rim = safe_pow(1.0f - ndotv, 2.5f) * clamp(n_shade.y * 0.70f + 0.30f, 0.0f, 1.0f) * u.rim_gain;
        float h_rim = (raw_rim > 0.45f) ? 0.44f : 0.0f;
        lit = ramp * (cg * cav) + sc_col * h_spec + (mp.base * 0.45f + 0.55f) * hl_band + mp.rim * h_rim + mp.emissive * 1.15f;
    } else {
        lit = mp.base * cg * (cel * ao + float3(sky_f * 0.45f + gnd_b * 0.22f, sky_f * 0.58f + gnd_b * 0.14f, sky_f * 0.90f + gnd_b * 0.10f))
            + sc_col * (spec * ao * 0.75f) + mp.rim * rim + mp.emissive;
    }

    lit = lit / (1.0f + 0.35f * max(lit - 0.85f, 0.0f));

    if (d_edge > 0.001f) {
        lit = lit * (1.0f - d_edge) + float3(1.00f, 0.84f, 0.42f) * d_edge;
    }
    if (u.hit_flash > 0.001f) {
        float hf = clamp(u.hit_flash, 0.0f, 0.92f);
        lit = lit * (1.0f - hf) + float3(1.00f, 0.96f, 0.92f) * hf;
    }

    uchar3 rgb = uchar3(clamp(lit * 255.0f, 0.0f, 255.0f));
    out_raw_rgba[idx] = uchar4(rgb.x, rgb.y, rgb.z, 255);
    out_depth[idx] = t;
    out_mat[idx] = hit_mat;
    out_hit[idx] = 1;
    float3 emv = clamp(mp.emissive * 0.42f + float3(0.85f, 0.65f, 0.25f) * d_edge, 0.0f, 1.0f);
    out_em[idx] = float4(emv, 0.0f);

    if (u.want_normal) {
        float3 n_out = (u.style >= 2) ? normalize(n * 0.55f + mp.bump_n * 0.45f) : n;
        float3 vn = float3(dot(n_out, u.right.xyz), dot(n_out, u.up.xyz), dot(n_out, vdir));
        float vnl = length(vn);
        vn = vnl > 1e-6f ? (vn / vnl) : float3(0.0f, 1.0f, 0.0f);
        out_normal[idx] = float4(vn, 0.0f);
    }
    if (u.want_albedo) {
        float3 a3 = clamp((mp.base * cg + mp.emissive * 0.45f) * 0.92f, 0.0f, 1.0f);
        uchar3 au = uchar3(a3 * 255.0f);
        out_albedo[idx] = uchar4(au.x, au.y, au.z, 255);
    }
}

struct FFVolAuraUniforms {
    float4 eye;
    float4 right;
    float4 up;
    float4 fwd;
    float4 bmin;
    float4 bmax;
    float4 vmin;
    float4 vmax;
    float4 inner_col;
    float4 mid_col;
    float4 outer_col;
    float ortho_w;
    float ortho_h;
    float thickness;
    float rise;
    float scale;
    float intensity;
    float front_opacity;
    float phase;
    int W;
    int H;
    int n_ops;
    int has_tree;
};

static inline float vol_smoothstep(float e0, float e1, float x) {
    float t = clamp((x - e0) / max(e1 - e0, 1e-5f), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

kernel void ff_volumetric_aura_kernel(
    constant FFVolAuraUniforms& u [[buffer(0)]],
    device const FFOpGPU* ops [[buffer(1)]],
    device const FFTreeNodeGPU* tree [[buffer(2)]],
    device uchar4* io_raw_rgba [[buffer(3)]],
    device const float* in_depth [[buffer(4)]],
    device const uchar* in_hit [[buffer(5)]],
    device float4* io_em [[buffer(6)]],
    uint2 gid [[thread_position_in_grid]]
) {
    int x = int(gid.x), y = int(gid.y);
    if (x >= u.W || y >= u.H) return;
    int idx = y * u.W + x;

    float px = ((float)x + 0.5f) / (float)u.W - 0.5f;
    float py = 0.5f - ((float)y + 0.5f) / (float)u.H;
    float3 orig = u.eye.xyz + u.right.xyz * (px * u.ortho_w) + u.up.xyz * (py * u.ortho_h);
    float3 fwd = u.fwd.xyz;

    float tmin = 0.0f, tmax = 0.0f;
    if (!ray_aabb(orig, fwd, u.vmin.xyz, u.vmax.xyz, &tmin, &tmax)) return;
    float t1 = min(tmax, in_depth[idx]);
    if (t1 <= tmin + 1e-4f) return;

    const float thick = max(u.thickness, 0.04f);
    const float rise = max(u.rise, 0.08f);
    const float sc = max(u.scale, 1.0f);
    const float inten = max(u.intensity, 0.1f);
    const float span_y = max(u.bmax.y - u.bmin.y, 0.5f);
    const float tau = 6.2831853f * u.phase;
    float pA = fmod(u.phase, 1.0f);
    if (pA < 0.0f) pA += 1.0f;
    float pB = fmod(pA + 0.5f, 1.0f);
    float wA = 1.0f - fabs(2.0f * pA - 1.0f);
    float wB = 1.0f - wA;
    const float scroll = 2.6f;
    const int N_SLICE = 28;

    float dt = (t1 - tmin) / (float)N_SLICE;
    uint h = (uint(x) * 73856093u) ^ (uint(y) * 19349663u);
    h ^= h >> 13;
    h *= 0x5bd1e995u;
    h ^= h >> 15;
    float jitter = ((float)(h & 1023u) / 1023.0f - 0.5f) * dt;

    float3 acc_c = float3(0.0f);
    float aa = 0.0f;
    int dummy = 0;

    for (int s = 0; s < N_SLICE; ++s) {
        float ts = tmin + ((float)s + 0.5f) * dt + jitter;
        if (ts < tmin || ts > t1) continue;
        float3 p = orig + fwd * ts;

        float y_base = vol_smoothstep(u.bmin.y + 0.05f, u.bmin.y + 0.24f, p.y);
        if (y_base < 0.01f) continue;

        float d0 = query_sdf(p, ops, u.n_ops, tree, u.has_tree, &dummy);
        if (d0 > thick * 2.1f + rise * 0.95f + 0.14f) continue;
        float sway_x = sin(p.y * 4.5f - tau) * 0.048f + cos(p.z * 3.8f - tau) * 0.022f;
        float sway_z = cos(p.y * 4.5f - tau) * 0.048f + sin(p.x * 3.8f - tau) * 0.022f;
        float d1 = query_sdf(float3(p.x - sway_x, p.y - rise * 0.44f, p.z - sway_z), ops, u.n_ops, tree, u.has_tree, &dummy);
        float d2 = query_sdf(float3(p.x - sway_x * 1.65f, p.y - rise * 0.90f, p.z - sway_z * 1.65f), ops, u.n_ops, tree, u.has_tree, &dummy);
        float d_plume = min(d0, min(d1 + thick * 0.28f, d2 + thick * 0.68f));
        if (d_plume > thick * 2.1f) continue;

        float3 qA = float3(p.x * sc, p.y * sc * 0.55f - pA * scroll, p.z * sc);
        float3 qB = float3(p.x * sc + 13.7f, p.y * sc * 0.55f - pB * scroll, p.z * sc + 7.3f);
        float turb = fbm3(qA, 3) * wA + fbm3(qB, 3) * wB;

        float h_norm = clamp((p.y - u.bmin.y) / span_y, 0.0f, 1.35f);
        float upper_boost = 0.68f + 0.55f * clamp(h_norm, 0.0f, 1.0f);
        float shell_r = thick * (0.85f + 0.45f * clamp(h_norm, 0.0f, 1.0f));
        float uu = d_plume / max(shell_r, 0.02f);
        float fire_field = (1.0f - uu) + turb * 0.92f;
        float dens = vol_smoothstep(0.12f, 0.78f, fire_field) * y_base * upper_boost;
        if (dens < 0.004f) continue;

        float step_a = clamp(dens * dt * 5.2f * inten, 0.0f, 0.88f);
        float heat = clamp((1.0f - uu * 0.85f) * 0.72f + turb * 0.48f + (1.0f - clamp(h_norm, 0.0f, 1.0f)) * 0.16f, 0.0f, 1.0f);
        float3 c;
        if (heat < 0.5f) {
            c = mix(u.outer_col.xyz, u.mid_col.xyz, heat * 2.0f);
        } else {
            c = mix(u.mid_col.xyz, u.inner_col.xyz, (heat - 0.5f) * 2.0f);
        }

        float tr = 1.0f - aa;
        acc_c += tr * c * step_a;
        aa += tr * step_a;
        if (aa > 0.97f) break;
    }

    if (aa > 0.01f) {
        float inv_a = 1.0f / max(aa, 0.08f);
        float3 fc = clamp(acc_c * inv_a * inten, float3(0.0f), float3(1.35f, 1.25f, 1.10f));
        fc = fc / (1.0f + 0.28f * max(fc - 0.88f, 0.0f));

        if (in_hit[idx] != 0) {
            float fa = clamp(aa * u.front_opacity, 0.0f, 0.62f);
            uchar4 base_u = io_raw_rgba[idx];
            float3 bc = float3(base_u.xyz) / 255.0f;
            float3 nc = clamp(bc * (1.0f - fa * 0.35f) + fc * fa, 0.0f, 1.0f);
            io_raw_rgba[idx] = uchar4(uchar3(nc * 255.0f), base_u.w);
            float4 em0 = io_em[idx];
            io_em[idx] = float4(clamp(em0.xyz + fc * (fa * 0.38f), 0.0f, 1.0f), 0.0f);
        } else {
            float fa = clamp(aa * 1.15f, 0.0f, 0.98f);
            uchar3 fcu = uchar3(clamp(fc * 255.0f, 0.0f, 255.0f));
            io_raw_rgba[idx] = uchar4(fcu.x, fcu.y, fcu.z, uchar(clamp(fa * 255.0f, 0.0f, 255.0f)));
            io_em[idx] = float4(clamp(fc * (fa * 0.65f), 0.0f, 1.0f), 0.0f);
        }
    }
}

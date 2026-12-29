#include "ff_parallel.h"
#include "ff_v3_kernel.h"
#include <math.h>
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef struct { float x, y, z; } vec3;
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
static inline float mixf(float a, float b, float t) { return a + (b - a) * t; }
static inline float smoothstepf(float e0, float e1, float x) {
    float t = clampf((x - e0) / maxf(e1 - e0, 1e-6f), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

static inline float hash2(float x, float y) {
    float h = sinf(x * 127.1f + y * 311.7f) * 43758.5453f;
    return h - floorf(h);
}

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
    float c000 = hash3_int(ix, iy, iz), c100 = hash3_int(ix+1, iy, iz);
    float c010 = hash3_int(ix, iy+1, iz), c110 = hash3_int(ix+1, iy+1, iz);
    float c001 = hash3_int(ix, iy, iz+1), c101 = hash3_int(ix+1, iy, iz+1);
    float c011 = hash3_int(ix, iy+1, iz+1), c111 = hash3_int(ix+1, iy+1, iz+1);
    float x00 = c000 + (c100 - c000)*ux, x10 = c010 + (c110 - c010)*ux;
    float x01 = c001 + (c101 - c001)*ux, x11 = c011 + (c111 - c011)*ux;
    return (x00 + (x10 - x00)*uy) + ((x01 + (x11 - x01)*uy) - (x00 + (x10 - x00)*uy))*uz;
}

static inline float fbm3(vec3 p, int oct) {
    float v = 0.0f, a = 0.5f, f = 1.0f;
    for (int i = 0; i < oct; ++i) { v += a * value_noise3(v_mul(p, f)); f *= 2.03f; a *= 0.5f; }
    return v;
}

// ============================================================================
// KERNEL A: 3D Painterly Gaussian Splatting + Real-Time Relighting
// ============================================================================
typedef struct {
    float pos[3];
    float norm[3];
    float rgb[3];
    float alpha;
    float radius_px;
    float spec_hint;
} FFGaussian;

typedef struct {
    const float* px;
    const float* py;
    const float* pz;
    const float* pr;
    const float* pg;
    const float* pb;
    const float* pa;
    const float* prad;
    int32_t n_gauss;
    int32_t W, H;
    int32_t y_start, y_end;
    uint8_t* out_rgba;
    float* out_depth;
} SplatJob;

static void* worker_splat(void* arg) {
    SplatJob* j = (SplatJob*)arg;
    int32_t W = j->W;
    int32_t rows = j->y_end - j->y_start;
    size_t sz = (size_t)W * (size_t)rows;
    float* zmin = (float*)malloc(sz * sizeof(float));
    float* r_acc = (float*)calloc(sz, sizeof(float));
    float* g_acc = (float*)calloc(sz, sizeof(float));
    float* b_acc = (float*)calloc(sz, sizeof(float));
    float* w_acc = (float*)calloc(sz, sizeof(float));
    float* a_max = (float*)calloc(sz, sizeof(float));
    for (size_t k = 0; k < sz; ++k) zmin[k] = 1e9f;

    // Pass 1: find front-surface Z-min per pixel in row slab
    for (int32_t i = 0; i < j->n_gauss; ++i) {
        float rad = j->prad[i];
        float cy = j->py[i];
        int32_t iy0 = (int32_t)floorf(cy - rad);
        int32_t iy1 = (int32_t)ceilf(cy + rad);
        if (iy1 < j->y_start || iy0 >= j->y_end) continue;
        float cx = j->px[i];
        int32_t ix0 = (int32_t)floorf(cx - rad);
        int32_t ix1 = (int32_t)ceilf(cx + rad);
        if (ix1 < 0 || ix0 >= W) continue;
        if (iy0 < j->y_start) iy0 = j->y_start;
        if (iy1 >= j->y_end) iy1 = j->y_end - 1;
        if (ix0 < 0) ix0 = 0;
        if (ix1 >= W) ix1 = W - 1;

        float z = j->pz[i];
        float a = j->pa[i];
        float inv_2sig2 = 1.0f / maxf(2.0f * (rad * 0.48f) * (rad * 0.48f), 0.25f);
        for (int32_t y = iy0; y <= iy1; ++y) {
            float dy = (float)y + 0.5f - cy;
            for (int32_t x = ix0; x <= ix1; ++x) {
                float dx = (float)x + 0.5f - cx;
                float gw = expf(-(dx*dx + dy*dy) * inv_2sig2) * a;
                if (gw > 0.14f) {
                    size_t pidx = (size_t)(y - j->y_start) * (size_t)W + (size_t)x;
                    if (z < zmin[pidx]) zmin[pidx] = z;
                }
            }
        }
    }

    // Pass 2: front-surface Gaussian weighted accumulation (eliminates back-wing bleed)
    for (int32_t i = 0; i < j->n_gauss; ++i) {
        float rad = j->prad[i];
        float cy = j->py[i];
        int32_t iy0 = (int32_t)floorf(cy - rad);
        int32_t iy1 = (int32_t)ceilf(cy + rad);
        if (iy1 < j->y_start || iy0 >= j->y_end) continue;
        float cx = j->px[i];
        int32_t ix0 = (int32_t)floorf(cx - rad);
        int32_t ix1 = (int32_t)ceilf(cx + rad);
        if (ix1 < 0 || ix0 >= W) continue;
        if (iy0 < j->y_start) iy0 = j->y_start;
        if (iy1 >= j->y_end) iy1 = j->y_end - 1;
        if (ix0 < 0) ix0 = 0;
        if (ix1 >= W) ix1 = W - 1;

        float z = j->pz[i];
        float a = j->pa[i];
        float cr = j->pr[i], cg = j->pg[i], cb = j->pb[i];
        float inv_2sig2 = 1.0f / maxf(2.0f * (rad * 0.52f) * (rad * 0.52f), 0.28f);

        for (int32_t y = iy0; y <= iy1; ++y) {
            float dy = (float)y + 0.5f - cy;
            for (int32_t x = ix0; x <= ix1; ++x) {
                float dx = (float)x + 0.5f - cx;
                float r2 = dx*dx + dy*dy;
                if (r2 > rad * rad) continue;
                size_t pidx = (size_t)(y - j->y_start) * (size_t)W + (size_t)x;
                float zm = zmin[pidx];
                if (zm < 1e8f && z > zm + 0.14f) continue;
                float gw = expf(-r2 * inv_2sig2);
                float w = gw * a;
                r_acc[pidx] += cr * w;
                g_acc[pidx] += cg * w;
                b_acc[pidx] += cb * w;
                w_acc[pidx] += w;
                if (gw * a > a_max[pidx]) a_max[pidx] = gw * a;
            }
        }
    }

    for (int32_t y = j->y_start; y < j->y_end; ++y) {
        for (int32_t x = 0; x < W; ++x) {
            size_t pidx = (size_t)(y - j->y_start) * (size_t)W + (size_t)x;
            size_t gidx = (size_t)y * (size_t)W + (size_t)x;
            float wa = w_acc[pidx];
            if (wa > 1e-4f) {
                float alpha = clampf(a_max[pidx] * 1.15f, 0.0f, 1.0f);
                j->out_rgba[gidx*4+0] = (uint8_t)clampf((r_acc[pidx] / wa) * 255.0f, 0.0f, 255.0f);
                j->out_rgba[gidx*4+1] = (uint8_t)clampf((g_acc[pidx] / wa) * 255.0f, 0.0f, 255.0f);
                j->out_rgba[gidx*4+2] = (uint8_t)clampf((b_acc[pidx] / wa) * 255.0f, 0.0f, 255.0f);
                j->out_rgba[gidx*4+3] = (uint8_t)clampf(alpha * 255.0f, 0.0f, 255.0f);
                j->out_depth[gidx] = zmin[pidx];
            } else {
                j->out_rgba[gidx*4+0] = 0;
                j->out_rgba[gidx*4+1] = 0;
                j->out_rgba[gidx*4+2] = 0;
                j->out_rgba[gidx*4+3] = 0;
                j->out_depth[gidx] = 1e9f;
            }
        }
    }

    free(zmin); free(r_acc); free(g_acc); free(b_acc); free(w_acc); free(a_max);
    return NULL;
}

// cam_params: [0]=target_y, [1]=ortho_h, [2]=W, [3]=H, [4]=yaw_rad, [5]=pitch_rad
// light_params: [0..2]=vfx_pos, [3]=vfx_intensity, [4]=sun_boost
void ff_splat_gaussians(
    const FFGaussian* gs, int32_t n_gauss,
    const float* cam_params, const float* light_params, int32_t n_threads,
    uint8_t* out_rgba, float* out_depth
) {
    float target_y = cam_params[0];
    float ortho_h = cam_params[1];
    int32_t W = (int32_t)cam_params[2];
    int32_t H = (int32_t)cam_params[3];
    float yaw = cam_params[4], pitch = cam_params[5];
    float px_per_m = (float)H / ortho_h;
    float ortho_w = ortho_h * ((float)W / (float)H);

    float cy = cosf(yaw), sy = sinf(yaw);
    float cp = cosf(pitch), sp = sinf(pitch);

    vec3 vfx_p = v3(light_params[0], light_params[1], light_params[2]);
    float vfx_int = light_params[3];
    float sun_boost = light_params[4];
    vec3 sun_dir = v_norm(v3(-0.35f, 0.85f, 0.42f));

    float* px = (float*)malloc((size_t)n_gauss * sizeof(float));
    float* py = (float*)malloc((size_t)n_gauss * sizeof(float));
    float* pz = (float*)malloc((size_t)n_gauss * sizeof(float));
    float* pr = (float*)malloc((size_t)n_gauss * sizeof(float));
    float* pg = (float*)malloc((size_t)n_gauss * sizeof(float));
    float* pb = (float*)malloc((size_t)n_gauss * sizeof(float));
    float* pa = (float*)malloc((size_t)n_gauss * sizeof(float));
    float* prad = (float*)malloc((size_t)n_gauss * sizeof(float));

    for (int32_t i = 0; i < n_gauss; ++i) {
        vec3 p = v3(gs[i].pos[0], gs[i].pos[1] - target_y, gs[i].pos[2]);
        // Rotate by yaw around Y, then pitch around X
        float rx = p.x * cy + p.z * sy;
        float rz = -p.x * sy + p.z * cy;
        float ry = p.y * cp - rz * sp;
        float rz2 = p.y * sp + rz * cp;

        px[i] = (rx / ortho_w + 0.5f) * (float)W;
        py[i] = (0.5f - ry / ortho_h) * (float)H;
        pz[i] = 10.0f - rz2; // smaller = closer to camera!

        vec3 n = v3(gs[i].norm[0], gs[i].norm[1], gs[i].norm[2]);
        vec3 n_rot = v_norm(v3(
            n.x * cy + n.z * sy,
            n.y * cp - (-n.x * sy + n.z * cy) * sp,
            n.y * sp + (-n.x * sy + n.z * cy) * cp
        ));

        // Dynamic 3D relighting: subtle sky/sun + golden VFX point light
        float ndotl = clampf(v_dot(n_rot, sun_dir), 0.0f, 1.0f);
        float rim = powf(1.0f - clampf(n_rot.z, 0.0f, 1.0f), 2.4f) * 0.25f * gs[i].spec_hint;
        float sun_mod = 0.94f + sun_boost * (0.14f * ndotl + rim);

        float vfx_add_r = 0.0f, vfx_add_g = 0.0f, vfx_add_b = 0.0f;
        if (vfx_int > 1e-3f) {
            vec3 to_l = v_sub(vfx_p, v3(gs[i].pos[0], gs[i].pos[1], gs[i].pos[2]));
            float dist = maxf(v_len(to_l), 0.15f);
            vec3 ldir = v_mul(to_l, 1.0f / dist);
            float att = vfx_int / (1.0f + dist * dist * 1.4f);
            float nl = clampf(v_dot(n, ldir) * 0.65f + 0.35f, 0.0f, 1.0f);
            float spec = powf(nl, 4.0f) * gs[i].spec_hint;
            float glow = att * (0.55f * nl + 0.45f * spec);
            vfx_add_r = glow * 1.15f;
            vfx_add_g = glow * 0.78f;
            vfx_add_b = glow * 0.22f;
        }

        pr[i] = clampf(gs[i].rgb[0] * sun_mod + vfx_add_r, 0.0f, 1.0f);
        pg[i] = clampf(gs[i].rgb[1] * sun_mod + vfx_add_g, 0.0f, 1.0f);
        pb[i] = clampf(gs[i].rgb[2] * sun_mod + vfx_add_b, 0.0f, 1.0f);
        pa[i] = gs[i].alpha;
        prad[i] = gs[i].radius_px * (px_per_m / 110.0f);
    }

    n_threads = ff_thread_budget(n_threads);
    pthread_t th[10];
    SplatJob jobs[10];
    int32_t rows = (H + n_threads - 1) / n_threads;
    int used = 0;
    for (int t = 0; t < n_threads; ++t) {
        int32_t ys = t * rows;
        if (ys >= H) break;
        int32_t ye = ys + rows;
        if (ye > H) ye = H;
        jobs[used] = (SplatJob){px, py, pz, pr, pg, pb, pa, prad, n_gauss, W, H, ys, ye, out_rgba, out_depth};
        if (pthread_create(&th[used], NULL, worker_splat, &jobs[used]) == 0) used++;
        else worker_splat(&jobs[used]);
    }
    for (int t = 0; t < used; ++t) pthread_join(th[t], NULL);

    free(px); free(py); free(pz); free(pr); free(pg); free(pb); free(pa); free(prad);
}

// ============================================================================
// KERNEL B: Depth-Occluded 4D Sacred VFX (Sanctum Shield & Golden Cleave)
// ============================================================================
typedef struct {
    const float* seraph_depth;
    float target_y, ortho_h;
    int32_t W, H, mode;
    float t_phase, head_ang, prog;
    uint8_t* out_rgba;
    int32_t y_start, y_end;
} HolyVfxJob;

static void* worker_holy_vfx(void* arg) {
    HolyVfxJob* j = (HolyVfxJob*)arg;
    float ortho_w = j->ortho_h * ((float)j->W / (float)j->H);
    const int N_SLICE = 42;
    const float tau = 6.2831853f * j->t_phase;

    for (int32_t y = j->y_start; y < j->y_end; ++y) {
        float wy = j->target_y + (0.5f - ((float)y + 0.5f) / (float)j->H) * j->ortho_h;
        for (int32_t x = 0; x < j->W; ++x) {
            int32_t idx = y * j->W + x;
            float wx = (((float)x + 0.5f) / (float)j->W - 0.5f) * ortho_w;
            float z_occ = j->seraph_depth[idx]; // 10.0 - world_z

            float ar=0, ag=0, ab=0, aa=0;
            float z_start = -1.25f, z_end = 1.25f;
            for (int s = 0; s < N_SLICE; ++s) {
                float frac = ((float)s + 0.5f) / (float)N_SLICE;
                float wz = mixf(z_end, z_start, frac); // front-to-back (+Z -> -Z)
                float cam_d = 10.0f - wz;
                if (cam_d > z_occ + 0.015f) break; // Occluded behind Seraph 3D Gaussian surface!

                vec3 p = v3(wx, wy, wz);
                float dens = 0.0f;
                float cr = 1.0f, cg = 0.85f, cb = 0.35f;

                if (j->mode == 0) {
                    // Sanctum Aegis Dome + Sacred Ground Ring
                    float d_dome = sqrtf(wx*wx*0.85f + (wy - 0.98f)*(wy - 0.98f)*0.68f + wz*wz*0.85f);
                    float shell = expf(-powf((d_dome - 1.02f) / 0.055f, 2.0f));
                    float hex = 0.55f + 0.45f * sinf(wy * 14.0f - tau * 2.0f) * cosf((wx + wz) * 14.0f + tau);
                    float r_xz = sqrtf(wx*wx + wz*wz);
                    float ring = expf(-powf((r_xz - 0.96f) / 0.055f, 2.0f)) * expf(-powf((wy - 0.08f) / 0.055f, 2.0f));
                    float ring2 = expf(-powf((r_xz - 0.68f) / 0.040f, 2.0f)) * expf(-powf((wy - 0.08f) / 0.045f, 2.0f));
                    float ticks = (cosf(atan2f(wz, wx) * 8.0f + tau) > 0.55f) ? ring2 : 0.0f;
                    dens = clampf(shell * hex * 0.22f + ring * 0.55f + ticks * 0.45f, 0.0f, 0.85f);
                    cr = 1.00f; cg = mixf(0.76f, 0.95f, ring); cb = mixf(0.24f, 0.58f, shell);
                } else {
                    // Golden Judgment Cleave sweeping across front/mid plane
                    vec3 piv = v3(0.0f, 0.95f, 0.10f);
                    vec3 q = v_sub(p, piv);
                    float ang = atan2f(-q.x, q.z);
                    float plane_y = q.y - (-0.28f * q.x + 0.02f);
                    float r_xz = sqrtf(q.x*q.x + q.z*q.z);
                    float arc_len = 1.85f;
                    float d_ang = fmodf(j->head_ang - ang + 3.1415926f + 6.2831853f, 6.2831853f) - 3.1415926f;
                    if (d_ang > -0.18f && d_ang < arc_len + 0.25f) {
                        float lead_e = maxf(0.0f, -d_ang) / 0.09f;
                        float tail_e = maxf(0.0f, d_ang - arc_len) / 0.18f;
                        float in_arc = expf(-lead_e*lead_e) * expf(-tail_e*tail_e);
                        float trail_u = clampf(d_ang / arc_len, 0.0f, 1.0f);
                        float r_mid = 1.08f - 0.14f * trail_u;
                        float r_th = 0.22f * (1.0f - 0.55f * trail_u);
                        float rad = expf(-powf((r_xz - r_mid) / maxf(r_th, 0.04f), 2.0f));
                        float fy = expf(-powf(plane_y / (0.08f + 0.07f * trail_u), 2.0f));
                        float turb = fbm3(v_add(v_mul(p, 4.2f), v3(0, j->prog * 3.0f, 0)), 2);
                        float erode = clampf(1.0f - trail_u * 0.60f + turb * 0.55f, 0.0f, 1.2f);
                        dens = clampf(in_arc * rad * fy * erode * 0.56f, 0.0f, 0.95f);
                        float heat = clampf((1.0f - trail_u * 0.85f) * (0.6f + 0.6f * rad), 0.0f, 1.0f);
                        cr = 1.00f;
                        cg = clampf(0.45f + 0.55f * heat, 0.0f, 1.0f);
                        cb = clampf(0.08f + 0.78f * powf(heat, 2.2f), 0.0f, 1.0f);
                    }
                }

                if (dens > 0.005f) {
                    float tr = 1.0f - aa;
                    ar += tr * cr * dens;
                    ag += tr * cg * dens;
                    ab += tr * cb * dens;
                    aa += tr * dens * 0.85f;
                }
            }

            float ac = clampf(aa, 0.0f, 0.94f);
            if (ac > 1e-4f) {
                float div = maxf(ac, 0.16f);
                j->out_rgba[idx*4+0] = (uint8_t)clampf((ar / div) * 255.0f, 0.0f, 255.0f);
                j->out_rgba[idx*4+1] = (uint8_t)clampf((ag / div) * 255.0f, 0.0f, 255.0f);
                j->out_rgba[idx*4+2] = (uint8_t)clampf((ab / div) * 255.0f, 0.0f, 255.0f);
                j->out_rgba[idx*4+3] = (uint8_t)clampf(ac * 255.0f, 0.0f, 255.0f);
            } else {
                j->out_rgba[idx*4+0] = 0; j->out_rgba[idx*4+1] = 0; j->out_rgba[idx*4+2] = 0; j->out_rgba[idx*4+3] = 0;
            }
        }
    }
    return NULL;
}

void ff_render_holy_vfx(
    const float* seraph_depth, float target_y, float ortho_h,
    int32_t W, int32_t H, int32_t mode, float t_phase, float head_ang, float prog,
    int32_t n_threads, uint8_t* out_rgba
) {
    n_threads = ff_thread_budget(n_threads);
    pthread_t th[10];
    HolyVfxJob jobs[10];
    int32_t rows = (H + n_threads - 1) / n_threads;
    int used = 0;
    for (int t = 0; t < n_threads; ++t) {
        int32_t ys = t * rows;
        if (ys >= H) break;
        int32_t ye = minf(ys + rows, H);
        jobs[used] = (HolyVfxJob){seraph_depth, target_y, ortho_h, W, H, mode, t_phase, head_ang, prog, out_rgba, ys, ye};
        if (pthread_create(&th[used], NULL, worker_holy_vfx, &jobs[used]) == 0) used++;
        else worker_holy_vfx(&jobs[used]);
    }
    for (int t = 0; t < used; ++t) pthread_join(th[t], NULL);
}

// ============================================================================
// KERNEL C: Soft-PBR Multi-Layer "Summit of Heaven" Sanctuary Compiler
// ============================================================================
enum {
    HMAT_MARBLE     = 1,
    HMAT_GOLD       = 2,
    HMAT_GOLD_INLAY = 3,
    HMAT_CLIFF      = 4,
    HMAT_BANNER     = 5,
    HMAT_OBELISK_EM = 6,
    HMAT_LANTERN    = 7,
    HMAT_CREST_BLUE = 8
};

// Exact 2D plaza contour SDF matching heaven-arena-v4 stepped/notched silhouette
static inline float sd_box2(float x, float z, float hx, float hz) {
    float dx = fabsf(x) - hx, dz = fabsf(z) - hz;
    return minf(maxf(dx, dz), 0.0f) + sqrtf(maxf(dx, 0.0f)*maxf(dx, 0.0f) + maxf(dz, 0.0f)*maxf(dz, 0.0f));
}

static inline float sd_plaza_2d(float x, float z, float hw, float hd) {
    float ax = fabsf(x);
    // True unit-gradient chamfer scale so perimeter walls & rails have uniform thickness everywhere
    float ch_scale = 1.0f / sqrtf(1.0f / (hw * hw) + 1.0f / (hd * hd));
    float d_box = sd_box2(ax, z, hw, hd);
    float d_chamfer = (ax / hw + fabsf(z) / hd - 1.56f) * ch_scale;
    float d_main = maxf(d_box, d_chamfer);

    // Front projecting overlook bay (+Z)
    float bhw = hw * 0.36f, bhd = hd * 0.34f;
    float b_scale = 1.0f / sqrtf(1.0f / (bhw * bhw) + 1.0f / (bhd * bhd));
    float d_bay = sd_box2(ax, z - hd * 0.98f, bhw, bhd);
    float d_bay_ch = (ax / bhw + fabsf(z - hd * 0.98f) / bhd - 1.58f) * b_scale;
    d_bay = maxf(d_bay, d_bay_ch);

    // Rear upper altar platform (-Z)
    float d_rear = sd_box2(ax, z + hd * 0.98f, hw * 0.44f, hd * 0.38f);
    return minf(d_main, minf(d_bay, d_rear));
}

// 3D primitives for sanctuary
static inline float sd_box3(vec3 p, vec3 c, vec3 b) {
    vec3 q = v3(fabsf(p.x - c.x) - b.x, fabsf(p.y - c.y) - b.y, fabsf(p.z - c.z) - b.z);
    return minf(maxf(q.x, maxf(q.y, q.z)), 0.0f) + v_len(v3(maxf(q.x, 0.0f), maxf(q.y, 0.0f), maxf(q.z, 0.0f)));
}

static inline float sd_cyl_y(vec3 p, vec3 base, float h, float r) {
    float dxz = sqrtf((p.x - base.x)*(p.x - base.x) + (p.z - base.z)*(p.z - base.z)) - r;
    float dy = fabsf(p.y - (base.y + h * 0.5f)) - h * 0.5f;
    return minf(maxf(dxz, dy), 0.0f) + sqrtf(maxf(dxz, 0.0f)*maxf(dxz, 0.0f) + maxf(dy, 0.0f)*maxf(dy, 0.0f));
}

static inline float sd_torus_xy(vec3 p, vec3 c, float maj, float minr) {
    vec3 q = v_sub(p, c);
    float dxy = sqrtf(q.x*q.x + q.y*q.y) - maj;
    return sqrtf(dxy*dxy + q.z*q.z) - minr;
}

typedef struct {
    float hw, hd;
    float obelisk_h, halo_r, gold_scale;
} HeavenCfg;

static float eval_heaven_sdf(vec3 p, const HeavenCfg* cfg, int32_t* out_mat, int32_t* out_layer) {
    float best_d = 1e5f;
    int32_t best_m = HMAT_MARBLE;
    int32_t best_l = 1;

    float d2 = sd_plaza_2d(p.x, p.z, cfg->hw, cfg->hd);

    // 1. Floating Marble Plaza Deck (y in [-0.45, 0.0])
    float d_deck = maxf(d2, maxf(-0.45f - p.y, p.y));
    if (d_deck < best_d) { best_d = d_deck; best_m = HMAT_MARBLE; best_l = 1; }

    // 2. Faceted Floating Slate Cliff Underside (y in [-5.8, -0.44])
    if (p.y < -0.2f && p.y > -6.2f) {
        float depth_below = maxf(0.0f, -0.44f - p.y);
        float shrink = depth_below * 0.68f + 0.08f * sinf(p.x * 0.9f) * cosf(p.z * 0.9f);
        // Faceted rock displacement
        vec3 fp = v3(floorf(p.x * 1.1f) * 0.9f, floorf(p.y * 1.1f) * 0.9f, floorf(p.z * 1.1f) * 0.9f);
        float rock = fbm3(v_mul(fp, 0.8f), 2) * 0.55f + value_noise3(v_mul(p, 1.3f)) * 0.22f;
        float d_cliff = maxf(d2 + shrink - rock, maxf(-5.8f - p.y, p.y + 0.43f));
        if (d_cliff < best_d) { best_d = d_cliff; best_m = HMAT_CLIFF; best_l = 1; }
    }

    // 3. Perimeter White-Marble Balustrades + Golden Top Rails + Corner Posts
    float ring_d = fabsf(d2 + 0.14f) - 0.13f;
    int in_rear_gap = (fabsf(p.x) < 3.65f && p.z < -cfg->hd * 0.55f);
    if (!in_rear_gap && fabsf(ring_d) < 1.2f && p.y > -0.1f && p.y < 1.35f) {
        float perim_u = atan2f(p.z, p.x) * 15.0f;
        float post_x = fabsf(fmodf(fabsf(perim_u), 2.4f) - 1.2f);
        float d_bal = maxf(ring_d, maxf(-p.y, p.y - 0.72f));
        int32_t lay = (p.z > 0.35f) ? 2 : 1; // Front-half balustrade is Foreground Occlusion Layer!
        if (d_bal < best_d) { best_d = d_bal; best_m = HMAT_MARBLE; best_l = lay; }

        // Gold handrail bar on top (y in [0.72, 0.84])
        float d_gold_rail = maxf(fabsf(d2 + 0.14f) - 0.15f, maxf(0.72f - p.y, p.y - 0.84f));
        if (d_gold_rail < best_d) { best_d = d_gold_rail; best_m = HMAT_GOLD; best_l = lay; }

        // Post finials & square stone pillars along perimeter
        if (post_x < 0.28f) {
            float d_post = maxf(fabsf(d2 + 0.14f) - 0.19f, maxf(-p.y, p.y - 0.88f));
            if (d_post < best_d) { best_d = d_post; best_m = HMAT_MARBLE; best_l = lay; }
            float d_cap = maxf(fabsf(d2 + 0.14f) - 0.21f, maxf(0.88f - p.y, p.y - 1.00f));
            if (d_cap < best_d) { best_d = d_cap; best_m = HMAT_GOLD; best_l = lay; }
        }
    }

    // 4. Four Pairs of Symmetric Triumphal Arches (mirror_x, evaluated with safe SDF guard!)
    float ax = fabsf(p.x);
    float d_arch_zone = sd_box3(v3(ax, p.y, p.z), v3(7.9f, 1.8f, -3.0f), v3(4.8f, 2.2f, 2.5f));
    if (d_arch_zone > 0.25f) {
        if (d_arch_zone < best_d) best_d = d_arch_zone;
    } else {
        const float arch_cx[4] = { 4.85f, 7.05f, 9.25f, 11.10f };
        const float arch_cz[4] = { -4.45f, -4.45f, -3.55f, -2.15f };
        const float arch_yaw[4] = { 0.0f, 0.0f, -0.35f, -0.75f };
        for (int a = 0; a < 4; ++a) {
            float dx = ax - arch_cx[a];
            float dz = p.z - arch_cz[a];
            float r_loc = sqrtf(dx*dx + dz*dz);
            if (r_loc > 1.75f) {
                float d_guard = r_loc - 1.45f;
                if (d_guard < best_d) best_d = d_guard;
                continue;
            }
            float ca = cosf(arch_yaw[a]), sa = sinf(arch_yaw[a]);
            float lx = dx * ca - dz * sa;
            float lz = dx * sa + dz * ca;
            vec3 lp = v3(lx, p.y, lz);

            // Two columns at lx = +-0.86
            float d_col = sd_cyl_y(v3(fabsf(lx), p.y, lz), v3(0.86f, 0.0f, 0.0f), 2.35f, 0.22f);
            float d_base = sd_box3(v3(fabsf(lx), p.y, lz), v3(0.86f, 0.12f, 0.0f), v3(0.30f, 0.12f, 0.30f));
            // Arch entablature + semicircular cutout
            float d_top = sd_box3(lp, v3(0.0f, 2.75f, 0.0f), v3(1.14f, 0.72f, 0.28f));
            float d_arch_hole = sqrtf(lx*lx + maxf(p.y - 2.30f, 0.0f)*maxf(p.y - 2.30f, 0.0f)) - 0.64f;
            float d_arch_cut = maxf(d_arch_hole, fabsf(lz) - 0.5f);
            float d_arch = minf(minf(d_col, d_base), maxf(d_top, -d_arch_cut));
            if (d_arch < best_d) { best_d = d_arch; best_m = HMAT_MARBLE; best_l = 1; }

            // Gold keystone + capital rings
            float d_key = sd_box3(lp, v3(0.0f, 3.22f, 0.0f), v3(0.22f, 0.26f, 0.32f));
            float d_cap = sd_box3(v3(fabsf(lx), p.y, lz), v3(0.86f, 2.32f, 0.0f), v3(0.28f, 0.08f, 0.28f));
            float d_g = minf(d_key, d_cap);
            if (d_g < best_d) { best_d = d_g; best_m = HMAT_GOLD; best_l = 1; }

            // Hanging celestial banner inside arch
            float d_ban = sd_box3(lp, v3(0.0f, 2.45f, 0.0f), v3(0.22f, 0.42f, 0.03f));
            if (d_ban < best_d) { best_d = d_ban; best_m = HMAT_BANNER; best_l = 1; }
        }
    }

    // 5. Central Grand Marble Staircase + Upper Dais + Orb Lanterns (safe SDF guard!)
    float d_stair_zone = sd_box3(v3(ax, p.y, p.z), v3(0.0f, 1.1f, -5.2f), v3(4.2f, 1.6f, 2.4f));
    if (d_stair_zone > 0.25f) {
        if (d_stair_zone < best_d) best_d = d_stair_zone;
    } else {
        for (int st = 0; st < 7; ++st) {
            float sz = -3.65f - st * 0.26f;
            float sh = (st + 1) * 0.16f;
            float d_st = sd_box3(p, v3(0.0f, sh * 0.5f, sz), v3(3.15f, sh * 0.5f, 0.16f));
            if (d_st < best_d) { best_d = d_st; best_m = HMAT_MARBLE; best_l = 1; }
        }
        float d_dais = sd_box3(p, v3(0.0f, 0.58f, -6.25f), v3(4.8f, 0.58f, 1.05f));
        if (d_dais < best_d) { best_d = d_dais; best_m = HMAT_MARBLE; best_l = 1; }
        float d_cheek = sd_box3(v3(ax, p.y, p.z), v3(3.38f, 0.55f, -4.55f), v3(0.24f, 0.55f, 1.15f));
        if (d_cheek < best_d) { best_d = d_cheek; best_m = HMAT_MARBLE; best_l = 1; }
        float d_orb = v_len(v_sub(v3(ax, p.y, p.z), v3(3.38f, 1.24f, -3.62f))) - 0.20f;
        if (d_orb < best_d) { best_d = d_orb; best_m = HMAT_LANTERN; best_l = 3; }
    }

    // 6. Central Sun Obelisk + Celestial Crest + Armillary Halo Ring (safe SDF guard!)
    float d_ob_zone = sd_box3(p, v3(0.0f, 3.4f, -6.45f), v3(2.2f, 2.8f, 1.5f));
    if (d_ob_zone > 0.25f) {
        if (d_ob_zone < best_d) best_d = d_ob_zone;
    } else {
        vec3 ob = v3(0.0f, 1.15f, -6.45f);
        vec3 q = v_sub(p, ob);
        float d_ped = sd_box3(q, v3(0.0f, 0.22f, 0.0f), v3(1.15f, 0.22f, 0.90f));
        float t_h = clampf((q.y - 0.44f) / cfg->obelisk_h, 0.0f, 1.0f);
        float w_ob = 0.74f * (1.0f - 0.52f * t_h);
        float d_ob = sd_box3(q, v3(0.0f, 0.44f + cfg->obelisk_h * 0.5f, 0.0f), v3(w_ob, cfg->obelisk_h * 0.5f, 0.42f * (1.0f - 0.4f * t_h)));
        float d_main_ob = minf(d_ped, d_ob);
        if (d_main_ob < best_d) { best_d = d_main_ob; best_m = HMAT_MARBLE; best_l = 1; }

        float d_crest = sd_box3(q, v3(0.0f, 1.35f, 0.36f), v3(0.32f, 0.44f, 0.08f));
        if (d_crest < best_d) { best_d = d_crest; best_m = HMAT_CREST_BLUE; best_l = 1; }

        vec3 hc = v3(0.0f, 1.15f + cfg->obelisk_h * 0.82f, -6.45f);
        float d_halo1 = sd_torus_xy(p, hc, cfg->halo_r, 0.075f);
        float d_halo2 = sd_torus_xy(p, hc, cfg->halo_r * 0.84f, 0.042f);
        float d_halo = minf(d_halo1, d_halo2);
        if (d_halo < best_d) { best_d = d_halo; best_m = HMAT_OBELISK_EM; best_l = 3; }
    }

    if (out_mat) *out_mat = best_m;
    if (out_layer) *out_layer = best_l;
    return best_d;
}

static inline vec3 heaven_normal(vec3 p, const HeavenCfg* cfg) {
    const float e = 0.012f;
    float d0 = eval_heaven_sdf(v_add(p, v3(e,-e,-e)), cfg, NULL, NULL);
    float d1 = eval_heaven_sdf(v_add(p, v3(-e,-e,e)), cfg, NULL, NULL);
    float d2 = eval_heaven_sdf(v_add(p, v3(-e,e,-e)), cfg, NULL, NULL);
    float d3 = eval_heaven_sdf(v_add(p, v3(e,e,e)), cfg, NULL, NULL);
    return v_norm(v3(d0 - d1 - d2 + d3, -d0 - d1 + d2 + d3, -d0 + d1 - d2 + d3));
}

static inline float heaven_ao(vec3 p, vec3 n, const HeavenCfg* cfg) {
    const float hs[5] = {0.10f, 0.28f, 0.60f, 1.10f, 1.85f};
    float ao = 0.0f, w = 0.42f;
    for (int i = 0; i < 5; ++i) {
        float d = eval_heaven_sdf(v_add(p, v_mul(n, hs[i])), cfg, NULL, NULL);
        ao += w * clampf(d / hs[i], 0.0f, 1.0f);
        w *= 0.65f;
    }
    return clampf(0.38f + 0.72f * ao, 0.34f, 1.0f);
}

static inline float heaven_soft_shadow(vec3 p, vec3 ldir, const HeavenCfg* cfg) {
    float res = 1.0f, t = 0.14f;
    for (int i = 0; i < 16; ++i) {
        float d = eval_heaven_sdf(v_add(p, v_mul(ldir, t)), cfg, NULL, NULL);
        if (d < 0.01f) return 0.44f;
        res = minf(res, 7.5f * d / t);
        t += clampf(d, 0.12f, 0.85f);
        if (t > 10.0f) break;
    }
    return clampf(0.44f + 0.56f * clampf(res, 0.0f, 1.0f), 0.44f, 1.0f);
}

// Infinite-resolution analytic golden star & marble tile inlay on plaza floor (y ≈ 0)
static inline float eval_star_inlay(float x, float z, float r_outer, float r_inner, float ring1, float ring2) {
    float r = sqrtf(x*x + z*z);
    float ang = atan2f(z, x);
    // 8-pointed compass star
    float a4 = fmodf(fabsf(ang), 0.78539816f); // pi/4
    float star_r = mixf(r_outer, r_inner, clampf(fabsf(a4 - 0.392699f) / 0.392699f, 0.0f, 1.0f));
    // Alternate primary 4 points longer
    float a2 = fmodf(fabsf(ang), 1.5707963f);
    float prim = 1.0f - smoothstepf(0.0f, 0.25f, fabsf(a2));
    star_r = mixf(star_r, r_outer * 1.18f, prim * (1.0f - smoothstepf(0.0f, 0.35f, a4)));
    float star_fill = 1.0f - smoothstepf(-0.04f, 0.04f, r - star_r);
    float rg1 = expf(-powf((r - ring1) / 0.065f, 2.0f));
    float rg2 = expf(-powf((r - ring2) / 0.055f, 2.0f));
    return clampf(maxf(star_fill, maxf(rg1, rg2)), 0.0f, 1.0f);
}

typedef struct {
    HeavenCfg cfg;
    vec3 eye, right, up, fwd;
    float ortho_w, ortho_h;
    int32_t W, H;
    uint8_t* full_rgba;
    uint8_t* clouds_rgb;
    uint8_t* base_rgba;
    uint8_t* fg_rail_rgba;
    uint8_t* glow_rgba;
    int32_t y_start, y_end;
} HeavenJob;

static void* worker_heaven(void* arg) {
    HeavenJob* j = (HeavenJob*)arg;
    const vec3 bmin = v3(-13.8f, -6.2f, -8.5f);
    const vec3 bmax = v3(13.8f, 6.2f, 8.5f);
    const vec3 ldir = v_norm(v3(-0.52f, 0.78f, 0.36f));
    const vec3 vdir = v_mul(j->fwd, -1.0f);
    const vec3 half_v = v_norm(v_add(ldir, vdir));

    for (int32_t y = j->y_start; y < j->y_end; ++y) {
        float py_norm = (float)y / (float)j->H;
        float py = 0.5f - ((float)y + 0.5f) / (float)j->H;
        for (int32_t x = 0; x < j->W; ++x) {
            int32_t idx = y * j->W + x;
            float px_norm = (float)x / (float)j->W;
            float px = ((float)x + 0.5f) / (float)j->W - 0.5f;

            uint8_t bgr=0, bgg=0, bgb=0;
            if (j->clouds_rgb || j->full_rgba) {
                // Sunlit celestial sky & billowy cumulus clouds background
                float sky_t = clampf(1.0f - py_norm * 1.1f, 0.0f, 1.0f);
                vec3 sky = v3(mixf(0.84f, 0.68f, sky_t), mixf(0.88f, 0.77f, sky_t), mixf(0.95f, 0.89f, sky_t));
                float c1 = fbm3(v3(px_norm * 3.8f + 1.2f, py_norm * 2.6f, 0.4f), 3);
                float c2 = fbm3(v3(px_norm * 7.5f - 0.5f, py_norm * 5.2f + 1.1f, 1.7f), 2);
                float cloud_m = smoothstepf(-0.08f, 0.42f, c1 + c2 * 0.45f + (py_norm - 0.45f) * 0.25f);
                vec3 cloud_col = v3(mixf(0.79f, 0.98f, cloud_m), mixf(0.84f, 0.97f, cloud_m), mixf(0.91f, 0.96f, cloud_m));
                vec3 bg = v3(mixf(sky.x, cloud_col.x, cloud_m * 0.82f), mixf(sky.y, cloud_col.y, cloud_m * 0.82f), mixf(sky.z, cloud_col.z, cloud_m * 0.82f));

                bgr = (uint8_t)clampf(bg.x * 255.0f, 0.0f, 255.0f);
                bgg = (uint8_t)clampf(bg.y * 255.0f, 0.0f, 255.0f);
                bgb = (uint8_t)clampf(bg.z * 255.0f, 0.0f, 255.0f);
                if (j->clouds_rgb) {
                    j->clouds_rgb[idx*3+0] = bgr;
                    j->clouds_rgb[idx*3+1] = bgg;
                    j->clouds_rgb[idx*3+2] = bgb;
                }
            }

            vec3 orig = v_add(j->eye, v_add(v_mul(j->right, px * j->ortho_w), v_mul(j->up, py * j->ortho_h)));
            // Slab intersection
            float tmin = 0.0f, tmax = 1e9f;
            float o[3] = {orig.x, orig.y, orig.z}, d[3] = {j->fwd.x, j->fwd.y, j->fwd.z};
            float mn[3] = {bmin.x, bmin.y, bmin.z}, mx[3] = {bmax.x, bmax.y, bmax.z};
            int valid = 1;
            for (int k = 0; k < 3; ++k) {
                if (fabsf(d[k]) < 1e-6f) { if (o[k] < mn[k] || o[k] > mx[k]) { valid = 0; break; } }
                else {
                    float inv = 1.0f / d[k];
                    float t0 = (mn[k] - o[k]) * inv, t1 = (mx[k] - o[k]) * inv;
                    if (t0 > t1) { float tmp = t0; t0 = t1; t1 = tmp; }
                    if (t0 > tmin) tmin = t0; if (t1 < tmax) tmax = t1;
                    if (tmax < tmin) { valid = 0; break; }
                }
            }

            int hit = 0;
            int32_t hit_m = 0, hit_l = 0;
            vec3 hit_p = orig;
            if (valid) {
                float t = maxf(tmin, 0.0f);
                for (int step = 0; step < 128; ++step) {
                    vec3 p = v_add(orig, v_mul(j->fwd, t));
                    int32_t m = 0, l = 0;
                    float sd = eval_heaven_sdf(p, &j->cfg, &m, &l);
                    if (sd <= 0.003f) {
                        hit = 1; hit_m = m; hit_l = l; hit_p = p; break;
                    }
                    t += maxf(sd * 0.90f, 0.003f);
                    if (t > tmax) break;
                }
            }

            if (j->base_rgba) j->base_rgba[idx*4+3] = 0;
            if (j->fg_rail_rgba) j->fg_rail_rgba[idx*4+3] = 0;
            if (j->glow_rgba) j->glow_rgba[idx*4+3] = 0;

            if (!hit) {
                if (j->full_rgba) {
                    uint8_t bg[] = {bgr,bgg,bgb,255};
                    memcpy(j->full_rgba+idx*4,bg,sizeof(bg));
                }
                continue;
            }

            vec3 n = heaven_normal(hit_p, &j->cfg);
            float ao = heaven_ao(hit_p, n, &j->cfg);
            float sh = heaven_soft_shadow(v_add(hit_p, v_mul(n, 0.035f)), ldir, &j->cfg);

            vec3 base = v3(0.92f, 0.92f, 0.94f);
            vec3 em = v3(0, 0, 0);
            float met = 0.05f, rgh = 0.55f;

            if (hit_m == HMAT_MARBLE) {
                // Multi-scale marble grain + crisp plaza tiles & golden star compass inlays on floor (y ≈ 0)
                float grain = value_noise3(v3(hit_p.x * 0.8f, hit_p.y * 0.8f, hit_p.z * 0.8f)) * 0.012f;
                base = v3(0.93f + grain, 0.93f + grain, 0.94f + grain);
                if (fabsf(hit_p.y) < 0.06f && n.y > 0.7f) {
                    // Marble tile grid
                    float tx = fabsf(fmodf(fabsf(hit_p.x) * 0.95f, 1.0f) - 0.5f);
                    float tz = fabsf(fmodf(fabsf(hit_p.z) * 0.95f, 1.0f) - 0.5f);
                    float tile_v = hash2(floorf(hit_p.x * 0.95f), floorf(hit_p.z * 0.95f)) * 0.025f;
                    base = v_sub(base, v3(tile_v, tile_v, tile_v * 0.8f));
                    if (tx > 0.478f || tz > 0.478f) base = v_mul(base, 0.94f);

                    // Golden star inlays (center + left/right + front/rear + sanctum beams)
                    float gs = j->cfg.gold_scale;
                    float g_center = eval_star_inlay(hit_p.x, hit_p.z, 2.55f * gs, 0.55f * gs, 2.25f * gs, 2.95f * gs);
                    float g_left = eval_star_inlay(hit_p.x + 8.8f, hit_p.z, 1.20f * gs, 0.25f * gs, 1.05f * gs, 1.38f * gs);
                    float g_right = eval_star_inlay(hit_p.x - 8.8f, hit_p.z, 1.20f * gs, 0.25f * gs, 1.05f * gs, 1.38f * gs);
                    float g_front = eval_star_inlay(hit_p.x, hit_p.z - 4.75f, 0.90f * gs, 0.20f * gs, 0.82f * gs, 1.05f * gs);
                    float g_back = eval_star_inlay(hit_p.x, hit_p.z + 2.85f, 0.88f * gs, 0.20f * gs, 0.82f * gs, 1.04f * gs);
                    float beam_h = (fabsf(hit_p.x) < 8.8f) ? expf(-powf((fabsf(hit_p.z) - 0.24f) / 0.045f, 2.0f)) : 0.0f;
                    float beam_v = (hit_p.z > -3.2f && hit_p.z < 4.7f) ? expf(-powf(hit_p.x / 0.075f, 2.0f)) : 0.0f;
                    float inlay = clampf(maxf(maxf(g_center, maxf(g_left, g_right)), maxf(maxf(g_front, g_back), maxf(beam_h, beam_v))), 0.0f, 1.0f);
                    if (inlay > 0.02f) {
                        base = v3(mixf(base.x, 0.78f, inlay), mixf(base.y, 0.69f, inlay), mixf(base.z, 0.52f, inlay));
                        met = mixf(met, 0.45f, inlay);
                    }
                }
            } else if (hit_m == HMAT_GOLD || hit_m == HMAT_OBELISK_EM) {
                base = v3(0.95f, 0.85f, 0.58f);
                met = 0.42f; rgh = 0.26f;
                em = v3(0.12f, 0.09f, 0.03f);
                if (hit_m == HMAT_OBELISK_EM) em = v3(0.45f, 0.36f, 0.16f);
            } else if (hit_m == HMAT_CLIFF) {
                float rock_g = value_noise3(v_mul(hit_p, 1.4f)) * 0.08f;
                base = v3(0.54f + rock_g, 0.62f + rock_g, 0.72f + rock_g);
                rgh = 0.85f;
            } else if (hit_m == HMAT_BANNER) {
                base = v3(0.72f, 0.82f, 0.92f);
            } else if (hit_m == HMAT_LANTERN) {
                base = v3(1.00f, 0.96f, 0.84f);
                em = v3(0.75f, 0.65f, 0.38f);
            } else if (hit_m == HMAT_CREST_BLUE) {
                base = v3(0.28f, 0.46f, 0.68f);
                met = 0.35f;
            }

            // Soft-PBR Lighting (NO cartoon black ink!)
            float ndotl = clampf(v_dot(n, ldir), 0.0f, 1.0f);
            float ndoth = clampf(v_dot(n, half_v), 0.0f, 1.0f);
            float sky_hemi = 0.72f + 0.28f * n.y;
            vec3 sun_col = v3(1.20f, 1.14f, 1.04f);
            vec3 sky_col = v3(0.66f, 0.74f, 0.86f);
            float spec = powf(ndoth, 12.0f + (1.0f - rgh) * 48.0f) * (0.15f + 0.65f * met) * sh;

            vec3 lit = v3(
                base.x * (sun_col.x * ndotl * sh + sky_col.x * sky_hemi * ao * 0.92f) + spec * 1.0f + em.x,
                base.y * (sun_col.y * ndotl * sh + sky_col.y * sky_hemi * ao * 0.94f) + spec * 0.95f + em.y,
                base.z * (sun_col.z * ndotl * sh + sky_col.z * sky_hemi * ao * 0.98f) + spec * 0.85f + em.z
            );
            // Smooth AgX-like filmic tone-map
            lit.x = lit.x / (0.85f + 0.65f * lit.x);
            lit.y = lit.y / (0.85f + 0.65f * lit.y);
            lit.z = lit.z / (0.85f + 0.65f * lit.z);

            uint8_t r8 = (uint8_t)clampf(lit.x * 255.0f, 0.0f, 255.0f);
            uint8_t g8 = (uint8_t)clampf(lit.y * 255.0f, 0.0f, 255.0f);
            uint8_t b8 = (uint8_t)clampf(lit.z * 255.0f, 0.0f, 255.0f);

            uint8_t color[] = {r8,g8,b8,255};
            if (j->full_rgba) memcpy(j->full_rgba+idx*4,color,sizeof(color));
            if (j->base_rgba) memcpy(j->base_rgba+idx*4,color,sizeof(color));
            if (j->fg_rail_rgba && hit_l==2) memcpy(j->fg_rail_rgba+idx*4,color,sizeof(color));
            if (j->glow_rgba && hit_l==3) memcpy(j->glow_rgba+idx*4,color,sizeof(color));
        }
    }
    return NULL;
}

// cfg_arr: [0]=hw, [1]=hd, [2]=obelisk_h, [3]=halo_r, [4]=gold_scale
void ff_render_heaven_sanctuary(
    const float* cfg_arr, const float* cam_params, int32_t n_threads,
    uint8_t* out_full_rgba, uint8_t* out_clouds_rgb, uint8_t* out_base_rgba,
    uint8_t* out_fg_rail_rgba, uint8_t* out_glow_rgba
) {
    HeavenCfg cfg = {cfg_arr[0], cfg_arr[1], cfg_arr[2], cfg_arr[3], cfg_arr[4]};
    int32_t W = (int32_t)cam_params[14], H = (int32_t)cam_params[15];
    n_threads = ff_thread_budget(n_threads);

    vec3 eye = v3(cam_params[0], cam_params[1], cam_params[2]);
    vec3 right = v3(cam_params[3], cam_params[4], cam_params[5]);
    vec3 up = v3(cam_params[6], cam_params[7], cam_params[8]);
    vec3 fwd = v3(cam_params[9], cam_params[10], cam_params[11]);

    pthread_t th[10];
    HeavenJob jobs[10];
    int32_t rows = (H + n_threads - 1) / n_threads;
    int used = 0;
    for (int t = 0; t < n_threads; ++t) {
        int32_t ys = t * rows;
        if (ys >= H) break;
        int32_t ye = minf(ys + rows, H);
        jobs[used] = (HeavenJob){
            cfg, eye, right, up, fwd, cam_params[12], cam_params[13], W, H,
            out_full_rgba, out_clouds_rgb, out_base_rgba, out_fg_rail_rgba, out_glow_rgba,
            ys, ye
        };
        if (pthread_create(&th[used], NULL, worker_heaven, &jobs[used]) == 0) used++;
        else worker_heaven(&jobs[used]);
    }
    for (int t = 0; t < used; ++t) pthread_join(th[t], NULL);
}

// Expose plaza 2D SDF evaluator for automatic Lua walkable boundary extraction
void ff_eval_plaza_2d(const float* xz_pts, int32_t n_pts, float hw, float hd, float* out_d) {
    for (int32_t i = 0; i < n_pts; ++i) {
        out_d[i] = sd_plaza_2d(xz_pts[i*2], xz_pts[i*2+1], hw, hd);
    }
}

#ifdef __cplusplus
}
#endif

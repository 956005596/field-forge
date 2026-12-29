#include "ff_platform.h"
#include "ff_solver.h"

#include "ff_compiler.h"
#include "ff_png.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static float rel_luminance(uint8_t r, uint8_t g, uint8_t b) {
    float c[3] = {(float)r / 255.0f, (float)g / 255.0f, (float)b / 255.0f};
    for (int i = 0; i < 3; ++i) {
        c[i] = (c[i] <= 0.03928f) ? (c[i] / 12.92f) : powf((c[i] + 0.055f) / 1.055f, 2.4f);
    }
    return 0.2126f * c[0] + 0.7152f * c[1] + 0.0722f * c[2];
}

static int cmp_float(const void* a, const void* b) {
    float fa = *(const float*)a, fb = *(const float*)b;
    return (fa > fb) - (fa < fb);
}

float ff_solve_ground_lock_part(const JVal* bp, const char* anim, float phase, const char* only_part_id, const FFMatTable* mats, const JVal* param_ov) {
    FFOpBuf ops;
    if (ff_compile_blueprint_ex(bp, anim, phase, 0.0f, only_part_id, mats, param_ov, &ops, NULL) != 0) {
        ff_opbuf_free(&ops); return 0.0f;
    }

    // Tall structures and large bases are not necessarily near the legacy feet probe.
    const FFBounds* b=&ops.bounds;
    int wide=ff_span(b)>3 || ff_span(b)<0.5f || b->lo[1] < -0.24f || b->lo[1]>0.34f ||
        b->lo[0]<-1.4f || b->hi[0]>1.4f || b->lo[2]<-1.4f || b->hi[2]>1.4f;
    // A rotated or smoothed object rarely touches its conservative lower bound.
    float lo[3]={-1.4f,-0.25f,-1.4f}, extent[3]={2.8f,0.60f,2.8f};
    if (wide) for (int axis=0;axis<3;++axis) {
        lo[axis]=b->lo[axis];
        extent[axis]=b->hi[axis]-lo[axis];
    }
    float unit=extent[1]/0.60f;
    float eps=wide ? 0.0002f*ff_span(b) : 0.0015f;
    const int nx = 29, ny = 61, nz = 29;
    int n_pts = nx * ny * nz;
    float* pts = (float*)malloc((size_t)n_pts * 3 * sizeof(float));
    float* d   = (float*)malloc((size_t)n_pts * sizeof(float));

    int k = 0;
    for (int ix = 0; ix < nx; ++ix) {
        float x = lo[0] + extent[0] * ((float)ix / (float)(nx - 1));
        for (int iy = 0; iy < ny; ++iy) {
            float y = lo[1] + extent[1] * ((float)iy / (float)(ny - 1));
            for (int iz = 0; iz < nz; ++iz) {
                float z = lo[2] + extent[2] * ((float)iz / (float)(nz - 1));
                pts[k*3+0] = x; pts[k*3+1] = y; pts[k*3+2] = z;
                k++;
            }
        }
    }
    ff_eval_batch(ops.data, ops.count, pts, n_pts, d, NULL, 10);

    float y_min = 1e9f;
    int found = 0;
    for (int i = 0; i < n_pts; ++i) {
        if (d[i] <= 0.004f*unit) {
            if (!found || pts[i*3+1] < y_min) { y_min = pts[i*3+1]; found = 1; }
        }
    }
    if (!found) {
        float fallback=wide ? -lo[1] : 0;
        free(pts); free(d); ff_opbuf_free(&ops);
        return fallback;
    }

    // Collect bottom candidate (x, z) points for 1D vertical refinement
    int bot_cap = 256, n_bot = 0;
    float* bot_xz = (float*)malloc((size_t)bot_cap * 2 * sizeof(float));
    for (int i = 0; i < n_pts; ++i) {
        if (d[i] <= 0.004f*unit && pts[i*3+1] <= y_min + 0.02f*unit) {
            if (n_bot >= bot_cap) {
                bot_cap *= 2;
                bot_xz = (float*)realloc(bot_xz, (size_t)bot_cap * 2 * sizeof(float));
            }
            bot_xz[n_bot*2+0] = pts[i*3+0];
            bot_xz[n_bot*2+1] = pts[i*3+2];
            n_bot++;
        }
    }
    free(pts); free(d);

    if (n_bot > 0) {
        const int nf = 31;
        int n_fine = n_bot * nf;
        float* fpts = (float*)malloc((size_t)n_fine * 3 * sizeof(float));
        float* fd   = (float*)malloc((size_t)n_fine * sizeof(float));
        int fk = 0;
        for (int b = 0; b < n_bot; ++b) {
            for (int f = 0; f < nf; ++f) {
                float fy = y_min + unit * (-0.015f + 0.030f * ((float)f / (float)(nf - 1)));
                fpts[fk*3+0] = bot_xz[b*2+0];
                fpts[fk*3+1] = fy;
                fpts[fk*3+2] = bot_xz[b*2+1];
                fk++;
            }
        }
        ff_eval_batch(ops.data, ops.count, fpts, n_fine, fd, NULL, 10);
        float fine_min = y_min;
        int fine_found = 0;
        for (int i = 0; i < n_fine; ++i) {
            if (fd[i] <= eps) {
                if (!fine_found || fpts[i*3+1] < fine_min) { fine_min = fpts[i*3+1]; fine_found = 1; }
            }
        }
        if (fine_found) y_min = fine_min;
        free(fpts); free(fd);
    }
    free(bot_xz);
    ff_opbuf_free(&ops);
    return roundf(-y_min * 10000.0f) / 10000.0f;
}

float ff_solve_ground_lock(const JVal* bp, const char* anim, float phase, const FFMatTable* mats, const JVal* param_ov) {
    return ff_solve_ground_lock_part(bp, anim, phase, NULL, mats, param_ov);
}

int ff_solve_auto_frame_part(const JVal* bp, const FFAnimSample* samples, int n_samples,
                             FFCam* views, int n_views, float y_shift, int auto_frame,
                             const char* only_part_id, const FFMatTable* mats, const JVal* param_ov,
                             float bmin[3], float bmax[3], float idle_min[3], float idle_max[3],
                             float ground_y[]) {
    // Sample each pose once, then project its occupied cells into all requested views.
    // The half-diagonal includes thin geometry between grid points.
    const int nx = 35, ny = 29, nz = 35;
    int n_pts = nx * ny * nz;
    float* pts = malloc((size_t)n_pts * 3 * sizeof(float));
    float* d = malloc((size_t)n_pts * sizeof(float));
    float depth=12, unit=0;
    float left = 1e9f, right = -1e9f, bottom = 1e9f, top = -1e9f;
    for (int j = 0; j < 3; ++j) {
        bmin[j] = 1e9f;
        bmax[j] = -1e9f;
    }
    for (int si = 0; si < n_samples; ++si) {
        FFOpBuf ops;
        if (ff_compile_blueprint_ex(bp, samples[si].anim, samples[si].phase, y_shift, only_part_id, mats, param_ov, &ops, NULL) != 0 || !ops.count) {
            fprintf(stderr,"ERROR: %s\n",ops.error);
            ff_opbuf_free(&ops);
            free(pts); free(d);
            return -1;
        }
        const FFBounds* box=&ops.bounds;
        float span=ff_span(box);
        int wide=box->lo[0]<-2.55f || box->hi[0]>2.55f || box->lo[2]<-2.55f ||
                 box->hi[2]>2.55f || box->lo[1]<-1.05f || box->hi[1]>3.15f || span<0.5f;
        float step=wide ? span/28 : 0.15f, radius=step*0.866026f;
        unit=fmaxf(unit,step/0.15f);
        float mid[3]={0,1.05f,0};
        for (int j=0; j<3; ++j) {
            if (wide) mid[j]=(box->lo[j]+box->hi[j])*0.5f;
            depth=fmaxf(depth,4*fmaxf(fabsf(box->lo[j]),fabsf(box->hi[j]))+1);
        }
        int k=0;
        for (int x=0;x<nx;++x) for (int y=0;y<ny;++y) for (int z=0;z<nz;++z) {
            pts[k++]=mid[0]+(x-nx/2)*step;
            pts[k++]=wide ? mid[1]+(y-ny/2)*step : (y-7)*step;
            pts[k++]=mid[2]+(z-nz/2)*step;
        }
        ff_eval_batch(ops.data, ops.count, pts, n_pts, d, NULL, 10);
        ff_opbuf_free(&ops);
        for (int i = 0; i < n_pts; ++i) {
            if (d[i] > radius) continue;
            const float* q = pts + 3*i;
            for (int j = 0; j < 3; ++j) {
                bmin[j] = fminf(bmin[j], q[j] - radius);
                bmax[j] = fmaxf(bmax[j], q[j] + radius);
            }
            for (int v = 0; v < n_views; ++v) {
                const float *r = views[v].right, *u = views[v].up;
                float x = q[0]*r[0] + q[1]*r[1] + q[2]*r[2];
                float y = q[0]*u[0] + q[1]*u[1] + q[2]*u[2];
                left = fminf(left, x); right = fmaxf(right, x);
                bottom = fminf(bottom, y); top = fmaxf(top, y);
            }
        }
        if (si == 0) {
            if (left > right) { free(pts); free(d); return -1; }
            memcpy(idle_min, bmin, 3*sizeof(float));
            memcpy(idle_max, bmax, 3*sizeof(float));
        }
    }
    free(pts); free(d);

    // Reserve headroom and lateral margin when a 3D volumetric aura is active
    FFVolumetricAura va;
    if (ff_parse_volumetric_aura(bp, &va) && va.enabled) {
        float pad_xz = va.thickness + 0.14f;
        float pad_up = va.rise + va.thickness * 0.85f;
        float ex_min[3] = {bmin[0] - pad_xz, bmin[1], bmin[2] - pad_xz};
        float ex_max[3] = {bmax[0] + pad_xz, bmax[1] + pad_up, bmax[2] + pad_xz};
        for (int v = 0; v < n_views; ++v) {
            const float *r = views[v].right, *u = views[v].up;
            for (int ix = 0; ix < 2; ++ix) {
                for (int iy = 0; iy < 2; ++iy) {
                    for (int iz = 0; iz < 2; ++iz) {
                        float cx = ix ? ex_max[0] : ex_min[0];
                        float cy = iy ? ex_max[1] : ex_min[1];
                        float cz = iz ? ex_max[2] : ex_min[2];
                        float x = cx*r[0] + cy*r[1] + cz*r[2];
                        float y = cx*u[0] + cy*u[1] + cz*u[2];
                        left = fminf(left, x); right = fmaxf(right, x);
                        bottom = fminf(bottom, y); top = fmaxf(top, y);
                    }
                }
            }
        }
    }

    // One square crop in camera space keeps the projected world origin fixed.
    float size = (fmaxf(right-left, top-bottom) + 0.10f*unit) / 0.92f;
    for (int v = 0; v < n_views; ++v) {
        FFCam* c = &views[v];
        if (auto_frame) {
            float target[3];
            for (int j = 0; j < 3; ++j)
                target[j] = c->right[j]*(left+right)*0.5f + c->up[j]*(bottom+top)*0.5f;
            ff_cam_init(c, c->azimuth_deg, c->elevation_deg, size, target, c->width, c->height, depth);
        }
        ground_y[v] = -1e9f;
    }

    // Dense ground-plane contact probe at sample 0
    const int gx_n = 45, gz_n = 45;
    const float gys[3] = {0.003f*unit, 0.015f*unit, 0.030f*unit};
    int wide_ground=idle_min[0]<-1.35f || idle_min[2]<-1.35f || idle_max[0]>1.35f || idle_max[2]>1.35f;
    float x0=wide_ground ? idle_min[0] : -1.35f, z0=wide_ground ? idle_min[2] : -1.35f;
    float dx=wide_ground ? idle_max[0]-x0 : 2.70f, dz=wide_ground ? idle_max[2]-z0 : 2.70f;
    int gn = gx_n * 3 * gz_n;
    float* gpts = (float*)malloc((size_t)gn * 3 * sizeof(float));
    float* gd   = (float*)malloc((size_t)gn * sizeof(float));
    int gk = 0;
    for (int ix = 0; ix < gx_n; ++ix) {
        float x = x0 + dx * ((float)ix / (float)(gx_n - 1));
        for (int iy = 0; iy < 3; ++iy) {
            for (int iz = 0; iz < gz_n; ++iz) {
                float z = z0 + dz * ((float)iz / (float)(gz_n - 1));
                gpts[gk*3+0] = x; gpts[gk*3+1] = gys[iy]; gpts[gk*3+2] = z;
                gk++;
            }
        }
    }
    FFOpBuf ops0;
    ff_compile_blueprint_ex(bp, samples[0].anim, samples[0].phase, y_shift, only_part_id, mats, param_ov, &ops0, NULL);
    ff_eval_batch(ops0.data, ops0.count, gpts, gn, gd, NULL, 10);
    ff_opbuf_free(&ops0);

    for (int v = 0; v < n_views; ++v) {
        for (int i = 0; i < gn; ++i) {
            if (gd[i] > 0.005f) continue;
            float xy[2];
            ff_cam_project(&views[v], &gpts[i*3], xy);
            ground_y[v] = fmaxf(ground_y[v], xy[1]);
        }
    }
    free(gpts); free(gd);
    return 0;
}

int ff_solve_auto_frame(const JVal* bp, const FFAnimSample* samples, int n_samples,
                        FFCam* views, int n_views, float y_shift, int auto_frame,
                        const FFMatTable* mats, const JVal* param_ov,
                        float bmin[3], float bmax[3], float idle_min[3], float idle_max[3],
                        float ground_y[]) {
    return ff_solve_auto_frame_part(bp, samples, n_samples, views, n_views, y_shift, auto_frame, NULL, mats, param_ov, bmin, bmax, idle_min, idle_max, ground_y);
}

void ff_solve_auto_contrast(const FFOp* ops, int n_ops, const FFCam* cam,
                            const float bmin[3], const float bmax[3],
                            const uint8_t arena_bg_rgb[3], float target_contrast,
                            float* out_cg, float* out_rg) {
    FFCam pcam;
    ff_cam_init(&pcam, cam->azimuth_deg, cam->elevation_deg, cam->ortho_height, cam->target, 64, 64, cam->distance);
    float cparams[16];
    ff_cam_to_params(&pcam, cparams);

    float bg_lum = rel_luminance(arena_bg_rgb[0], arena_bg_rgb[1], arena_bg_rgb[2]);
    float cg = 1.0f, rg = 1.0f;
    uint8_t* rgba = (uint8_t*)malloc(64 * 64 * 4);
    float* lums = (float*)malloc(64 * 64 * sizeof(float));

    for (int step = 0; step < 5; ++step) {
        ff_render_scene(ops, n_ops, cparams, bmin, bmax, 0, 1, cg, rg, 10, rgba, NULL, NULL);
        int nl = 0;
        for (int i = 0; i < 64 * 64; ++i) {
            if (rgba[i*4+3] > 180) {
                lums[nl++] = rel_luminance(rgba[i*4+0], rgba[i*4+1], rgba[i*4+2]);
            }
        }
        if (nl == 0) break;
        qsort(lums, (size_t)nl, sizeof(float), cmp_float);
        float p75 = lums[(int)(0.75f * (float)(nl - 1))];
        float hi = fmaxf(p75, bg_lum), lo = fminf(p75, bg_lum);
        float ratio = (hi + 0.05f) / (lo + 0.05f);
        if (ratio >= target_contrast) break;
        cg = fminf(1.55f, cg * 1.14f);
        rg = fminf(1.45f, rg * 1.10f);
    }

    free(rgba);
    free(lums);
    *out_cg = roundf(cg * 1000.0f) / 1000.0f;
    *out_rg = roundf(rg * 1000.0f) / 1000.0f;
}

void ff_evaluate_frames(const char* name, const uint8_t* const* frames_rgba, int n_frames,
                        int w, int h, int grounded, float ground_y, const uint8_t arena_bg_rgb[3],
                        float file_size_kb, FFCriticReport* rep) {
    memset(rep, 0, sizeof(*rep));
    snprintf(rep->asset, sizeof(rep->asset), "%s", name);
    snprintf(rep->resolution, sizeof(rep->resolution), "%dx%d", w, h);
    rep->file_size_kb = roundf(file_size_kb * 10.0f) / 10.0f;

    const uint8_t* f0 = frames_rgba[0];
    int lowest_y = -1;
    for (int y = h - 1; y >= 0; --y) {
        int solid = 0;
        for (int x = 0; x < w; ++x) {
            if (f0[((size_t)y * (size_t)w + (size_t)x) * 4 + 3] > 165) { solid = 1; break; }
        }
        if (solid) { lowest_y = y; break; }
    }
    float grounding_err = !grounded ? 0.0f :
        (lowest_y >= 0 && ground_y >= 0 ? fabsf((float)lowest_y - ground_y) : 999.0f);

    // 48x48 readability
    uint8_t* img48 = ff_resize_rgba_bilinear(f0, w, h, 48, 48);
    uint8_t mask48[48 * 48];
    int cnt48 = 0;
    for (int i = 0; i < 48 * 48; ++i) {
        mask48[i] = img48[i*4+3] > 128 ? 1 : 0;
        cnt48 += mask48[i];
    }
    free(img48);
    float fill_48 = (float)cnt48 / (48.0f * 48.0f);
    int edge48 = 0;
    for (int y = 0; y < 48; ++y) {
        for (int x = 0; x < 48; ++x) {
            if (!mask48[y * 48 + x]) continue;
            int up    = (y > 0)  ? mask48[(y - 1) * 48 + x] : 0;
            int dn    = (y < 47) ? mask48[(y + 1) * 48 + x] : 0;
            int lf    = (x > 0)  ? mask48[y * 48 + (x - 1)] : 0;
            int rt    = (x < 47) ? mask48[y * 48 + (x + 1)] : 0;
            if (!up || !dn || !lf || !rt) edge48++;
        }
    }
    int silhouette_ok = (fill_48 >= 0.08f && fill_48 <= 0.68f && edge48 >= 26);

    // Contrast p75
    float* lums = (float*)malloc((size_t)w * (size_t)h * sizeof(float));
    int nl = 0;
    for (int i = 0; i < w * h; ++i) {
        if (f0[i*4+3] > 180) {
            lums[nl++] = rel_luminance(f0[i*4+0], f0[i*4+1], f0[i*4+2]);
        }
    }
    float fg_p75 = 0.0f;
    if (nl > 0) {
        qsort(lums, (size_t)nl, sizeof(float), cmp_float);
        fg_p75 = lums[(int)(0.75f * (float)(nl - 1))];
    }
    free(lums);
    float bg_lum = rel_luminance(arena_bg_rgb[0], arena_bg_rgb[1], arena_bg_rgb[2]);
    float contrast_p75 = (fmaxf(fg_p75, bg_lum) + 0.05f) / (fminf(fg_p75, bg_lum) + 0.05f);

    // Horizontal centroid stability across idle frames
    float cx_vals[32];
    int ncx = 0;
    for (int fi = 0; fi < n_frames && fi < 32; ++fi) {
        const uint8_t* fr = frames_rgba[fi];
        double sx = 0.0;
        int cnt = 0;
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                if (fr[((size_t)y * (size_t)w + (size_t)x) * 4 + 3] > 160) {
                    sx += (double)x;
                    cnt++;
                }
            }
        }
        if (cnt > 0) cx_vals[ncx++] = (float)(sx / (double)cnt);
    }
    float jitter_px = 0.0f;
    if (ncx > 1) {
        float mean = 0.0f;
        for (int i = 0; i < ncx; ++i) mean += cx_vals[i];
        mean /= (float)ncx;
        float var = 0.0f;
        for (int i = 0; i < ncx; ++i) {
            float d = cx_vals[i] - mean;
            var += d * d;
        }
        jitter_px = sqrtf(var / (float)ncx);
    }

    int budget_ok = (file_size_kb <= 512.0f);
    int grounding_ok = (grounding_err <= 2.2f);
    int contrast_ok = (contrast_p75 >= 2.2f);
    int jitter_ok = (jitter_px <= 2.8f);
    int passed = grounding_ok && silhouette_ok && contrast_ok && jitter_ok && budget_ok;

    float score = 100.0f;
    score -= fminf(25.0f, grounding_err * 6.0f);
    score -= fmaxf(0.0f, (2.6f - contrast_p75) * 18.0f);
    score -= fminf(10.0f, jitter_px * 3.0f);
    if (!silhouette_ok) score -= 15.0f;
    score = fmaxf(0.0f, fminf(100.0f, score));

    rep->ground_err_px = roundf(grounding_err * 100.0f) / 100.0f;
    rep->fill_48px     = roundf(fill_48 * 1000.0f) / 1000.0f;
    rep->contrast_p75  = roundf(contrast_p75 * 100.0f) / 100.0f;
    rep->jitter_px     = roundf(jitter_px * 100.0f) / 100.0f;
    rep->quality_score = roundf(score * 10.0f) / 10.0f;
    snprintf(rep->verdict, sizeof(rep->verdict), "%s", passed ? "PASS" : "WARN");
}

typedef struct {
    int ix, iy, iz, cidx;
} VoxItem;

static int cmp_vox_iso(const void* a, const void* b) {
    const VoxItem* va = (const VoxItem*)a;
    const VoxItem* vb = (const VoxItem*)b;
    int da = va->ix + va->iz;
    int db = vb->ix + vb->iz;
    if (da != db) return (da > db) - (da < db);
    return (va->iy > vb->iy) - (va->iy < vb->iy);
}

int ff_export_voxel(const FFOp* ops, int n_ops, const float bmin[3], const float bmax[3],
                    const char* json_path, const char* preview_png_path, int* out_voxel_count) {
    const int rx = 20, ry = 22, rz = 20;
    const float voxel_size = 0.5f;
    int total = rx * ry * rz;
    uint8_t* occ = (uint8_t*)calloc((size_t)total, 1);
    int32_t* mat = (int32_t*)calloc((size_t)total, sizeof(int32_t));
    uint8_t* rgb = (uint8_t*)calloc((size_t)total * 3, 1);

    ff_sample_voxels(ops, n_ops, bmin, bmax, rx, ry, rz, occ, mat, rgb);

    // Extract surface shell + find min_iy
    VoxItem* vox = (VoxItem*)malloc((size_t)total * sizeof(VoxItem));
    int nv = 0;
    int min_iy = ry;

    char pal_hex[512][8];
    uint8_t pal_rgb[512][3];
    int npal = 0;

    for (int ix = 0; ix < rx; ++ix) {
        for (int iy = 0; iy < ry; ++iy) {
            for (int iz = 0; iz < rz; ++iz) {
                int idx = (ix * ry + iy) * rz + iz;
                if (!occ[idx]) continue;
                int interior = (ix > 0 && ix < rx - 1 && iy > 0 && iy < ry - 1 && iz > 0 && iz < rz - 1 &&
                                occ[((ix-1)*ry + iy)*rz + iz] && occ[((ix+1)*ry + iy)*rz + iz] &&
                                occ[(ix*ry + (iy-1))*rz + iz] && occ[(ix*ry + (iy+1))*rz + iz] &&
                                occ[(ix*ry + iy)*rz + (iz-1)] && occ[(ix*ry + iy)*rz + (iz+1)]);
                if (interior) continue;
                if (iy < min_iy) min_iy = iy;

                uint8_t qr = (uint8_t)((rgb[idx*3+0] / 16) * 16 + 8);
                uint8_t qg = (uint8_t)((rgb[idx*3+1] / 16) * 16 + 8);
                uint8_t qb = (uint8_t)((rgb[idx*3+2] / 16) * 16 + 8);
                char hx[8];
                snprintf(hx, sizeof(hx), "#%02X%02X%02X", qr, qg, qb);
                int cidx = -1;
                for (int p = 0; p < npal; ++p) {
                    if (strcmp(pal_hex[p], hx) == 0) { cidx = p; break; }
                }
                if (cidx < 0 && npal < 512) {
                    cidx = npal++;
                    strcpy(pal_hex[cidx], hx);
                    pal_rgb[cidx][0] = qr; pal_rgb[cidx][1] = qg; pal_rgb[cidx][2] = qb;
                } else if (cidx < 0) {
                    cidx = 0;
                }
                vox[nv++] = (VoxItem){ix, iy, iz, cidx};
            }
        }
    }
    free(occ); free(mat); free(rgb);

    if (nv > 0) {
        for (int i = 0; i < nv; ++i) vox[i].iy -= min_iy;
    }
    if (out_voxel_count) *out_voxel_count = nv;

    // Write voxel JSON
    if (json_path) {
        FILE* f = ff_open(json_path, "wb");
        if (!f) { perror(json_path); free(vox); return -1; }
        fprintf(f, "{\"version\":1,\"format\":\"field-forge-voxel-v1\",\"voxel_size\":%.1f,"
                   "\"grid_size\":[%d,%d,%d],\"palette\":[",
                voxel_size, rx, ry, rz);
        for (int p = 0; p < npal; ++p) {
            fprintf(f, "%s\"%s\"", p ? "," : "", pal_hex[p]);
        }
        fprintf(f, "],\"voxel_count\":%d,\"voxels\":[", nv);
        for (int i = 0; i < nv; ++i) {
            fprintf(f, "%s[%d,%d,%d,%d]", i ? "," : "", vox[i].ix, vox[i].iy, vox[i].iz, vox[i].cidx);
        }
        fprintf(f, "]}");
        int failed = ferror(f);
        if (fclose(f) != 0 || failed) { perror(json_path); free(vox); return -1; }
    }

    // Render 160x160 isometric shaded cube preview
    if (preview_png_path) {
        const int W = 160, H = 160;
        uint8_t* img = (uint8_t*)calloc((size_t)W * (size_t)H * 4, 1);
        if (nv > 0 && npal > 0) {
            qsort(vox, (size_t)nv, sizeof(VoxItem), cmp_vox_iso);
            float cx = (float)rx * 0.5f, cz = (float)rz * 0.5f;
            float span = fmaxf((float)(rx + rz), (float)ry * 1.45f);
            float tile_w = ((float)W * 0.80f) / fmaxf(span, 1.0f);
            float dx = tile_w * 0.866f, dy = tile_w * 0.46f, vh = tile_w * 0.92f;

            float y_min_p = 1e9f, y_max_p = -1e9f;
            for (int i = 0; i < nv; ++i) {
                float y0 = ((float)vox[i].ix + (float)vox[i].iz - cx - cz) * dy - (float)vox[i].iy * vh;
                if (y0 - vh < y_min_p) y_min_p = y0 - vh;
                if (y0 + 2.0f * dy > y_max_p) y_max_p = y0 + 2.0f * dy;
            }
            float origin_x = (float)W * 0.5f;
            float origin_y = (float)H * 0.52f - 0.5f * (y_min_p + y_max_p);
            const uint8_t edge[4] = {18, 15, 26, 255};

            for (int i = 0; i < nv; ++i) {
                uint8_t r = pal_rgb[vox[i].cidx][0];
                uint8_t g = pal_rgb[vox[i].cidx][1];
                uint8_t b = pal_rgb[vox[i].cidx][2];
                float px = origin_x + (((float)vox[i].ix - cx) - ((float)vox[i].iz - cz)) * dx;
                float py = origin_y + (((float)vox[i].ix - cx) + ((float)vox[i].iz - cz)) * dy - (float)vox[i].iy * vh;

                uint8_t top_c[4]   = {(uint8_t)fminf(255, r*1.18f), (uint8_t)fminf(255, g*1.18f), (uint8_t)fminf(255, b*1.18f), 255};
                uint8_t left_c[4]  = {(uint8_t)(r*0.82f), (uint8_t)(g*0.82f), (uint8_t)fminf(255, b*0.88f), 255};
                uint8_t right_c[4] = {(uint8_t)(r*0.56f), (uint8_t)(g*0.56f), (uint8_t)fminf(255, b*0.64f), 255};

                float tx[4] = {px, px + dx, px, px - dx};
                float ty[4] = {py - vh, py + dy - vh, py + 2.0f*dy - vh, py + dy - vh};
                ff_fill_convex_poly(img, W, H, tx, ty, 4, top_c, edge);

                float lx[4] = {px - dx, px, px, px - dx};
                float ly[4] = {py + dy - vh, py + 2.0f*dy - vh, py + 2.0f*dy, py + dy};
                ff_fill_convex_poly(img, W, H, lx, ly, 4, left_c, edge);

                float rrx[4] = {px, px + dx, px + dx, px};
                float rry[4] = {py + 2.0f*dy - vh, py + dy - vh, py + dy, py + 2.0f*dy};
                ff_fill_convex_poly(img, W, H, rrx, rry, 4, right_c, edge);
            }
        }
        int rc = ff_write_png_rgba(preview_png_path, img, W, H);
        free(img);
        if (rc != 0) { perror(preview_png_path); free(vox); return -1; }
    }

    free(vox);
    return 0;
}

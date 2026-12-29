#pragma once
#include "ff_accel.h"
#include "ff_types.h"

#ifdef __cplusplus
#define FF_LAYOUT_CHECK static_assert
#else
#define FF_LAYOUT_CHECK _Static_assert
#endif

typedef struct {
    float eye[4];
    float right[4];
    float up[4];
    float fwd[4];
    float bmin[4];
    float bmax[4];
    float ortho_w;
    float ortho_h;
    float contrast_gain;
    float rim_gain;
    float hit_flash;
    float dissolve;
    int32_t W;
    int32_t H;
    int32_t style;
    int32_t n_ops;
    int32_t has_tree;
    int32_t n_custom_mats;
    int32_t want_normal;
    int32_t want_albedo;
} FFUniforms;

typedef struct {
    float eye[4];
    float right[4];
    float up[4];
    float fwd[4];
    float bmin[4];
    float bmax[4];
    float vmin[4];
    float vmax[4];
    float inner_col[4];
    float mid_col[4];
    float outer_col[4];
    float ortho_w;
    float ortho_h;
    float thickness;
    float rise;
    float scale;
    float intensity;
    float front_opacity;
    float phase;
    int32_t W;
    int32_t H;
    int32_t n_ops;
    int32_t has_tree;
} FFVolUniforms;

FF_LAYOUT_CHECK(sizeof(FFOp) == 64, "FFOp size mismatch with Metal FFOpGPU");
FF_LAYOUT_CHECK(sizeof(FFDistanceNode) == 44, "FFDistanceNode size mismatch with Metal FFTreeNodeGPU");
FF_LAYOUT_CHECK(sizeof(FFCustomMat) == 72, "FFCustomMat size mismatch with Metal FFCustomMatGPU");
FF_LAYOUT_CHECK(sizeof(FFUniforms) == 152, "FFUniforms size mismatch with Metal FFUniforms");
FF_LAYOUT_CHECK(sizeof(FFVolUniforms) == 224, "FFVolUniforms size mismatch with Metal FFVolAuraUniforms");

#undef FF_LAYOUT_CHECK

static inline FFUniforms ff_uniforms(const FFGpuRenderDesc* desc) {
    FFUniforms u;
    memset(&u, 0, sizeof(u));
    memcpy(u.eye,desc->cam_params,3*sizeof(float));
    u.right[0] = desc->cam_params[3]; u.right[1] = desc->cam_params[4]; u.right[2] = desc->cam_params[5];
    u.up[0] = desc->cam_params[6];    u.up[1] = desc->cam_params[7];    u.up[2] = desc->cam_params[8];
    u.fwd[0] = desc->cam_params[9];   u.fwd[1] = desc->cam_params[10];  u.fwd[2] = desc->cam_params[11];
    u.ortho_w = desc->cam_params[12];
    u.ortho_h = desc->cam_params[13];
    u.bmin[0] = desc->bmin[0]; u.bmin[1] = desc->bmin[1]; u.bmin[2] = desc->bmin[2];
    u.bmax[0] = desc->bmax[0]; u.bmax[1] = desc->bmax[1]; u.bmax[2] = desc->bmax[2];
    u.contrast_gain = desc->contrast_gain;
    u.rim_gain = desc->rim_gain;
    u.hit_flash = desc->hit_flash;
    u.dissolve = desc->dissolve;
    u.W = desc->W;
    u.H = desc->H;
    u.style = desc->style;
    u.n_ops = desc->n_ops;
    u.has_tree = desc->tree && desc->n_tree_nodes > 0;
    u.n_custom_mats = desc->n_custom_mats;
    u.want_normal = desc->normal_hi ? 1 : 0;
    u.want_albedo = desc->albedo_hi ? 1 : 0;
    return u;
}

static inline FFVolUniforms ff_vol_uniforms(const FFGpuRenderDesc* desc, FFUniforms u) {
    FFVolUniforms vu;
    memset(&vu, 0, sizeof(vu));
    memcpy(vu.eye,   u.eye,   sizeof(vu.eye));
    memcpy(vu.right, u.right, sizeof(vu.right));
    memcpy(vu.up,    u.up,    sizeof(vu.up));
    memcpy(vu.fwd,   u.fwd,   sizeof(vu.fwd));
    memcpy(vu.bmin,  u.bmin,  sizeof(vu.bmin));
    memcpy(vu.bmax,  u.bmax,  sizeof(vu.bmax));
    float pad_xz = desc->vol_aura.thickness + 0.22f;
    float pad_up = desc->vol_aura.rise + desc->vol_aura.thickness + 0.16f;
    vu.vmin[0] = desc->bmin[0] - pad_xz;
    vu.vmin[1] = desc->bmin[1] - 0.01f;
    vu.vmin[2] = desc->bmin[2] - pad_xz;
    vu.vmax[0] = desc->bmax[0] + pad_xz;
    vu.vmax[1] = desc->bmax[1] + pad_up;
    vu.vmax[2] = desc->bmax[2] + pad_xz;
    vu.inner_col[0] = desc->vol_aura.inner[0]; vu.inner_col[1] = desc->vol_aura.inner[1]; vu.inner_col[2] = desc->vol_aura.inner[2];
    vu.mid_col[0]   = desc->vol_aura.mid[0];   vu.mid_col[1]   = desc->vol_aura.mid[1];   vu.mid_col[2]   = desc->vol_aura.mid[2];
    vu.outer_col[0] = desc->vol_aura.outer[0]; vu.outer_col[1] = desc->vol_aura.outer[1]; vu.outer_col[2] = desc->vol_aura.outer[2];
    vu.ortho_w = u.ortho_w;
    vu.ortho_h = u.ortho_h;
    vu.thickness = desc->vol_aura.thickness;
    vu.rise = desc->vol_aura.rise;
    vu.scale = desc->vol_aura.scale;
    vu.intensity = desc->vol_aura.intensity;
    vu.front_opacity = desc->vol_aura.front_opacity;
    vu.phase = desc->vol_aura.phase;
    vu.W = desc->W;
    vu.H = desc->H;
    vu.n_ops = desc->n_ops;
    vu.has_tree = desc->tree && desc->n_tree_nodes > 0;
    return vu;
}

static inline void ff_unpack_pixels(const FFGpuRenderDesc* desc, const uint8_t* g_rgba, const float* g_em, const float* g_norm) {
    size_t n_px = (size_t)desc->W * desc->H;
    uint8_t* dst_rgb = desc->raw_rgb;
    uint8_t* dst_a   = desc->raw_a;
    float*   dst_em  = desc->em_hi;
    for (size_t i = 0; i < n_px; ++i) {
        dst_rgb[i * 3 + 0] = g_rgba[i * 4 + 0];
        dst_rgb[i * 3 + 1] = g_rgba[i * 4 + 1];
        dst_rgb[i * 3 + 2] = g_rgba[i * 4 + 2];
        dst_a[i]           = g_rgba[i * 4 + 3];
        dst_em[i * 3 + 0]  = g_em[i * 4 + 0];
        dst_em[i * 3 + 1]  = g_em[i * 4 + 1];
        dst_em[i * 3 + 2]  = g_em[i * 4 + 2];
    }
    if (desc->normal_hi) {
        float* dst_n = desc->normal_hi;
        for (size_t i = 0; i < n_px; ++i) {
            dst_n[i * 3 + 0] = g_norm[i * 4 + 0];
            dst_n[i * 3 + 1] = g_norm[i * 4 + 1];
            dst_n[i * 3 + 2] = g_norm[i * 4 + 2];
        }
    }
}

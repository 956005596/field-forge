#ifndef FF_TYPES_H
#define FF_TYPES_H

#include <math.h>
#include <stdint.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

// Opcodes matching ff_kernel.c
enum {
    FF_OP_PUSH_MIRROR_X    = 1,
    FF_OP_PUSH_TRANSFORM   = 2,
    FF_OP_PUSH_EULER       = 3,
    FF_OP_PUSH_EAVE_LIFT   = 4,
    FF_OP_POP_P            = 5,
    FF_OP_PUSH_SCALE       = 6,

    FF_OP_SPHERE           = 10,
    FF_OP_ELLIPSOID        = 11,
    FF_OP_ROUND_BOX        = 12,
    FF_OP_CAPSULE          = 13,
    FF_OP_TAPERED_CAPSULE  = 14,
    FF_OP_CONE             = 15,
    FF_OP_OCTAHEDRON       = 16,
    FF_OP_TORUS            = 17,
    FF_OP_HEX_PRISM        = 18,
    FF_OP_BLADE            = 19,
    FF_OP_CAPE_SHEET       = 20,
    FF_OP_AXE_HEAD         = 21,
    FF_OP_ROOF             = 22,
    FF_OP_MEMBRANE_TRI     = 23,

    FF_OP_DISPLACE_FBM     = 30,
    FF_OP_SHELL            = 31,

    FF_OP_UNION            = 40,
    FF_OP_SMIN             = 41,
    FF_OP_SUB              = 42,
    FF_OP_SSUB             = 43,
    FF_OP_INTERSECT        = 44
};

// Material IDs matching ff_kernel.c & schema.py (1..27)
enum {
    FF_MAT_DARK_STEEL   = 1,
    FF_MAT_TRIM_GOLD    = 2,
    FF_MAT_CRIMSON_CAPE = 3,
    FF_MAT_LEATHER      = 4,
    FF_MAT_GLOW_EMBER   = 5,
    FF_MAT_OBSIDIAN     = 6,
    FF_MAT_CRYSTAL_CYAN = 7,
    FF_MAT_MAGMA_CRUST  = 8,
    FF_MAT_MAGMA_GLOW   = 9,
    FF_MAT_FROST_STONE  = 10,
    FF_MAT_FROST_ICE    = 11,
    FF_MAT_VOID_SHELL   = 12,
    FF_MAT_VOID_VIOLET  = 13,
    FF_MAT_JADE_STONE   = 14,
    FF_MAT_JADE_GLOW    = 15,
    FF_MAT_BLOOD_IRON   = 16,
    FF_MAT_BLOOD_GLOW   = 17,
    FF_MAT_STONE_WALL   = 18,
    FF_MAT_STONE_PLINTH = 19,
    FF_MAT_SLATE_ROOF   = 20,
    FF_MAT_HEARTH_GLOW  = 21,
    FF_MAT_ANVIL_IRON   = 22,
    FF_MAT_WOOD_CHAR    = 23,
    FF_MAT_ARCANE_GOLD  = 24,
    FF_MAT_IVORY_MARBLE = 25,
    FF_MAT_BONE         = 26,
    FF_MAT_SLIME_OOZE   = 27,
    FF_MAT_WARM_BRICK   = 28,
    FF_MAT_TILE_ROOF    = 29,
    FF_MAT_AWNING_BLUE  = 30,
    FF_MAT_AWNING_RED   = 31
};

typedef struct {
    int32_t opcode;
    int32_t mat_id;
    int32_t flags;
    int32_t reserved;
    float p[12];
} FFOp;

typedef struct {
    float base[3];
    float metallic;
    float roughness;
    float emissive[3];
    float rim[3];
    int32_t pattern;      // 0=none, 1=metal_edge, 2=fabric_wave, 3=crack_glow, 4=marble_vein, 5=stone_grain, 6=crystal_band, 7=slime_sheen
    float pattern_scale;  // default 4.5f
    float pattern_amp;    // default 1.0f
    float crack_col[3];
    float specular_gain;   // 0 disables the highlight; omitted in JSON defaults to 1
} FFCustomMat;

typedef struct {
    int32_t enabled;       // 0=off, 1=flame
    float thickness;       // radial shell thickness around SDF
    float rise;            // upward plume height above surfaces
    float scale;           // 3D turbulence frequency
    float intensity;       // density & emission multiplier
    float front_opacity;   // foreground opacity over solid body
    float phase;           // animation phase [0, 1)
    float inner[3];        // hot core RGB
    float mid[3];          // mid flame RGB
    float outer[3];        // outer wisp RGB
} FFVolumetricAura;

typedef struct {
    const FFOp* ops;
    int32_t n_ops;
    const void* tree;
    int32_t n_tree_nodes;
    const FFCustomMat* custom_mats;
    int32_t n_custom_mats;
    float cam_params[16];
    float bmin[3], bmax[3];
    int32_t W, H, style;
    float contrast_gain, rim_gain;
    float hit_flash, dissolve;
    FFVolumetricAura vol_aura;
    uint8_t* raw_rgb;     // W*H*3
    uint8_t* raw_a;       // W*H
    float* depth_hi;      // W*H
    int32_t* mat_hi;      // W*H
    uint8_t* hit_hi;      // W*H
    float* em_hi;         // W*H*3
    float* normal_hi;     // W*H*3 (NULL if unused)
    uint8_t* albedo_hi;   // W*H*4 (NULL if unused)
} FFGpuRenderDesc;

typedef int (*FFGpuRenderFn)(const FFGpuRenderDesc* desc);
void ff_register_gpu_renderer(FFGpuRenderFn fn);
void ff_set_gpu_enabled(int enabled);
int ff_gpu_is_active(void);

int ff_gpu_requested(void);
int ff_gpu_used(void);
#ifdef _WIN32
const char* ff_opencl_device(void);
#endif
#if defined(__APPLE__) || defined(_WIN32)
int ff_gpu_init(const char* exe_dir);
void ff_gpu_shutdown(void);
#else
static inline int ff_gpu_init(const char* exe_dir) { (void)exe_dir; return -1; }
static inline void ff_gpu_shutdown(void) {}
#endif

// External symbols from native_cli/ff_kernel.c
void ff_reset_custom_materials(void);
int32_t ff_register_custom_material(const FFCustomMat* m);
void ff_reset_custom_palette(void);
void ff_add_custom_palette_rgb(uint8_t r, uint8_t g, uint8_t b);
void ff_set_render_fx(float hit_flash, float dissolve);
void ff_set_volumetric_aura(const FFVolumetricAura* aura);

enum {
    FF_CH_NORMAL   = 1u << 0,
    FF_CH_DEPTH    = 1u << 1,
    FF_CH_MASK     = 1u << 2,
    FF_CH_ID       = 1u << 3,
    FF_CH_ALBEDO   = 1u << 4,
    FF_CH_EMISSIVE = 1u << 5,
    FF_CH_ALL      = 0x3Fu
};

int ff_parse_channels(const char* spec, uint32_t* out_mask);
void ff_eval_batch(const FFOp* ops, int32_t n_ops, const float* pts_xyz, int32_t n_pts,
                   float* out_d, int32_t* out_mat, int32_t n_threads);
void ff_render_scene(const FFOp* ops, int32_t n_ops, const float* cam_params,
                     const float* aabb_min, const float* aabb_max,
                     int32_t style, int32_t ssaa, float contrast_gain, float rim_gain,
                     int32_t n_threads, uint8_t* out_rgba, float* out_depth, int32_t* out_mat);
void ff_render_scene_ex(const FFOp* ops, int32_t n_ops, const float* cam_params,
                        const float* aabb_min, const float* aabb_max,
                        int32_t style, int32_t ssaa, float contrast_gain, float rim_gain,
                        int32_t n_threads, uint8_t* out_rgba, float* out_depth, int32_t* out_mat,
                        float* out_normal_xyz, uint8_t* out_albedo_rgba);
void ff_render_scene_ex_em(const FFOp* ops, int32_t n_ops, const float* cam_params,
                           const float* aabb_min, const float* aabb_max,
                           int32_t style, int32_t ssaa, float contrast_gain, float rim_gain,
                           int32_t n_threads, uint8_t* out_rgba, float* out_depth, int32_t* out_mat,
                           float* out_normal_xyz, uint8_t* out_albedo_rgba, float* out_emissive_rgb);
typedef struct FFFieldCache FFFieldCache;
typedef struct FFRenderScratch FFRenderScratch;

FFFieldCache* ff_field_cache_create(const FFOp* ops, int32_t n_ops,
                                    const float bmin[3], const float bmax[3],
                                    int enable_mem_volume, int n_threads);
void ff_field_cache_destroy(FFFieldCache* cache);

FFRenderScratch* ff_render_scratch_create(void);
void ff_render_scratch_destroy(FFRenderScratch* scratch);

void ff_render_scene_cached(
    const FFFieldCache* cache,
    FFRenderScratch* scratch,
    const float* cam_params, const float* aabb_min, const float* aabb_max,
    int32_t style, int32_t ssaa, float contrast_gain, float rim_gain,
    int32_t n_threads, uint8_t* out_rgba, float* out_depth, int32_t* out_mat,
    float* out_normal_xyz, uint8_t* out_albedo_rgba);
void ff_render_scene_cached_em(
    const FFFieldCache* cache,
    FFRenderScratch* scratch,
    const float* cam_params, const float* aabb_min, const float* aabb_max,
    int32_t style, int32_t ssaa, float contrast_gain, float rim_gain,
    int32_t n_threads, uint8_t* out_rgba, float* out_depth, int32_t* out_mat,
    float* out_normal_xyz, uint8_t* out_albedo_rgba, float* out_emissive_rgb);

void ff_compute_depth_range(const float* depth, int32_t n_px, float* io_near, float* io_far);
void ff_encode_normal_rgba(const float* normal_xyz, const uint8_t* rgba, int32_t n_px, uint8_t* out_rgba);
void ff_encode_depth_rgba(const float* depth, const uint8_t* rgba, int32_t n_px, float d_near, float d_far, uint8_t* out_rgba);
void ff_encode_mask_rgba(const uint8_t* rgba, int32_t n_px, uint8_t* out_rgba);
void ff_encode_id_rgba(const int32_t* mat_ids, const float* depth, int32_t n_px, uint8_t* out_rgba);
void ff_encode_emissive_rgba(const float* em_rgb, const uint8_t* rgba, int32_t n_px, uint8_t* out_rgba);
void ff_sample_voxels(const FFOp* ops, int32_t n_ops,
                      const float* aabb_min, const float* aabb_max,
                      int32_t rx, int32_t ry, int32_t rz,
                      uint8_t* out_occ, int32_t* out_mat, uint8_t* out_rgb);
void ff_render_arena(int32_t W, int32_t H, uint8_t* out_rgb);
void ff_render_pixel_tile(int32_t theme_id, int32_t W, int32_t H, uint8_t* out_rgb);
void ff_render_pixel_props(int32_t theme_id, int32_t cell, int32_t n_frames, uint8_t* out_rgba);
void ff_render_pixel_vfx_pack(int32_t cell_proj, uint8_t* out_proj_rgba, int32_t cell_pick, uint8_t* out_pick_rgba);
void ff_render_pixel_fx_sheet(int32_t kind, int32_t cell, int32_t n_frames, const float tint[3], uint8_t* out_rgba);

static inline int32_t ff_mat_id_from_name(const char* name) {
    if (!name) return FF_MAT_DARK_STEEL;
    struct { const char* k; int32_t id; } tbl[] = {
        {"dark_steel", FF_MAT_DARK_STEEL},
        {"trim_gold", FF_MAT_TRIM_GOLD},
        {"crimson_cape", FF_MAT_CRIMSON_CAPE},
        {"leather", FF_MAT_LEATHER},
        {"glow_ember", FF_MAT_GLOW_EMBER},
        {"obsidian", FF_MAT_OBSIDIAN},
        {"crystal_cyan", FF_MAT_CRYSTAL_CYAN},
        {"magma_crust", FF_MAT_MAGMA_CRUST},
        {"magma_glow", FF_MAT_MAGMA_GLOW},
        {"frost_stone", FF_MAT_FROST_STONE},
        {"frost_ice", FF_MAT_FROST_ICE},
        {"void_shell", FF_MAT_VOID_SHELL},
        {"void_violet", FF_MAT_VOID_VIOLET},
        {"jade_stone", FF_MAT_JADE_STONE},
        {"jade_glow", FF_MAT_JADE_GLOW},
        {"blood_iron", FF_MAT_BLOOD_IRON},
        {"blood_glow", FF_MAT_BLOOD_GLOW},
        {"stone_wall", FF_MAT_STONE_WALL},
        {"stone_plinth", FF_MAT_STONE_PLINTH},
        {"slate_roof", FF_MAT_SLATE_ROOF},
        {"hearth_glow", FF_MAT_HEARTH_GLOW},
        {"anvil_iron", FF_MAT_ANVIL_IRON},
        {"wood_char", FF_MAT_WOOD_CHAR},
        {"arcane_gold", FF_MAT_ARCANE_GOLD},
        {"ivory_marble", FF_MAT_IVORY_MARBLE},
        {"bone", FF_MAT_BONE},
        {"slime_ooze", FF_MAT_SLIME_OOZE},
        {"warm_brick", FF_MAT_WARM_BRICK},
        {"tile_roof", FF_MAT_TILE_ROOF},
        {"awning_blue", FF_MAT_AWNING_BLUE},
        {"awning_red", FF_MAT_AWNING_RED}
    };
    size_t n = sizeof(tbl) / sizeof(tbl[0]);
    for (size_t i = 0; i < n; ++i) {
        if (strcmp(name, tbl[i].k) == 0) return tbl[i].id;
    }
    return -1;
}

typedef struct {
    float azimuth_deg;
    float elevation_deg;
    float ortho_height;
    float ortho_width;
    float target[3];
    float eye[3];
    float forward[3];
    float right[3];
    float up[3];
    int width;
    int height;
    float distance;
} FFCam;

static inline void ff_cam_init(FFCam* c, float az_deg, float el_deg, float ortho_h,
                               const float target[3], int w, int h, float distance) {
    c->azimuth_deg = az_deg;
    c->elevation_deg = el_deg;
    c->ortho_height = ortho_h;
    c->width = w;
    c->height = h;
    c->distance = distance > 0.0f ? distance : 12.0f;
    c->ortho_width = ortho_h * ((float)w / (float)(h > 1 ? h : 1));
    c->target[0] = target[0];
    c->target[1] = target[1];
    c->target[2] = target[2];

    const float deg2rad = 3.14159265358979323846f / 180.0f;
    float az = az_deg * deg2rad;
    float el = el_deg * deg2rad;
    float off[3] = {
        cosf(el) * sinf(az),
        sinf(el),
        cosf(el) * cosf(az)
    };
    float onorm = sqrtf(off[0]*off[0] + off[1]*off[1] + off[2]*off[2]);
    if (onorm < 1e-6f) onorm = 1.0f;
    for (int i = 0; i < 3; ++i) {
        c->eye[i] = c->target[i] + off[i] * c->distance;
        c->forward[i] = -off[i] / onorm;
    }
    // cross(forward, [0, 1, 0]) = (-forward.z, 0, forward.x)
    float rx = -c->forward[2];
    float ry = 0.0f;
    float rz = c->forward[0];
    float rnorm = sqrtf(rx*rx + ry*ry + rz*rz);
    if (rnorm < 1e-6f) {
        c->right[0] = 1.0f; c->right[1] = 0.0f; c->right[2] = 0.0f;
    } else {
        c->right[0] = rx / rnorm; c->right[1] = ry / rnorm; c->right[2] = rz / rnorm;
    }
    // up = cross(right, forward)
    c->up[0] = c->right[1]*c->forward[2] - c->right[2]*c->forward[1];
    c->up[1] = c->right[2]*c->forward[0] - c->right[0]*c->forward[2];
    c->up[2] = c->right[0]*c->forward[1] - c->right[1]*c->forward[0];
}

static inline void ff_cam_to_params(const FFCam* c, float out16[16]) {
    out16[0] = c->eye[0]; out16[1] = c->eye[1]; out16[2] = c->eye[2];
    out16[3] = c->right[0]; out16[4] = c->right[1]; out16[5] = c->right[2];
    out16[6] = c->up[0]; out16[7] = c->up[1]; out16[8] = c->up[2];
    out16[9] = c->forward[0]; out16[10] = c->forward[1]; out16[11] = c->forward[2];
    out16[12] = c->ortho_width;
    out16[13] = c->ortho_height;
    out16[14] = (float)c->width;
    out16[15] = (float)c->height;
}

static inline void ff_cam_project(const FFCam* c, const float pt[3], float out_xy[2]) {
    float rx = (pt[0] - c->eye[0])*c->right[0] + (pt[1] - c->eye[1])*c->right[1] + (pt[2] - c->eye[2])*c->right[2];
    float ry = (pt[0] - c->eye[0])*c->up[0]    + (pt[1] - c->eye[1])*c->up[1]    + (pt[2] - c->eye[2])*c->up[2];
    float px = (rx / c->ortho_width + 0.5f) * (float)c->width;
    float py = (0.5f - ry / c->ortho_height) * (float)c->height;
    out_xy[0] = roundf(px * 100.0f) / 100.0f;
    out_xy[1] = roundf(py * 100.0f) / 100.0f;
}

static inline void ff_cam_project_box(const FFCam* c, const float bmin[3], const float bmax[3], float out_xywh[4]) {
    float x0 = 1e9f, x1 = -1e9f, y0 = 1e9f, y1 = -1e9f;
    for (int ix = 0; ix < 2; ++ix) {
        for (int iy = 0; iy < 2; ++iy) {
            for (int iz = 0; iz < 2; ++iz) {
                float corner[3] = {
                    ix ? bmax[0] : bmin[0],
                    iy ? bmax[1] : bmin[1],
                    iz ? bmax[2] : bmin[2]
                };
                float xy[2];
                ff_cam_project(c, corner, xy);
                if (xy[0] < x0) x0 = xy[0];
                if (xy[0] > x1) x1 = xy[0];
                if (xy[1] < y0) y0 = xy[1];
                if (xy[1] > y1) y1 = xy[1];
            }
        }
    }
    out_xywh[0] = roundf(x0 * 100.0f) / 100.0f;
    out_xywh[1] = roundf(y0 * 100.0f) / 100.0f;
    out_xywh[2] = roundf((x1 - x0) * 100.0f) / 100.0f;
    out_xywh[3] = roundf((y1 - y0) * 100.0f) / 100.0f;
}

#ifdef __cplusplus
}
#endif

#endif // FF_TYPES_H

#ifndef FF_VFX_H
#define FF_VFX_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#include "ff_json.h"

typedef enum {
    FF_VFX_STYLE_AUTO   = -1,
    FF_VFX_STYLE_SMOOTH = 0,
    FF_VFX_STYLE_PIXEL  = 1,
    FF_VFX_STYLE_CEL    = 2,
    FF_VFX_STYLE_SAKUGA = 3
} FFVfxStyle;

typedef enum {
    FF_VFX_BLEND_AUTO  = -1,
    FF_VFX_BLEND_ALPHA = 0,
    FF_VFX_BLEND_ADD   = 1
} FFVfxBlend;

typedef struct {
    int cell;                  // <= 0 uses blueprint default (64)
    int frames;                // <= 0 uses blueprint default
    int cols;                  // <= 0 uses blueprint default or frames
    int rows;                  // <= 0 uses blueprint default or 1
    int style;                 // FFVfxStyle (-1 = blueprint default)
    int outline;               // -1 = blueprint default (0), 0 = off, 1 = on
    int blend;                 // FFVfxBlend (-1 = blueprint default)
    int write_preview_html;    // 1 = write <name>_preview.html (and preview.html if single_preview=1)
    int single_preview;        // 1 = also write preview.html in out_dir
    const char* out_dir;
    const char* name_override;
    const char* color_override; // optional "#RRGGBB"
    const char* mask_path;      // optional PNG/PGM grayscale brushstroke mask
    uint32_t seed;              // 0 = default, >0 = randomized topology seed (e.g. lightning)
    float angle_deg;            // cast/impact angle offset in degrees
    int has_angle;              // 1 = apply angle_deg override
} FFVfxOptions;

// Returns 1 if the JSON blueprint is a VFX blueprint ("category": "vfx" or has "vfx_layers").
int ff_vfx_is_blueprint(const JVal* bp);

// Builds a JSON-driven multi-layer VFX blueprint. Returns 0 on success.
int ff_vfx_build_blueprint(const JVal* bp, const FFVfxOptions* opt);

// Builds a built-in VFX preset using the C++17 layered VFX engine.
// Supports: slash, flame, burn, vortex, poison, rune_ring, bolt, shockwave, nova, beam, hit_spark
int ff_vfx_build_preset(const char* kind, const FFVfxOptions* opt);

// Parses "WxH" (e.g. "6x3") into cols/rows. Returns 0 on success, -1 on error.
int ff_vfx_parse_grid(const char* grid_str, int* out_cols, int* out_rows);

#ifdef __cplusplus
}
#endif

#endif // FF_VFX_H

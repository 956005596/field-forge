#ifndef FF_SOLVER_H
#define FF_SOLVER_H

#include "ff_compiler.h"
#include "ff_json.h"
#include "ff_types.h"

typedef struct {
    const char* anim;
    float phase;
} FFAnimSample;

typedef struct {
    char asset[64];
    char resolution[24];
    float file_size_kb;
    float ground_err_px;
    float fill_48px;
    float contrast_p75;
    float jitter_px;
    float quality_score;
    char verdict[16]; // "PASS" or "WARN"
} FFCriticReport;

float ff_solve_ground_lock_part(const JVal* bp, const char* anim, float phase, const char* only_part_id, const FFMatTable* mats, const JVal* param_ov);
float ff_solve_ground_lock(const JVal* bp, const char* anim, float phase, const FFMatTable* mats, const JVal* param_ov);

int ff_solve_auto_frame_part(const JVal* bp, const FFAnimSample* samples, int n_samples,
                             FFCam* views, int n_views, float y_shift, int auto_frame,
                             const char* only_part_id, const FFMatTable* mats, const JVal* param_ov,
                             float bmin[3], float bmax[3], float idle_min[3], float idle_max[3],
                             float ground_y[]);
int ff_solve_auto_frame(const JVal* bp, const FFAnimSample* samples, int n_samples,
                        FFCam* views, int n_views, float y_shift, int auto_frame,
                        const FFMatTable* mats, const JVal* param_ov,
                        float bmin[3], float bmax[3], float idle_min[3], float idle_max[3],
                        float ground_y[]);

void ff_solve_auto_contrast(const FFOp* ops, int n_ops, const FFCam* cam,
                            const float bmin[3], const float bmax[3],
                            const uint8_t arena_bg_rgb[3], float target_contrast,
                            float* out_cg, float* out_rg);

void ff_evaluate_frames(const char* name, const uint8_t* const* frames_rgba, int n_frames,
                        int w, int h, int grounded, float ground_y, const uint8_t arena_bg_rgb[3],
                        float file_size_kb, FFCriticReport* out_rep);

int ff_export_voxel(const FFOp* ops, int n_ops, const float bmin[3], const float bmax[3],
                    const char* json_path, const char* preview_png_path, int* out_voxel_count);

#endif // FF_SOLVER_H

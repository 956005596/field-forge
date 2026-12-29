#ifndef FF_COMPILER_H
#define FF_COMPILER_H

#include "ff_json.h"
#include "ff_bounds.h"
#include "ff_rig.h"
#include "ff_types.h"

#define FF_MAX_CUSTOM_MATS 64

typedef struct {
    const char* id;
    FFBounds bounds;
    int start, count;
} FFPart;

typedef struct {
    FFOp* data;
    FFBounds bounds;
    FFPart* parts;
    int n_parts;
    const JVal* defs;
    char error[256];
    int depth, expanded, source_index;
    int count;
    int cap;
} FFOpBuf;

typedef struct {
    int count;
    struct {
        char name[48];
        int32_t id;
    } items[FF_MAX_CUSTOM_MATS];
} FFMatTable;

void ff_opbuf_free(FFOpBuf* buf);
int ff_parse_color_val(const JVal* v, float out_rgb[3]);
int ff_parse_volumetric_aura(const JVal* bp, FFVolumetricAura* out_aura);
void ff_load_blueprint_materials(const JVal* bp, const JVal* skin_override, FFMatTable* out_tbl);
int32_t ff_mat_table_find(const FFMatTable* tbl, const char* name);

int ff_compile_blueprint_ex(const JVal* bp, const char* anim, float phase,
                            float y_shift, const char* only_part_id,
                            const FFMatTable* mats, const JVal* param_override,
                            FFOpBuf* out_ops, FFPose* out_pose);

int ff_compile_blueprint(const JVal* bp, const char* anim, float phase,
                         float y_shift, const char* only_part_id,
                         FFOpBuf* out_ops, FFPose* out_pose);

#endif // FF_COMPILER_H

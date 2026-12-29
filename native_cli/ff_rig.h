#ifndef FF_RIG_H
#define FF_RIG_H

#include "ff_json.h"

#define FF_MAX_BONES   64
#define FF_MAX_JOINTS  96
#define FF_MAX_SCALARS 32

typedef struct {
    char name[32];
    float orig[3];
    float basis[9]; // 3x3 row-major [right, true_up, fwd]
} FFBone;

typedef struct {
    char name[32];
    float xyz[3];
} FFJoint;

typedef struct {
    char name[32];
    float val;
} FFScalar;

typedef struct {
    FFBone bones[FF_MAX_BONES];
    int n_bones;
    FFJoint joints[FF_MAX_JOINTS];
    int n_joints;
    FFScalar scalars[FF_MAX_SCALARS];
    int n_scalars;
    float cape_phase;
    int sword_active;
    float slash_progress;
    int has_hurtbox;
    float hurtbox[6]; // min_x, min_y, min_z, max_x, max_y, max_z
    int has_weapon_hb;
    float weapon_hb[6];
} FFPose;

void ff_compute_rig_pose(const JVal* bp, const char* anim, float phase, FFPose* out_pose);
const FFBone* ff_pose_find_bone(const FFPose* pose, const char* name);
const FFJoint* ff_pose_find_joint(const FFPose* pose, const char* name);
int ff_pose_find_scalar(const FFPose* pose, const char* name, float* out_val);

#endif // FF_RIG_H

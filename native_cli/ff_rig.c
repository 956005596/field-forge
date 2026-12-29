#include "ff_rig.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static void set_id3(float m[9]) {
    m[0]=1; m[1]=0; m[2]=0;
    m[3]=0; m[4]=1; m[5]=0;
    m[6]=0; m[7]=0; m[8]=1;
}

static void yaw_basis(float yaw, float m[9]) {
    float c = cosf(yaw), s = sinf(yaw);
    m[0]=c; m[1]=0; m[2]=-s;
    m[3]=0; m[4]=1; m[5]=0;
    m[6]=s; m[7]=0; m[8]=c;
}

static void rot_z(float a, float m[9]) {
    float c = cosf(a), s = sinf(a);
    m[0]=c; m[1]=-s; m[2]=0;
    m[3]=s; m[4]=c;  m[5]=0;
    m[6]=0; m[7]=0;  m[8]=1;
}

static void rot_x(float a, float m[9]) {
    float c = cosf(a), s = sinf(a);
    m[0]=1; m[1]=0; m[2]=0;
    m[3]=0; m[4]=c; m[5]=-s;
    m[6]=0; m[7]=s; m[8]=c;
}

static void mul3(const float a[9], const float b[9], float out[9]) {
    float t[9];
    for (int i = 0; i < 3; ++i) {
        for (int j = 0; j < 3; ++j) {
            t[i*3+j] = a[i*3+0]*b[0*3+j] + a[i*3+1]*b[1*3+j] + a[i*3+2]*b[2*3+j];
        }
    }
    memcpy(out, t, sizeof(t));
}

static void basis_from_dir(const float dir_in[3], float m[9]) {
    float fwd[3] = {dir_in[0], dir_in[1], dir_in[2]};
    float fl = sqrtf(fwd[0]*fwd[0] + fwd[1]*fwd[1] + fwd[2]*fwd[2]);
    if (fl < 1e-6f) {
        fwd[0]=0; fwd[1]=1; fwd[2]=0;
    } else {
        fwd[0]/=fl; fwd[1]/=fl; fwd[2]/=fl;
    }
    float up[3] = {0, 1, 0};
    float dot = fwd[0]*up[0] + fwd[1]*up[1] + fwd[2]*up[2];
    if (fabsf(dot) > 0.98f) {
        up[0]=0; up[1]=0; up[2]=1;
    }
    // right = cross(up, fwd)
    float right[3] = {
        up[1]*fwd[2] - up[2]*fwd[1],
        up[2]*fwd[0] - up[0]*fwd[2],
        up[0]*fwd[1] - up[1]*fwd[0]
    };
    float rl = sqrtf(right[0]*right[0] + right[1]*right[1] + right[2]*right[2]);
    if (rl < 1e-6f) {
        right[0]=1; right[1]=0; right[2]=0;
    } else {
        right[0]/=rl; right[1]/=rl; right[2]/=rl;
    }
    // true_up = cross(fwd, right)
    float tup[3] = {
        fwd[1]*right[2] - fwd[2]*right[1],
        fwd[2]*right[0] - fwd[0]*right[2],
        fwd[0]*right[1] - fwd[1]*right[0]
    };
    m[0]=right[0]; m[1]=right[1]; m[2]=right[2];
    m[3]=tup[0];   m[4]=tup[1];   m[5]=tup[2];
    m[6]=fwd[0];   m[7]=fwd[1];   m[8]=fwd[2];
}

static void add_bone(FFPose* p, const char* name, const float orig[3], const float basis[9]) {
    if (p->n_bones >= FF_MAX_BONES) return;
    FFBone* b = &p->bones[p->n_bones++];
    snprintf(b->name, sizeof(b->name), "%s", name);
    memcpy(b->orig, orig, 12);
    memcpy(b->basis, basis, 36);
}

static void add_joint(FFPose* p, const char* name, float x, float y, float z) {
    if (p->n_joints >= FF_MAX_JOINTS) return;
    FFJoint* j = &p->joints[p->n_joints++];
    snprintf(j->name, sizeof(j->name), "%s", name);
    j->xyz[0] = x; j->xyz[1] = y; j->xyz[2] = z;
}

static void add_joint_v(FFPose* p, const char* name, const float v[3]) {
    add_joint(p, name, v[0], v[1], v[2]);
}

static void add_scalar(FFPose* p, const char* name, float val) {
    if (p->n_scalars >= FF_MAX_SCALARS) return;
    FFScalar* s = &p->scalars[p->n_scalars++];
    snprintf(s->name, sizeof(s->name), "%s", name);
    s->val = val;
}

static void set_box(float dst[6], float x0, float y0, float z0, float x1, float y1, float z1) {
    dst[0]=x0; dst[1]=y0; dst[2]=z0;
    dst[3]=x1; dst[4]=y1; dst[5]=z1;
}

static float eval_wave_fn(const char* wave, float ang) {
    if (!wave || strcmp(wave, "sin") == 0) return sinf(ang);
    if (strcmp(wave, "cos") == 0) return cosf(ang);
    if (strcmp(wave, "abs_sin") == 0) return fabsf(sinf(ang));
    if (strcmp(wave, "abs_cos") == 0) return fabsf(cosf(ang));
    if (strcmp(wave, "pos_sin") == 0) return fmaxf(0.0f, sinf(ang));
    if (strcmp(wave, "neg_sin") == 0) return fmaxf(0.0f, -sinf(ang));
    if (strcmp(wave, "pos_cos") == 0) return fmaxf(0.0f, cosf(ang));
    if (strcmp(wave, "neg_cos") == 0) return fmaxf(0.0f, -cosf(ang));
    return 0.0f;
}

static void set_box_in_bone(float dst[6], const FFBone* bone, float x0, float y0, float z0, float x1, float y1, float z1) {
    if (!bone) { set_box(dst, x0, y0, z0, x1, y1, z1); return; }
    float mn[3] = {1e9f, 1e9f, 1e9f}, mx[3] = {-1e9f, -1e9f, -1e9f};
    for (int ix = 0; ix < 2; ++ix) {
        for (int iy = 0; iy < 2; ++iy) {
            for (int iz = 0; iz < 2; ++iz) {
                float lc[3] = { ix ? x1 : x0, iy ? y1 : y0, iz ? z1 : z0 };
                for (int r = 0; r < 3; ++r) {
                    float w = bone->orig[r]
                        + bone->basis[0*3+r] * lc[0]
                        + bone->basis[1*3+r] * lc[1]
                        + bone->basis[2*3+r] * lc[2];
                    if (w < mn[r]) mn[r] = w;
                    if (w > mx[r]) mx[r] = w;
                }
            }
        }
    }
    set_box(dst, mn[0], mn[1], mn[2], mx[0], mx[1], mx[2]);
}

static void ff_vec3_sub(const float a[3], const float b[3], float out[3]) {
    out[0] = a[0] - b[0]; out[1] = a[1] - b[1]; out[2] = a[2] - b[2];
}
static float ff_vec3_dot(const float a[3], const float b[3]) {
    return a[0]*b[0] + a[1]*b[1] + a[2]*b[2];
}
static void ff_vec3_cross(const float a[3], const float b[3], float out[3]) {
    out[0] = a[1]*b[2] - a[2]*b[1];
    out[1] = a[2]*b[0] - a[0]*b[2];
    out[2] = a[0]*b[1] - a[1]*b[0];
}
static float ff_vec3_len(const float a[3]) {
    return sqrtf(a[0]*a[0] + a[1]*a[1] + a[2]*a[2]);
}
static int ff_vec3_norm(const float a[3], float out[3]) {
    float l = ff_vec3_len(a);
    if (l < 1e-6f) { out[0]=0; out[1]=0; out[2]=0; return 0; }
    out[0] = a[0]/l; out[1] = a[1]/l; out[2] = a[2]/l;
    return 1;
}
static void ff_basis_apply_vec(const float basis[9], const float lc[3], const float orig[3], float out[3]) {
    for (int r = 0; r < 3; ++r) {
        out[r] = orig[r] + basis[0*3+r]*lc[0] + basis[1*3+r]*lc[1] + basis[2*3+r]*lc[2];
    }
}
static void ff_rotate_vec_from_to(const float x[3], const float a[3], const float b[3], float out[3]) {
    float c = ff_vec3_dot(a, b);
    if (c > 0.99999f) { memcpy(out, x, 12); return; }
    if (c < -0.99999f) {
        float tmp[3] = { fabsf(a[0]) < 0.9f ? 1.0f : 0.0f, fabsf(a[0]) < 0.9f ? 0.0f : 1.0f, 0.0f };
        float ax[3];
        ff_vec3_cross(a, tmp, ax);
        ff_vec3_norm(ax, ax);
        float d = 2.0f * ff_vec3_dot(ax, x);
        out[0] = d*ax[0] - x[0]; out[1] = d*ax[1] - x[1]; out[2] = d*ax[2] - x[2];
        return;
    }
    float v[3], vx[3], vvx[3];
    ff_vec3_cross(a, b, v);
    ff_vec3_cross(v, x, vx);
    ff_vec3_cross(v, vx, vvx);
    float inv = 1.0f / (1.0f + c);
    out[0] = x[0] + vx[0] + vvx[0]*inv;
    out[1] = x[1] + vx[1] + vvx[1]*inv;
    out[2] = x[2] + vx[2] + vvx[2]*inv;
}
static void ff_rotate_basis_from_to(const float basis[9], const float from_v[3], const float to_v[3], float out[9]) {
    float a[3], b[3];
    if (!ff_vec3_norm(from_v, a) || !ff_vec3_norm(to_v, b)) {
        memcpy(out, basis, 36);
        return;
    }
    for (int row = 0; row < 3; ++row) {
        ff_rotate_vec_from_to(&basis[row*3], a, b, &out[row*3]);
    }
}
static void ff_solve_2bone_ik(const float A[3], const float T[3], float L1, float L2, const float pole_in[3], float out_M[3]) {
    float D[3];
    ff_vec3_sub(T, A, D);
    float d = ff_vec3_len(D);
    float dir[3];
    if (d < 1e-5f) { dir[0]=0; dir[1]=-1; dir[2]=0; d = 1e-5f; }
    else { dir[0]=D[0]/d; dir[1]=D[1]/d; dir[2]=D[2]/d; }
    float d_min = fabsf(L1 - L2) + 0.005f;
    float d_max = (L1 + L2) - 0.005f;
    if (d < d_min) d = d_min;
    if (d > d_max) d = d_max;
    float cos_a = (L1*L1 + d*d - L2*L2) / (2.0f * L1 * d);
    if (cos_a < -1.0f) cos_a = -1.0f;
    if (cos_a > 1.0f) cos_a = 1.0f;
    float sin_a = sqrtf(fmaxf(0.0f, 1.0f - cos_a * cos_a));
    float dp = ff_vec3_dot(pole_in, dir);
    float p[3] = { pole_in[0] - dir[0]*dp, pole_in[1] - dir[1]*dp, pole_in[2] - dir[2]*dp };
    if (!ff_vec3_norm(p, p)) {
        float alt[3] = {0, 0, 1};
        float da = ff_vec3_dot(alt, dir);
        p[0] = alt[0] - dir[0]*da; p[1] = alt[1] - dir[1]*da; p[2] = alt[2] - dir[2]*da;
        if (!ff_vec3_norm(p, p)) { p[0]=1; p[1]=0; p[2]=0; }
    }
    for (int r = 0; r < 3; ++r) {
        out_M[r] = A[r] + dir[r]*(L1*cos_a) + p[r]*(L1*sin_a);
    }
}

void ff_compute_rig_pose(const JVal* bp, const char* anim, float phase, FFPose* out) {
    memset(out, 0, sizeof(*out));
    const char* rig = j_str(j_obj_get(bp, "rig"), "static");
    float tau = 2.0f * (float)M_PI * phase;
    out->cape_phase = tau;

    float id3[9];
    set_id3(id3);
    float zero3[3] = {0, 0, 0};

    if (!strcmp(rig,"golem_heavy")) {
        const JVal* params=j_obj_get(bp,"params");
        float scale=j_num(j_obj_get(params,"scale"),1);
        float w=j_num(j_obj_get(params,"shoulder_width"),0.52);
        float hunch=j_num(j_obj_get(params,"hunch_z"),0.14);
        float gait=!strcmp(anim,"walk") ? sinf(tau) : 0;
        float bob=0.024f*sinf(tau)+0.046f*fabsf(gait);
        float upper=1.02f+bob;
        add_bone(out,"world",zero3,id3);
        const char* names[]={"hips","chest","head","l_hip","r_hip","l_foot","r_foot",
                             "l_shoulder","r_shoulder","l_elbow","r_elbow","l_hand","r_hand"};
        float pos[][3]={
            {0,0.65f+bob,0},{0,upper,hunch},{0,upper+0.33f,hunch+0.13f},
            {-0.21f,0.60f+bob,0},{0.21f,0.60f+bob,0},
            {-0.25f,0.09f+0.14f*fmaxf(0,cosf(tau))*(!strcmp(anim,"walk")),0.21f*gait},
            {0.25f,0.09f+0.14f*fmaxf(0,-cosf(tau))*(!strcmp(anim,"walk")),-0.21f*gait},
            {-w,upper+0.05f,hunch},{w,upper+0.05f,hunch},
            {-w-0.12f,upper-0.23f,hunch-0.11f*gait},{w+0.12f,upper-0.23f,hunch+0.11f*gait},
            {-w-0.14f,upper-0.48f,hunch+0.24f-0.20f*gait},{w+0.14f,upper-0.48f,hunch+0.24f+0.20f*gait}
        };
        for (size_t i=0; i<sizeof(names)/sizeof(names[0]); ++i) {
            for (int j=0; j<3; ++j) pos[i][j]*=scale;
            add_bone(out,names[i],pos[i],id3);
            add_joint_v(out,names[i],pos[i]);
        }
        out->has_hurtbox=1;
        set_box(out->hurtbox,-w*scale,0,-0.28f*scale,w*scale,1.5f*scale,(hunch+0.3f)*scale);
        return;
    }

    if (strcmp(rig, "cherub_hover") == 0) {
        float bob = 0.09f * sinf(tau);
        float tilt = 0.08f * sinf(tau);
        float wing_flap = 0.36f * sinf(tau);
        float fwd_z = 0.0f;
        float orb_r = 0.56f;
        float beam_r = 0.015f;
        int has_wb = 0;
        float p = fmodf(phase, 1.0f); if (p < 0) p += 1.0f;

        if (strcmp(anim, "walk") == 0) {
            tilt = 0.22f;
            bob = 0.06f * sinf(tau * 2.0f);
            wing_flap = 0.46f * sinf(tau * 1.5f);
        } else if (strcmp(anim, "attack") == 0) {
            if (p < 0.35f) {
                float u = p / 0.35f;
                fwd_z = -0.14f * u;
                wing_flap = -0.42f * u;
                orb_r = 0.56f + 0.14f * u;
            } else if (p < 0.72f) {
                float u = (p - 0.35f) / 0.37f;
                fwd_z = -0.14f + 0.36f * sinf(u * (float)M_PI * 0.5f);
                wing_flap = -0.42f + 0.85f * u;
                beam_r = 0.015f + 0.14f * sinf(u * (float)M_PI);
                has_wb = 1;
                set_box(out->weapon_hb, -0.24f, 0.55f, 0.15f, 0.24f, 1.15f, 1.25f);
            } else {
                float u = (p - 0.72f) / 0.28f;
                fwd_z = 0.22f * (1.0f - u);
                wing_flap = 0.43f * (1.0f - u);
            }
        }

        float core[3] = {0.0f, 0.88f + bob, fwd_z};
        float orb_l[3] = {
            core[0] + orb_r * cosf(tau),
            core[1] + 0.12f * sinf(tau * 2.0f),
            core[2] + orb_r * sinf(tau) * 0.5f
        };
        float orb_r_p[3] = {
            core[0] - orb_r * cosf(tau),
            core[1] - 0.12f * sinf(tau * 2.0f),
            core[2] - orb_r * sinf(tau) * 0.5f
        };
        float halo_p[3] = {core[0], core[1] + 0.46f, core[2] - 0.02f};
        float lw_p[3]   = {core[0] - 0.22f, core[1] + 0.10f, core[2] - 0.12f};
        float rw_p[3]   = {core[0] + 0.22f, core[1] + 0.10f, core[2] - 0.12f};
        float rxm[9], hym[9], lwm[9], rwm[9];
        rot_x(tilt, rxm);
        yaw_basis(0.35f * sinf(tau), hym);
        rot_z(wing_flap, lwm);
        rot_z(-wing_flap, rwm);

        add_bone(out, "world", zero3, id3);
        add_bone(out, "core", core, rxm);
        add_bone(out, "halo", halo_p, hym);
        add_bone(out, "l_wing", lw_p, lwm);
        add_bone(out, "r_wing", rw_p, rwm);

        add_joint_v(out, "core", core);
        add_joint_v(out, "orb_l", orb_l);
        add_joint_v(out, "orb_r", orb_r_p);
        add_joint(out, "beam_tip", core[0], core[1] - 0.02f, core[2] + 0.65f);
        add_scalar(out, "beam_r", beam_r);

        out->sword_active = has_wb;
        out->has_weapon_hb = has_wb;
        out->has_hurtbox = 1;
        set_box(out->hurtbox, -0.38f, 0.45f, -0.35f, 0.38f, 1.35f, 0.35f);
        return;
    }

    int knight = !strcmp(rig,"knight_biped");
    if (knight || strcmp(rig, "warden_halberd") == 0) {
        float bob = (strcmp(anim, "idle") == 0) ? 0.02f * sinf(tau) : 0.035f * fabsf(cosf(tau));
        float yaw = 0.08f;
        float l_stride = 0.0f, r_stride = 0.0f, l_lift = 0.0f, r_lift = 0.0f;
        float l_hand[3] = {-0.36f, 0.78f + bob, 0.24f};
        float r_hand[3] = {0.36f, 0.80f + bob, 0.20f};
        float halb_dir[3] = {0.06f, 0.90f, 0.42f};
        int has_wb = 0;

        if (strcmp(anim, "walk") == 0) {
            float s = sinf(tau), c = cosf(tau);
            l_stride = 0.20f * s; r_stride = -0.20f * s;
            l_lift = fmaxf(0.0f, 0.10f * c); r_lift = fmaxf(0.0f, -0.10f * c);
            yaw = 0.14f * s;
            halb_dir[0]=0.10f; halb_dir[1]=0.72f; halb_dir[2]=0.68f;
        } else if (strcmp(anim, "attack") == 0) {
            float p = fmodf(phase, 1.0f); if (p < 0) p += 1.0f;
            if (p < 0.34f) {
                float u = p / 0.34f;
                yaw = -0.38f * u;
                r_hand[0]=0.38f+0.10f*u; r_hand[1]=0.82f+0.26f*u; r_hand[2]=0.20f-0.30f*u;
                l_hand[0]=-0.32f; l_hand[1]=0.84f; l_hand[2]=0.32f;
                halb_dir[0]=-0.08f; halb_dir[1]=0.62f; halb_dir[2]=0.78f;
            } else if (p < 0.70f) {
                float u = (p - 0.34f) / 0.36f;
                float ease = sinf(u * (float)M_PI * 0.5f);
                yaw = -0.38f + 0.72f * ease;
                r_hand[0]=0.48f-0.16f*ease; r_hand[1]=1.08f-0.26f*ease; r_hand[2]=-0.10f+0.66f*ease;
                l_hand[0]=-0.34f; l_hand[1]=0.82f; l_hand[2]=0.36f;
                halb_dir[0]=-0.05f; halb_dir[1]=0.16f; halb_dir[2]=0.98f;
                has_wb = 1;
                set_box(out->weapon_hb, r_hand[0]-0.18f, 0.55f, r_hand[2]+0.20f, r_hand[0]+0.18f, 1.25f, r_hand[2]+1.25f);
            } else {
                float u = (p - 0.70f) / 0.30f;
                float rem = 1.0f - u;
                yaw = 0.34f * rem;
                r_hand[0]=0.32f+0.04f*u; r_hand[1]=0.82f; r_hand[2]=0.56f-0.36f*u;
                halb_dir[0]=0.05f; halb_dir[1]=0.16f+0.74f*u; halb_dir[2]=0.98f-0.56f*u;
            }
        }

        float hips[3] = {0.0f, 0.76f + bob, 0.0f};
        float chest[3] = {0.0f, 1.18f + bob, 0.04f};
        float head[3] = {0.0f, 1.44f + bob, 0.06f};
        float cy = cosf(yaw), sy = sinf(yaw);
        float l_sh[3] = {chest[0]-0.28f*cy, chest[1]-0.02f, chest[2]+0.28f*sy};
        float r_sh[3] = {chest[0]+0.28f*cy, chest[1]-0.02f, chest[2]-0.28f*sy};
        float l_foot[3] = {-0.16f, 0.05f + l_lift, l_stride};
        float r_foot[3] = {0.16f, 0.05f + r_lift, r_stride};
        float l_knee[3] = {-0.17f, 0.40f + l_lift*0.6f, l_stride*0.6f + 0.08f};
        float r_knee[3] = {0.17f, 0.40f + r_lift*0.6f, r_stride*0.6f + 0.08f};

        float ybm[9], hbm[9], lhm[9], halm[9];
        yaw_basis(yaw, ybm);
        yaw_basis(yaw * 0.6f, hbm);
        yaw_basis(yaw * 0.8f + 0.35f, lhm);
        basis_from_dir(halb_dir, halm);

        add_bone(out, "world", zero3, id3);
        add_bone(out, "hips", hips, ybm);
        add_bone(out, "chest", chest, ybm);
        add_bone(out, "head", head, hbm);
        add_bone(out, "l_shoulder", l_sh, id3);
        add_bone(out, "r_shoulder", r_sh, id3);
        add_bone(out, "l_hand", l_hand, lhm);
        add_bone(out, "l_foot", l_foot, id3);
        add_bone(out, "r_foot", r_foot, id3);
        add_bone(out, knight ? "sword" : "halberd", r_hand, halm);
        if (knight) {
            float back[3]={-0.15f*sy,chest[1]+0.11f,chest[2]-0.15f*cy};
            add_bone(out,"torso_top",back,ybm);
            add_joint(out,"l_elbow",(l_sh[0]+l_hand[0])/2-0.08f,(l_sh[1]+l_hand[1])/2-0.05f,(l_sh[2]+l_hand[2])/2-0.1f);
            add_joint(out,"r_elbow",(r_sh[0]+r_hand[0])/2+0.08f,(r_sh[1]+r_hand[1])/2-0.05f,(r_sh[2]+r_hand[2])/2-0.1f);
        }

        add_joint_v(out, "hips", hips);
        add_joint_v(out, "chest", chest);
        add_joint_v(out, "head", head);
        add_joint_v(out, "l_shoulder", l_sh);
        add_joint_v(out, "r_shoulder", r_sh);
        add_joint_v(out, "l_hand", l_hand);
        add_joint_v(out, "r_hand", r_hand);
        add_joint(out, "l_hip", hips[0]-0.13f, hips[1]-0.04f, hips[2]);
        add_joint(out, "r_hip", hips[0]+0.13f, hips[1]-0.04f, hips[2]);
        add_joint_v(out, "l_knee", l_knee);
        add_joint_v(out, "r_knee", r_knee);
        add_joint_v(out, "l_foot", l_foot);
        add_joint_v(out, "r_foot", r_foot);

        out->sword_active = has_wb;
        out->has_weapon_hb = has_wb;
        out->has_hurtbox = 1;
        set_box(out->hurtbox, -0.32f, 0.0f, -0.28f, 0.32f, 1.56f, 0.28f);
        return;
    }

    if (strcmp(rig, "skeleton_biped") == 0) {
        float bob = (strcmp(anim, "idle") == 0) ? 0.025f * sinf(tau) : 0.04f * fabsf(cosf(tau));
        float hunch = (strcmp(anim, "attack") != 0) ? 0.14f : 0.18f;
        float yaw = (strcmp(anim, "idle") == 0) ? 0.10f * sinf(tau) : 0.0f;
        float l_stride = 0.0f, r_stride = 0.0f, l_lift = 0.0f, r_lift = 0.0f;
        float l_hand[3] = {-0.30f, 0.72f + bob, 0.22f};
        float r_hand[3] = {0.32f, 0.76f + bob, 0.20f};
        float scim_dir[3] = {0.22f, 0.76f, 0.60f};
        int has_wb = 0;

        if (strcmp(anim, "walk") == 0) {
            float s = sinf(tau), c = cosf(tau);
            l_stride = 0.24f * s; r_stride = -0.24f * s;
            l_lift = fmaxf(0.0f, 0.13f * c); r_lift = fmaxf(0.0f, -0.13f * c);
            yaw = 0.22f * s;
            l_hand[2] = 0.22f - l_stride * 0.5f; l_hand[1] = 0.74f + bob;
            r_hand[0] = 0.34f; r_hand[1] = 0.74f + bob; r_hand[2] = 0.18f - r_stride * 0.6f;
            scim_dir[0]=0.36f; scim_dir[1]=0.52f; scim_dir[2]=0.78f;
        } else if (strcmp(anim, "attack") == 0) {
            float p = fmodf(phase, 1.0f); if (p < 0) p += 1.0f;
            if (p < 0.30f) {
                float u = p / 0.30f;
                yaw = -0.55f * u;
                r_hand[0]=0.36f+0.14f*u; r_hand[1]=0.78f+0.42f*u; r_hand[2]=0.16f-0.16f*u;
                scim_dir[0]=0.32f; scim_dir[1]=0.85f; scim_dir[2]=-0.25f*u + 0.4f*(1.0f-u);
            } else if (p < 0.72f) {
                float u = (p - 0.30f) / 0.42f;
                float ease = sinf(u * (float)M_PI * 0.5f);
                yaw = -0.55f + 1.15f * ease;
                r_hand[0]=0.50f-0.68f*ease; r_hand[1]=1.20f-0.48f*ease; r_hand[2]=0.48f*ease;
                float ang = -0.9f + 2.4f * ease;
                scim_dir[0]=-sinf(ang)*0.85f; scim_dir[1]=0.35f-0.5f*ease; scim_dir[2]=cosf(ang)*0.85f+0.2f;
                has_wb = 1;
                set_box(out->weapon_hb, -0.65f, 0.45f, 0.10f, 0.55f, 1.35f, 1.05f);
            } else {
                float u = (p - 0.72f) / 0.28f;
                float rem = 1.0f - u;
                yaw = 0.60f * rem;
                r_hand[0]=-0.18f*rem+0.32f*u; r_hand[1]=0.72f+0.04f*u; r_hand[2]=0.48f*rem+0.20f*u;
            }
        }

        float hips[3] = {0.0f, 0.68f + bob, 0.0f};
        float chest[3] = {0.0f, 1.08f + bob, hunch};
        float head[3] = {0.0f, 1.32f + bob, hunch + 0.10f};
        float cy = cosf(yaw), sy = sinf(yaw);
        float l_sh[3] = {chest[0]-0.24f*cy, chest[1], chest[2]+0.24f*sy};
        float r_sh[3] = {chest[0]+0.24f*cy, chest[1], chest[2]-0.24f*sy};
        float l_foot[3] = {-0.15f, 0.045f + l_lift, l_stride};
        float r_foot[3] = {0.15f, 0.045f + r_lift, r_stride};
        float l_knee[3] = {-0.15f, 0.36f + l_lift*0.6f, l_stride*0.6f + 0.09f};
        float r_knee[3] = {0.15f, 0.36f + r_lift*0.6f, r_stride*0.6f + 0.09f};

        float ybm[9], hbm[9], lhm[9], scm[9];
        yaw_basis(yaw, ybm);
        yaw_basis(yaw * 0.6f, hbm);
        yaw_basis(yaw + 0.4f, lhm);
        basis_from_dir(scim_dir, scm);

        add_bone(out, "world", zero3, id3);
        add_bone(out, "hips", hips, ybm);
        add_bone(out, "chest", chest, ybm);
        add_bone(out, "head", head, hbm);
        add_bone(out, "l_hand", l_hand, lhm);
        add_bone(out, "scimitar", r_hand, scm);

        add_joint_v(out, "hips", hips);
        add_joint_v(out, "chest", chest);
        add_joint_v(out, "head", head);
        add_joint_v(out, "l_shoulder", l_sh);
        add_joint_v(out, "r_shoulder", r_sh);
        add_joint_v(out, "l_hand", l_hand);
        add_joint_v(out, "r_hand", r_hand);
        add_joint(out, "l_hip", hips[0]-0.11f, hips[1]-0.04f, hips[2]);
        add_joint(out, "r_hip", hips[0]+0.11f, hips[1]-0.04f, hips[2]);
        add_joint_v(out, "l_knee", l_knee);
        add_joint_v(out, "r_knee", r_knee);
        add_joint_v(out, "l_foot", l_foot);
        add_joint_v(out, "r_foot", r_foot);

        out->sword_active = has_wb;
        out->has_weapon_hb = has_wb;
        out->has_hurtbox = 1;
        set_box(out->hurtbox, -0.28f, 0.0f, -0.24f, 0.28f, 1.44f, 0.28f);
        return;
    }

    if (strcmp(rig, "slime_bounce") == 0) {
        float hop_y = 0.0f, squash = 0.0f, fwd_z = 0.0f;
        int has_wb = 0;
        float p = fmodf(phase, 1.0f); if (p < 0) p += 1.0f;
        if (strcmp(anim, "idle") == 0) {
            squash = 0.14f * sinf(tau);
        } else if (strcmp(anim, "walk") == 0) {
            if (p < 0.25f) {
                float u = p / 0.25f;
                squash = 0.24f * sinf(u * (float)M_PI);
            } else {
                float u = (p - 0.25f) / 0.75f;
                hop_y = 0.42f * sinf(u * (float)M_PI);
                squash = -0.22f * sinf(u * (float)M_PI);
                fwd_z = 0.16f * sinf(u * (float)M_PI);
            }
        } else if (strcmp(anim, "attack") == 0) {
            if (p < 0.38f) {
                float u = p / 0.38f;
                squash = 0.30f * u;
                fwd_z = -0.14f * u;
            } else if (p < 0.72f) {
                float u = (p - 0.38f) / 0.34f;
                hop_y = 0.32f * sinf(u * (float)M_PI);
                squash = -0.28f * sinf(u * (float)M_PI);
                fwd_z = -0.14f + 0.56f * sinf(u * (float)M_PI * 0.5f);
                has_wb = 1;
                set_box(out->weapon_hb, -0.42f, 0.05f, 0.10f, 0.42f, 0.85f, 0.92f);
            } else {
                float u = (p - 0.72f) / 0.28f;
                squash = 0.22f * (1.0f - u);
                fwd_z = 0.42f * (1.0f - u);
            }
        }
        float rx = 0.52f * (1.0f + squash * 0.55f);
        float ry = 0.42f * (1.0f - squash * 0.65f);
        float rz = 0.48f * (1.0f + squash * 0.50f);
        float body_c[3] = {0.0f, ry * 0.78f + hop_y, fwd_z};
        add_bone(out, "world", zero3, id3);
        add_joint_v(out, "body", body_c);
        add_joint(out, "base", 0.0f, 0.08f + hop_y, fwd_z);
        add_joint(out, "core", body_c[0], body_c[1] + 0.04f, body_c[2] + 0.04f);
        add_joint(out, "crown", body_c[0], body_c[1] + ry * 0.92f, body_c[2] - 0.04f);
        add_joint(out, "eye_l", body_c[0] - 0.14f * (1.0f + squash * 0.3f), body_c[1] + ry * 0.25f, body_c[2] + rz * 0.78f);
        add_joint(out, "eye_r", body_c[0] + 0.14f * (1.0f + squash * 0.3f), body_c[1] + ry * 0.25f, body_c[2] + rz * 0.78f);
        add_scalar(out, "rx", rx);
        add_scalar(out, "ry", ry);
        add_scalar(out, "rz", rz);
        add_scalar(out, "base_rx", rx * 1.12f);
        add_scalar(out, "base_rz", rz * 1.12f);

        out->sword_active = has_wb;
        out->has_weapon_hb = has_wb;
        out->has_hurtbox = 1;
        set_box(out->hurtbox, -0.48f, 0.0f, -0.45f, 0.48f, 0.95f, 0.48f);
        return;
    }

    if (strcmp(rig, "spider_hexapod") == 0) {
        float bob = 0.025f * sinf(tau);
        float rear_y = 0.0f;
        float mand_open = 0.06f * fabsf(sinf(tau));
        int has_wb = 0;
        if (strcmp(anim, "attack") == 0) {
            float p = fmodf(phase, 1.0f); if (p < 0) p += 1.0f;
            if (p < 0.35f) {
                float u = p / 0.35f;
                rear_y = 0.20f * u;
                mand_open = 0.16f * u;
            } else if (p < 0.70f) {
                float u = (p - 0.35f) / 0.35f;
                rear_y = 0.20f * (1.0f - u);
                mand_open = 0.16f - 0.22f * sinf(u * (float)M_PI);
                has_wb = 1;
                set_box(out->weapon_hb, -0.38f, 0.05f, 0.20f, 0.38f, 0.70f, 0.95f);
            }
        }
        float thorax[3] = {0.0f, 0.36f + bob + rear_y, 0.12f};
        float abdomen[3] = {0.0f, 0.44f + bob * 1.4f - rear_y * 0.3f, -0.34f};
        float gait_a = (strcmp(anim, "walk") == 0) ? sinf(tau) : 0.0f;
        float gait_b = -gait_a;
        float lift_a = (strcmp(anim, "walk") == 0) ? fmaxf(0.0f, cosf(tau)) * 0.13f : 0.0f;
        float lift_b = (strcmp(anim, "walk") == 0) ? fmaxf(0.0f, -cosf(tau)) * 0.13f : 0.0f;

        add_bone(out, "world", zero3, id3);
        add_joint_v(out, "thorax", thorax);
        add_joint_v(out, "abdomen", abdomen);
        add_joint(out, "eye_c", thorax[0], thorax[1] + 0.08f, thorax[2] + 0.24f);
        add_joint(out, "mand_l", thorax[0] - 0.11f - mand_open, thorax[1] - 0.06f, thorax[2] + 0.36f);
        add_joint(out, "mand_r", thorax[0] + 0.11f + mand_open, thorax[1] - 0.06f, thorax[2] + 0.36f);

        struct { const char* h; const char* k; const char* f; float side, zh, zf, xs, g, l; } legs[6] = {
            {"l1_h", "l1_k", "l1_f", -1.0f,  0.14f,  0.42f, 0.62f, gait_a, lift_a},
            {"l2_h", "l2_k", "l2_f", -1.0f,  0.00f,  0.02f, 0.72f, gait_b, lift_b},
            {"l3_h", "l3_k", "l3_f", -1.0f, -0.14f, -0.38f, 0.62f, gait_a, lift_a},
            {"r1_h", "r1_k", "r1_f",  1.0f,  0.14f,  0.42f, 0.62f, gait_b, lift_b},
            {"r2_h", "r2_k", "r2_f",  1.0f,  0.00f,  0.02f, 0.72f, gait_a, lift_a},
            {"r3_h", "r3_k", "r3_f",  1.0f, -0.14f, -0.38f, 0.62f, gait_b, lift_b},
        };
        for (int i = 0; i < 6; ++i) {
            float hx = thorax[0] + legs[i].side * 0.20f;
            float hy = thorax[1] - 0.02f;
            float hz = thorax[2] + legs[i].zh;
            float fx = legs[i].side * legs[i].xs;
            float fy = 0.035f + legs[i].l;
            float fz = legs[i].zf + legs[i].g * 0.18f;
            float kx = legs[i].side * (legs[i].xs * 0.68f);
            float ky = 0.56f + legs[i].l * 0.7f;
            float kz = 0.5f * (hz + fz);
            add_joint(out, legs[i].h, hx, hy, hz);
            add_joint(out, legs[i].k, kx, ky, kz);
            add_joint(out, legs[i].f, fx, fy, fz);
        }

        out->sword_active = has_wb;
        out->has_weapon_hb = has_wb;
        out->has_hurtbox = 1;
        set_box(out->hurtbox, -0.55f, 0.0f, -0.52f, 0.55f, 0.72f, 0.52f);
        return;
    }

    if (strcmp(rig, "imp_caster") == 0) {
        float bob = (strcmp(anim, "idle") == 0) ? 0.025f * sinf(tau) : 0.05f * fabsf(cosf(tau));
        float yaw = (strcmp(anim, "idle") == 0) ? 0.10f * sinf(tau) : 0.0f;
        float l_stride = 0.0f, r_stride = 0.0f, l_lift = 0.0f, r_lift = 0.0f;
        float wing_flap = 0.22f * sinf(tau);
        float l_hand[3] = {-0.26f, 0.56f + bob, 0.20f};
        float r_hand[3] = {0.34f, 0.62f + bob, 0.18f};
        float staff_dir[3] = {0.16f, 0.92f, 0.34f};
        float orb_r = 0.085f, l_spark_r = 0.055f, casting = 0.0f;
        int has_wb = 0;

        if (strcmp(anim, "walk") == 0) {
            float s = sinf(tau), c = cosf(tau);
            l_stride = 0.22f * s; r_stride = -0.22f * s;
            l_lift = fmaxf(0.0f, 0.13f * c); r_lift = fmaxf(0.0f, -0.13f * c);
            yaw = 0.18f * s;
            wing_flap = 0.34f * s;
            l_hand[2] = 0.20f - l_stride * 0.4f; l_hand[1] = 0.58f + bob;
            r_hand[2] = 0.18f - r_stride * 0.4f; r_hand[1] = 0.62f + bob;
        } else if (strcmp(anim, "attack") == 0) {
            float p = fmodf(phase, 1.0f); if (p < 0) p += 1.0f;
            if (p < 0.35f) {
                float u = p / 0.35f;
                wing_flap = -0.36f * u;
                yaw = -0.25f * u;
                r_hand[0]=0.34f+0.04f*u; r_hand[1]=0.62f+0.28f*u; r_hand[2]=0.18f-0.10f*u;
                l_hand[0]=-0.24f+0.03f*u; l_hand[1]=0.58f+0.12f*u; l_hand[2]=0.22f+0.06f*u;
                staff_dir[0]=0.18f; staff_dir[1]=0.94f; staff_dir[2]=0.28f;
                orb_r = 0.085f + 0.03f * u;
                l_spark_r = 0.055f + 0.055f * u;
                casting = 0.0f;
            } else if (p < 0.72f) {
                float u = (p - 0.35f) / 0.37f;
                float ease = sinf(u * (float)M_PI * 0.5f);
                wing_flap = -0.36f + 0.84f * ease;
                yaw = -0.25f + 0.55f * ease;
                r_hand[0]=0.38f-0.04f*ease; r_hand[1]=0.90f-0.18f*ease; r_hand[2]=0.08f+0.36f*ease;
                l_hand[0]=-0.21f; l_hand[1]=0.70f-0.06f*ease; l_hand[2]=0.28f;
                staff_dir[0]=0.28f; staff_dir[1]=0.34f; staff_dir[2]=0.90f;
                orb_r = 0.115f + 0.025f * sinf(u * (float)M_PI);
                l_spark_r = 0.085f;
                casting = 1.0f;
                has_wb = 1;
                set_box(out->weapon_hb, -0.10f, 0.35f, 0.30f, 0.60f, 1.15f, 1.15f);
            } else {
                float u = (p - 0.72f) / 0.28f;
                float rem = 1.0f - u;
                wing_flap = 0.48f * rem;
                yaw = 0.30f * rem;
                r_hand[0]=0.34f; r_hand[1]=0.72f*rem+0.62f*u; r_hand[2]=0.44f*rem+0.18f*u;
                l_hand[0]=-0.21f*rem-0.26f*u; l_hand[1]=0.64f*rem+0.56f*u; l_hand[2]=0.28f*rem+0.20f*u;
                staff_dir[0]=0.28f*rem+0.16f*u; staff_dir[1]=0.34f*rem+0.92f*u; staff_dir[2]=0.90f*rem+0.34f*u;
                orb_r = 0.115f * rem + 0.085f * u;
                l_spark_r = 0.085f * rem + 0.055f * u;
                casting = 0.0f;
            }
        }

        float hips[3] = {0.0f, 0.45f + bob, -0.02f};
        float chest[3] = {0.0f, 0.75f + bob, 0.09f};
        float head[3] = {0.0f, 1.02f + bob, 0.16f};
        float cy = cosf(yaw), sy = sinf(yaw);
        float l_sh[3] = {chest[0]-0.20f*cy, chest[1]+0.01f, chest[2]+0.20f*sy};
        float r_sh[3] = {chest[0]+0.20f*cy, chest[1]+0.01f, chest[2]-0.20f*sy};
        float l_elbow[3] = {0.5f*(l_sh[0]+l_hand[0])-0.08f, 0.5f*(l_sh[1]+l_hand[1])-0.02f, 0.5f*(l_sh[2]+l_hand[2])-0.08f};
        float r_elbow[3] = {0.5f*(r_sh[0]+r_hand[0])+0.08f, 0.5f*(r_sh[1]+r_hand[1])-0.02f, 0.5f*(r_sh[2]+r_hand[2])-0.08f};
        float l_foot[3] = {-0.15f, 0.045f + l_lift, l_stride + 0.02f};
        float r_foot[3] = {0.15f, 0.045f + r_lift, r_stride - 0.02f};
        float l_knee[3] = {-0.20f, 0.27f + l_lift*0.55f, l_stride*0.55f + 0.11f};
        float r_knee[3] = {0.20f, 0.27f + r_lift*0.55f, r_stride*0.55f + 0.11f};

        float sway = sinf(tau) * ((strcmp(anim, "walk") == 0 || strcmp(anim, "attack") == 0) ? 1.35f : 1.0f);
        float tail_1[3]   = {hips[0] + 0.06f * sway, hips[1] + 0.02f, hips[2] - 0.22f};
        float tail_2[3]   = {hips[0] + 0.18f * sway, hips[1] + 0.18f, hips[2] - 0.36f};
        float tail_tip[3] = {hips[0] + 0.24f * sway, hips[1] + 0.36f, hips[2] - 0.30f};
        float l_spark[3]  = {l_hand[0], l_hand[1] + 0.11f, l_hand[2] + 0.07f};

        float lw_p[3] = {chest[0]-0.15f*cy, chest[1]+0.05f, chest[2]-0.14f+0.15f*sy};
        float rw_p[3] = {chest[0]+0.15f*cy, chest[1]+0.05f, chest[2]-0.14f-0.15f*sy};

        float ybm[9], hbm[9], rzl[9], rzr[9], lwm[9], rwm[9], stm[9];
        yaw_basis(yaw, ybm);
        yaw_basis(yaw * 0.6f, hbm);
        rot_z(wing_flap, rzl);
        rot_z(-wing_flap, rzr);
        mul3(ybm, rzl, lwm);
        mul3(ybm, rzr, rwm);
        basis_from_dir(staff_dir, stm);

        add_bone(out, "world", zero3, id3);
        add_bone(out, "hips", hips, ybm);
        add_bone(out, "chest", chest, ybm);
        add_bone(out, "head", head, hbm);
        add_bone(out, "l_wing", lw_p, lwm);
        add_bone(out, "r_wing", rw_p, rwm);
        add_bone(out, "staff", r_hand, stm);

        add_joint_v(out, "hips", hips);
        add_joint_v(out, "chest", chest);
        add_joint_v(out, "head", head);
        add_joint_v(out, "l_shoulder", l_sh);
        add_joint_v(out, "r_shoulder", r_sh);
        add_joint_v(out, "l_elbow", l_elbow);
        add_joint_v(out, "r_elbow", r_elbow);
        add_joint_v(out, "l_hand", l_hand);
        add_joint_v(out, "r_hand", r_hand);
        add_joint(out, "l_hip", hips[0]-0.11f, hips[1]-0.02f, hips[2]);
        add_joint(out, "r_hip", hips[0]+0.11f, hips[1]-0.02f, hips[2]);
        add_joint_v(out, "l_knee", l_knee);
        add_joint_v(out, "r_knee", r_knee);
        add_joint_v(out, "l_foot", l_foot);
        add_joint_v(out, "r_foot", r_foot);
        add_joint_v(out, "tail_1", tail_1);
        add_joint_v(out, "tail_2", tail_2);
        add_joint_v(out, "tail_tip", tail_tip);
        add_joint_v(out, "l_spark", l_spark);

        add_scalar(out, "orb_r", orb_r);
        add_scalar(out, "l_spark_r", l_spark_r);
        add_scalar(out, "casting", casting);

        out->sword_active = has_wb;
        out->has_weapon_hb = has_wb;
        out->has_hurtbox = 1;
        set_box(out->hurtbox, -0.34f, 0.0f, -0.32f, 0.34f, 1.32f, 0.32f);
        return;
    }

    // Full declarative FK skeleton + animation tracks ("rig": "declarative")
    if (strcmp(rig, "declarative") == 0) {
        typedef struct {
            char name[32];
            char parent[32];
            float pos[3];
            float rot[3];
            float dir[3];
            int has_dir;
            float w_orig[3];
            float w_basis[9];
            int resolved;
        } DeclBone;

        typedef struct {
            char name[32];
            char parent[32];
            float pos[3];
        } DeclJoint;

        typedef struct {
            char name[32];
            float val;
        } DeclScalar;

        DeclBone dbones[FF_MAX_BONES];
        int ndb = 0;
        DeclJoint djoints[FF_MAX_JOINTS];
        int ndj = 0;
        DeclScalar dscalars[FF_MAX_SCALARS];
        int nds = 0;

        const JVal* skel = j_obj_get(bp, "skeleton");
        const JVal* spec = skel ? skel : j_obj_get(bp, "rig_spec");

        const JVal* b_arr = j_obj_get(spec, "bones");
        if (b_arr && b_arr->type == J_ARR) {
            for (int i = 0; i < b_arr->u.arr.count && ndb < FF_MAX_BONES; ++i) {
                const JVal* b = b_arr->u.arr.items[i];
                DeclBone* db = &dbones[ndb++];
                memset(db, 0, sizeof(*db));
                snprintf(db->name, sizeof(db->name), "%s", j_str(j_obj_get(b, "name"), ""));
                snprintf(db->parent, sizeof(db->parent), "%s", j_str(j_obj_get(b, "parent"), ""));
                const JVal* vp = j_obj_get(b, "pos");
                db->pos[0] = (float)j_num(j_arr_get(vp, 0), 0.0);
                db->pos[1] = (float)j_num(j_arr_get(vp, 1), 0.0);
                db->pos[2] = (float)j_num(j_arr_get(vp, 2), 0.0);
                const JVal* vr = j_obj_get(b, "rot");
                db->rot[0] = (float)j_num(j_arr_get(vr, 0), 0.0);
                db->rot[1] = (float)j_num(j_arr_get(vr, 1), 0.0);
                db->rot[2] = (float)j_num(j_arr_get(vr, 2), 0.0);
                const JVal* vd = j_obj_get(b, "dir");
                if (vd && vd->type == J_ARR && vd->u.arr.count >= 3) {
                    db->has_dir = 1;
                    db->dir[0] = (float)j_num(j_arr_get(vd, 0), 0.0);
                    db->dir[1] = (float)j_num(j_arr_get(vd, 1), 1.0);
                    db->dir[2] = (float)j_num(j_arr_get(vd, 2), 0.0);
                }
            }
        }

        const JVal* j_obj = j_obj_get(spec, "joints");
        if (j_obj && j_obj->type == J_OBJ) {
            for (int i = 0; i < j_obj->u.obj.count && ndj < FF_MAX_JOINTS; ++i) {
                DeclJoint* dj = &djoints[ndj++];
                memset(dj, 0, sizeof(*dj));
                snprintf(dj->name, sizeof(dj->name), "%s", j_obj->u.obj.pairs[i].key);
                const JVal* jv = j_obj->u.obj.pairs[i].val;
                if (jv && jv->type == J_OBJ) {
                    snprintf(dj->parent, sizeof(dj->parent), "%s", j_str(j_obj_get(jv, "parent"), ""));
                    const JVal* jp = j_obj_get(jv, "pos");
                    dj->pos[0] = (float)j_num(j_arr_get(jp, 0), 0.0);
                    dj->pos[1] = (float)j_num(j_arr_get(jp, 1), 0.0);
                    dj->pos[2] = (float)j_num(j_arr_get(jp, 2), 0.0);
                } else {
                    dj->pos[0] = (float)j_num(j_arr_get(jv, 0), 0.0);
                    dj->pos[1] = (float)j_num(j_arr_get(jv, 1), 0.0);
                    dj->pos[2] = (float)j_num(j_arr_get(jv, 2), 0.0);
                }
            }
        }

        const JVal* s_obj = j_obj_get(spec, "scalars");
        if (s_obj && s_obj->type == J_OBJ) {
            for (int i = 0; i < s_obj->u.obj.count && nds < FF_MAX_SCALARS; ++i) {
                DeclScalar* ds = &dscalars[nds++];
                snprintf(ds->name, sizeof(ds->name), "%s", s_obj->u.obj.pairs[i].key);
                ds->val = (float)j_num(s_obj->u.obj.pairs[i].val, 0.0);
            }
        }

        // Expand declarative FK chains ("chains": [{name, parent, count, pos, step, rot, axis, wave, amp, falloff, freq, lag, phase, bias, droop, tip_joint}])
        typedef struct {
            char name[32];
            int count;
        } DeclChain;
        DeclChain dchains[16];
        int ndc = 0;

        float ph = fmodf(phase, 1.0f); if (ph < 0.0f) ph += 1.0f;
        const JVal* c_arr = j_obj_get(spec, "chains");
        if (!c_arr) c_arr = j_obj_get(bp, "chains");
        if (c_arr && c_arr->type == J_ARR) {
            for (int ci = 0; ci < c_arr->u.arr.count && ndc < 16; ++ci) {
                const JVal* c = c_arr->u.arr.items[ci];
                const char* cname = j_str(j_obj_get(c, "name"), NULL);
                if (!cname || !cname[0]) continue;
                const char* cparent = j_str(j_obj_get(c, "parent"), "world");
                int cnt = (int)j_num(j_obj_get(c, "count"), 4);
                if (cnt < 1) cnt = 1;
                if (cnt > 32) cnt = 32;
                const JVal* vpos = j_obj_get(c, "pos");
                const JVal* vstep = j_obj_get(c, "step");
                const JVal* vrot = j_obj_get(c, "rot");
                float cpos[3] = {
                    (float)j_num(j_arr_get(vpos, 0), 0.0),
                    (float)j_num(j_arr_get(vpos, 1), 0.0),
                    (float)j_num(j_arr_get(vpos, 2), 0.0)
                };
                float cstep[3] = {
                    (float)j_num(j_arr_get(vstep, 0), 0.0),
                    (float)j_num(j_arr_get(vstep, 1), -0.2),
                    (float)j_num(j_arr_get(vstep, 2), 0.0)
                };
                float crot[3] = {
                    (float)j_num(j_arr_get(vrot, 0), 0.0),
                    (float)j_num(j_arr_get(vrot, 1), 0.0),
                    (float)j_num(j_arr_get(vrot, 2), 0.0)
                };
                float droop = (float)j_num(j_obj_get(c, "droop"), 0.0);
                const char* cwave = j_str(j_obj_get(c, "wave"), "sin");
                const char* caxis = j_str(j_obj_get(c, "axis"), "y");
                int cax = (caxis[0] == 'x') ? 0 : ((caxis[0] == 'z') ? 2 : 1);
                float camp = (float)j_num(j_obj_get(c, "amp"), 0.0);
                float cfall = (float)j_num(j_obj_get(c, "falloff"), 1.0);
                float cfreq = (float)j_num(j_obj_get(c, "freq"), 1.0);
                float clag = (float)j_num(j_obj_get(c, "lag"), 0.12);
                float cph0 = (float)j_num(j_obj_get(c, "phase"), 0.0);
                float cbias = (float)j_num(j_obj_get(c, "bias"), 0.0);

                int created = 0;
                char prev_name[32];
                snprintf(prev_name, sizeof(prev_name), "%s", cparent);
                for (int si = 0; si < cnt && ndb < FF_MAX_BONES; ++si) {
                    DeclBone* db = &dbones[ndb++];
                    memset(db, 0, sizeof(*db));
                    snprintf(db->name, sizeof(db->name), "%s_%d", cname, si);
                    snprintf(db->parent, sizeof(db->parent), "%s", prev_name);
                    if (si == 0) {
                        memcpy(db->pos, cpos, sizeof(cpos));
                    } else {
                        memcpy(db->pos, cstep, sizeof(cstep));
                    }
                    memcpy(db->rot, crot, sizeof(crot));
                    db->rot[0] += droop;
                    if (strcmp(cwave, "none") != 0 && (fabsf(camp) >= 1e-7f || fabsf(cbias) >= 1e-7f)) {
                        float ang = 2.0f * (float)M_PI * (ph * cfreq + cph0 - (float)si * clag);
                        float seg_amp = camp * powf(cfall, (float)si);
                        db->rot[cax] += cbias + seg_amp * eval_wave_fn(cwave, ang);
                    }
                    snprintf(prev_name, sizeof(prev_name), "%s", db->name);
                    created++;
                }
                if (created > 0) {
                    snprintf(dchains[ndc].name, sizeof(dchains[ndc].name), "%s", cname);
                    dchains[ndc].count = created;
                    ndc++;
                    if (j_bool(j_obj_get(c, "tip_joint"), 1) && ndj < FF_MAX_JOINTS) {
                        DeclJoint* dj = &djoints[ndj++];
                        memset(dj, 0, sizeof(*dj));
                        snprintf(dj->name, sizeof(dj->name), "%s_tip", cname);
                        snprintf(dj->parent, sizeof(dj->parent), "%s", prev_name);
                        memcpy(dj->pos, cstep, sizeof(cstep));
                    }
                }
            }
        }

        // Evaluate tracks for current animation
        const JVal* tracks_root = j_obj_get(bp, "tracks");
        const JVal* tr_arr = tracks_root ? j_obj_get(tracks_root, anim ? anim : "idle") : NULL;
        if (tr_arr && tr_arr->type == J_ARR) {
            for (int i = 0; i < tr_arr->u.arr.count; ++i) {
                const JVal* tr = tr_arr->u.arr.items[i];
                const char* target = j_str(j_obj_get(tr, "target"), NULL);
                if (!target) continue;
                const char* mode = j_str(j_obj_get(tr, "mode"), "add");
                float val = 0.0f;

                const JVal* keys = j_obj_get(tr, "keys");
                const char* wave = j_str(j_obj_get(tr, "wave"), NULL);
                if (keys && keys->type == J_ARR && keys->u.arr.count > 0) {
                    const char* interp = j_str(j_obj_get(tr, "interp"), "smooth");
                    int nk = keys->u.arr.count;
                    float t0 = (float)j_num(j_arr_get(keys->u.arr.items[0], 0), 0.0);
                    float v0 = (float)j_num(j_arr_get(keys->u.arr.items[0], 1), 0.0);
                    if (ph <= t0 || nk == 1) {
                        val = v0;
                    } else {
                        int picked = 0;
                        for (int k = 0; k + 1 < nk; ++k) {
                            float ta = (float)j_num(j_arr_get(keys->u.arr.items[k], 0), 0.0);
                            float va = (float)j_num(j_arr_get(keys->u.arr.items[k], 1), 0.0);
                            float tb = (float)j_num(j_arr_get(keys->u.arr.items[k + 1], 0), 1.0);
                            float vb = (float)j_num(j_arr_get(keys->u.arr.items[k + 1], 1), 0.0);
                            if (ph <= tb) {
                                float u = (tb > ta) ? (ph - ta) / (tb - ta) : 0.0f;
                                if (u < 0.0f) u = 0.0f;
                                if (u > 1.0f) u = 1.0f;
                                if (strcmp(interp, "smooth") == 0) u = u * u * (3.0f - 2.0f * u);
                                val = va + (vb - va) * u;
                                picked = 1;
                                break;
                            }
                        }
                        if (!picked) {
                            val = (float)j_num(j_arr_get(keys->u.arr.items[nk - 1], 1), 0.0);
                        }
                    }
                } else if (wave) {
                    float amp = (float)j_num(j_obj_get(tr, "amp"), 0.0);
                    float freq = (float)j_num(j_obj_get(tr, "freq"), 1.0);
                    float wph = (float)j_num(j_obj_get(tr, "phase"), 0.0);
                    float bias = (float)j_num(j_obj_get(tr, "bias"), 0.0);
                    float ang = 2.0f * (float)M_PI * (ph * freq + wph);
                    val = bias + amp * eval_wave_fn(wave, ang);
                }

                // Dispatch target: chain:<n> | bone:<n>.(pos|rot|dir).(x|y|z) | joint:<n>.(x|y|z) | scalar:<n>
                if (strncmp(target, "chain:", 6) == 0) {
                    const char* cn = target + 6;
                    const char* cwave = j_str(j_obj_get(tr, "wave"), "sin");
                    const char* caxis = j_str(j_obj_get(tr, "axis"), "y");
                    int cax = (caxis[0] == 'x') ? 0 : ((caxis[0] == 'z') ? 2 : 1);
                    float camp = (float)j_num(j_obj_get(tr, "amp"), 0.0);
                    float cfall = (float)j_num(j_obj_get(tr, "falloff"), 1.0);
                    float cfreq = (float)j_num(j_obj_get(tr, "freq"), 1.0);
                    float clag = (float)j_num(j_obj_get(tr, "lag"), 0.12);
                    float cph0 = (float)j_num(j_obj_get(tr, "phase"), 0.0);
                    float cbias = (float)j_num(j_obj_get(tr, "bias"), 0.0);
                    int is_set = (strcmp(mode, "set") == 0);
                    for (int ci = 0; ci < ndc; ++ci) {
                        if (strcmp(dchains[ci].name, cn) != 0) continue;
                        for (int si = 0; si < dchains[ci].count; ++si) {
                            char bname[64];
                            snprintf(bname, sizeof(bname), "%s_%d", cn, si);
                            float ang = 2.0f * (float)M_PI * (ph * cfreq + cph0 - (float)si * clag);
                            float val = cbias + camp * powf(cfall, (float)si) * eval_wave_fn(cwave, ang);
                            for (int b = 0; b < ndb; ++b) {
                                if (strcmp(dbones[b].name, bname) == 0) {
                                    if (is_set) dbones[b].rot[cax] = val;
                                    else dbones[b].rot[cax] += val;
                                    break;
                                }
                            }
                        }
                        break;
                    }
                    continue;
                }
                float* dst_ptr = NULL;
                if (strncmp(target, "bone:", 5) == 0) {
                    char buf[64];
                    snprintf(buf, sizeof(buf), "%s", target + 5);
                    char* dot1 = strchr(buf, '.');
                    char* dot2 = dot1 ? strchr(dot1 + 1, '.') : NULL;
                    if (dot1 && dot2) {
                        *dot1 = '\0'; *dot2 = '\0';
                        const char* bn = buf;
                        const char* field = dot1 + 1;
                        const char* axis = dot2 + 1;
                        int ax = (axis[0] == 'x') ? 0 : ((axis[0] == 'y') ? 1 : ((axis[0] == 'z') ? 2 : -1));
                        if (ax >= 0) {
                            for (int b = 0; b < ndb; ++b) {
                                if (strcmp(dbones[b].name, bn) == 0) {
                                    if (strcmp(field, "pos") == 0) dst_ptr = &dbones[b].pos[ax];
                                    else if (strcmp(field, "rot") == 0) dst_ptr = &dbones[b].rot[ax];
                                    else if (strcmp(field, "dir") == 0) { dbones[b].has_dir = 1; dst_ptr = &dbones[b].dir[ax]; }
                                    break;
                                }
                            }
                        }
                    }
                } else if (strncmp(target, "joint:", 6) == 0) {
                    char buf[64];
                    snprintf(buf, sizeof(buf), "%s", target + 6);
                    char* dot = strchr(buf, '.');
                    if (dot) {
                        *dot = '\0';
                        int ax = (dot[1] == 'x') ? 0 : ((dot[1] == 'y') ? 1 : ((dot[1] == 'z') ? 2 : -1));
                        if (ax >= 0) {
                            for (int j = 0; j < ndj; ++j) {
                                if (strcmp(djoints[j].name, buf) == 0) { dst_ptr = &djoints[j].pos[ax]; break; }
                            }
                        }
                    }
                } else if (strncmp(target, "scalar:", 7) == 0) {
                    const char* sn = target + 7;
                    for (int s = 0; s < nds; ++s) {
                        if (strcmp(dscalars[s].name, sn) == 0) { dst_ptr = &dscalars[s].val; break; }
                    }
                }

                if (dst_ptr) {
                    if (strcmp(mode, "set") == 0) *dst_ptr = val;
                    else *dst_ptr += val;
                }
            }
        }

        // Helper lambda-style macro to find a bone index by name
        #define FIND_DBONE(nm) ({ int _idx = -1; for (int _k = 0; _k < ndb; ++_k) { if (strcmp(dbones[_k].name, (nm)) == 0) { _idx = _k; break; } } _idx; })

        // Optional declarative locomotion / action preset ("motion": {preset, stride, step_height, arm_swing, arm_bend, torso_twist, lean_fwd, attack, foot_offset, hand_offset})
        const JVal* motion = j_obj_get(spec, "motion");
        if (!motion) motion = j_obj_get(bp, "motion");
        int has_motion = (motion && motion->type == J_OBJ);

        // Snapshot rest pose before motion offsets so IK uses exact rest bone lengths & proportions
        DeclBone rest_bones[FF_MAX_BONES];
        if (has_motion || j_obj_get(spec, "ik")) {
            memcpy(rest_bones, dbones, (size_t)ndb * sizeof(DeclBone));
            for (int pass = 0; pass < ndb; ++pass) {
                int prog = 0;
                for (int b = 0; b < ndb; ++b) {
                    DeclBone* rb = &rest_bones[b];
                    if (rb->resolved) continue;
                    int p_idx = -1;
                    if (rb->parent[0] && strcmp(rb->parent, "world") != 0) {
                        for (int k = 0; k < ndb; ++k) if (strcmp(rest_bones[k].name, rb->parent) == 0) { p_idx = k; break; }
                        if (p_idx >= 0 && !rest_bones[p_idx].resolved) continue;
                    }
                    float bc[9];
                    if (rb->has_dir) basis_from_dir(rb->dir, bc);
                    else {
                        float rxm[9], rym[9], rzm[9], tmp[9];
                        rot_x(rb->rot[0], rxm); yaw_basis(rb->rot[1], rym); rot_z(rb->rot[2], rzm);
                        mul3(rxm, rym, tmp); mul3(tmp, rzm, bc);
                    }
                    if (p_idx >= 0) {
                        const DeclBone* pb = &rest_bones[p_idx];
                        for (int r = 0; r < 3; ++r)
                            rb->w_orig[r] = pb->w_orig[r] + pb->w_basis[0*3+r]*rb->pos[0] + pb->w_basis[1*3+r]*rb->pos[1] + pb->w_basis[2*3+r]*rb->pos[2];
                        mul3(bc, pb->w_basis, rb->w_basis);
                    } else {
                        memcpy(rb->w_orig, rb->pos, 12);
                        memcpy(rb->w_basis, bc, 36);
                    }
                    rb->resolved = 1; prog = 1;
                }
                if (!prog) break;
            }
        }

        typedef struct {
            int root_idx;
            int mid_idx;
            float end_local[3];
            float target_w[3];
            float pole_w[3];
        } IKTask;
        IKTask ik_tasks[16];
        int n_ik = 0;
        int feet[2]={-1,-1}, pelvis=-1, preset_tasks=0;
        float toe_pitch[2]={0};
        int weap_world_idx = -1;
        float weap_world_dir[3] = {0.0f, 0.0f, 1.0f};
        float weap_world_roll = 0.0f;

        if (has_motion) {
            const char* preset = j_str(j_obj_get(motion, "preset"), "biped_heavy");
            int is_agile = (strcmp(preset, "biped_agile") == 0);
            int is_caster = (strcmp(preset, "biped_caster") == 0);
            float stride = (float)j_num(j_obj_get(motion, "stride"), is_agile ? 0.42 : (is_caster ? 0.28 : 0.34));
            float step_h = (float)j_num(j_obj_get(motion, "step_height"), is_agile ? 0.19 : (is_caster ? 0.13 : 0.16));
            float arm_sw = (float)j_num(j_obj_get(motion, "arm_swing"), is_agile ? 0.48 : (is_caster ? 0.26 : 0.38));
            float arm_bend = (float)j_num(j_obj_get(motion, "arm_bend"), 0.42);
            float twist = (float)j_num(j_obj_get(motion, "torso_twist"), is_agile ? 0.26 : 0.22);
            float lean_fwd = (float)j_num(j_obj_get(motion, "lean_fwd"), is_agile ? 0.14 : 0.12);
            const char* atk_style = j_str(j_obj_get(motion, "attack"), "heavy_cleave");
            const char* weapon_type = j_str(j_obj_get(motion, "weapon"), "none");
            const char* weapon_bone = j_str(j_obj_get(motion, "weapon_bone"), "weapon");
            float carry_lift=(float)j_num(j_obj_get(motion,"carry_lift"),0);
            int has_gs = (strcmp(weapon_type, "greatsword") == 0);
            int has_thg = (strcmp(weapon_type, "twohand_guard") == 0);
            int bow = !strcmp(weapon_type,"bow"), staff = !strcmp(weapon_type,"staff");

            const JVal* foff_v = j_obj_get(motion, "foot_offset");
            float l_foot_off[3] = {
                (float)j_num(j_arr_get(foff_v, 0), 0.0),
                (float)j_num(j_arr_get(foff_v, 1), -0.30),
                (float)j_num(j_arr_get(foff_v, 2), 0.0)
            };
            float r_foot_off[3] = { -l_foot_off[0], l_foot_off[1], l_foot_off[2] };

            const JVal* hoff_v = j_obj_get(motion, "hand_offset");
            float l_hand_off[3] = {
                (float)j_num(j_arr_get(hoff_v, 0), -0.08),
                (float)j_num(j_arr_get(hoff_v, 1), -0.34),
                (float)j_num(j_arr_get(hoff_v, 2), 0.10)
            };
            float r_hand_off[3] = { -l_hand_off[0], l_hand_off[1], l_hand_off[2] };

            int i_hips = FIND_DBONE("hips");
            int i_chest = FIND_DBONE("chest");
            int i_head = FIND_DBONE("head");
            int i_tail = FIND_DBONE("tail");
            int i_lwing = FIND_DBONE("l_wing"), i_rwing = FIND_DBONE("r_wing");
            int i_crown = FIND_DBONE("crown");
            int i_weap = FIND_DBONE(weapon_bone);
            int i_lhip = FIND_DBONE("l_hip"), i_lknee = FIND_DBONE("l_knee");
            int i_rhip = FIND_DBONE("r_hip"), i_rknee = FIND_DBONE("r_knee");
            int i_lsh = FIND_DBONE("l_shoulder"), i_lelb = FIND_DBONE("l_elbow");
            int i_rsh = FIND_DBONE("r_shoulder"), i_relb = FIND_DBONE("r_elbow");

            if (j_bool(j_obj_get(motion,"plant_feet"),0)) {
                pelvis=FIND_DBONE("hips");
                feet[0]=FIND_DBONE("l_foot");
                feet[1]=FIND_DBONE("r_foot");
                if (feet[0]>=0 && !strcmp(dbones[feet[0]].parent,"l_knee"))
                    memcpy(l_foot_off,dbones[feet[0]].pos,sizeof(l_foot_off));
                else feet[0]=-1;
                if (feet[1]>=0 && !strcmp(dbones[feet[1]].parent,"r_knee"))
                    memcpy(r_foot_off,dbones[feet[1]].pos,sizeof(r_foot_off));
                else feet[1]=-1;
            }

            float lf_rest[3] = {0}, rf_rest[3] = {0}, lh_rest[3] = {0}, rh_rest[3] = {0};
            if (i_lknee >= 0) ff_basis_apply_vec(rest_bones[i_lknee].w_basis, l_foot_off, rest_bones[i_lknee].w_orig, lf_rest);
            if (i_rknee >= 0) ff_basis_apply_vec(rest_bones[i_rknee].w_basis, r_foot_off, rest_bones[i_rknee].w_orig, rf_rest);
            if (i_lelb >= 0) ff_basis_apply_vec(rest_bones[i_lelb].w_basis, l_hand_off, rest_bones[i_lelb].w_orig, lh_rest);
            if (i_relb >= 0) ff_basis_apply_vec(rest_bones[i_relb].w_basis, r_hand_off, rest_bones[i_relb].w_orig, rh_rest);

            int is_walk = (anim && strcmp(anim, "walk") == 0);
            int is_atk = (anim && strcmp(anim, "attack") == 0);
            float t_ang = 2.0f * (float)M_PI * ph;
            float s1 = sinf(t_ang), c1 = cosf(t_ang);
            float c2 = cosf(2.0f * t_ang);

            // A bow or staff is built along local Y. Keep it upright as the
            // elbow turns, with its origin still following the solved grip.
            if (bow || staff) {
                weap_world_idx=i_weap;
                weap_world_roll=(bow ? .42f : .32f)+.035f*s1;
                weap_world_dir[1]=-.045f;
            }
            if (i_crown >= 0) {
                dbones[i_crown].pos[1] += 0.022f * s1;
                dbones[i_crown].rot[1] += 0.35f * s1;
            }

            if (is_walk) {
                // Grounded weight shift: hips drop at heel-strike (c2=+1), rise at passing (c2=-1), sway over stance foot (s1)
                // Phase convention: ph=0 => Left leg MAX FORWARD (+c1), Right leg MAX BACK (-c1)
                // Contralateral coordination: Left hip fwd (+yaw), Right shoulder & Right arm fwd (-chest yaw, +r_arm)
                if (i_hips >= 0) {
                    dbones[i_hips].pos[0] += -0.055f * s1;
                    dbones[i_hips].pos[1] += -0.025f - 0.032f * c2;
                    dbones[i_hips].rot[1] += twist * 0.55f * c1;
                    dbones[i_hips].rot[2] += 0.060f * s1;
                }
                if (i_chest >= 0) {
                    dbones[i_chest].rot[0] += lean_fwd + 0.045f * c2;
                    dbones[i_chest].rot[1] += -twist * 1.15f * c1;
                    dbones[i_chest].rot[2] += -0.050f * s1;
                }
                if (i_head >= 0) {
                    dbones[i_head].rot[0] += -lean_fwd * 0.55f - 0.03f * c2;
                    dbones[i_head].rot[1] += twist * 0.65f * c1;
                }
                if (i_tail >= 0) {
                    dbones[i_tail].rot[1] += 0.34f * cosf(t_ang - 0.5f);
                }
                if (i_lwing >= 0) {
                    dbones[i_lwing].rot[1] += -0.10f * c1;
                    dbones[i_lwing].rot[2] += 0.14f * s1;
                }
                if (i_rwing >= 0) {
                    dbones[i_rwing].rot[1] += 0.10f * c1;
                    dbones[i_rwing].rot[2] += -0.14f * s1;
                }

                // True stance/swing foot trajectories: stance locked strictly at rest y, swing lifts parabolically
                float lf_t[3] = {lf_rest[0], lf_rest[1], lf_rest[2]};
                float rf_t[3] = {rf_rest[0], rf_rest[1], rf_rest[2]};
                for (int leg = 0; leg < 2; ++leg) {
                    float lp = fmodf(ph + (leg ? 0.5f : 0.0f), 1.0f);
                    float* ft = leg ? rf_t : lf_t;
                    if (lp < 0.5f) {
                        // Stance: foot planted on ground moving from +stride/2 to -stride/2
                        float u = lp / 0.5f;
                        ft[2] += stride * (0.5f - u);
                    } else {
                        // Swing: smooth lift & advance from -stride/2 to +stride/2
                        float u = (lp - 0.5f) / 0.5f;
                        float su = u * u * (3.0f - 2.0f * u);
                        ft[2] += stride * (-0.5f + su);
                        float lift=sinf(u*(float)M_PI);
                        ft[1] += step_h * lift;
                        toe_pitch[leg]=-.23f*sinf(2*u*(float)M_PI)*lift;
                    }
                }
                if (i_lhip >= 0 && i_lknee >= 0 && n_ik < 16) {
                    IKTask* tk = &ik_tasks[n_ik++];
                    tk->root_idx = i_lhip; tk->mid_idx = i_lknee;
                    memcpy(tk->end_local, l_foot_off, 12); memcpy(tk->target_w, lf_t, 12);
                    tk->pole_w[0] = -0.18f; tk->pole_w[1] = 0.05f; tk->pole_w[2] = 1.0f;
                }
                if (i_rhip >= 0 && i_rknee >= 0 && n_ik < 16) {
                    IKTask* tk = &ik_tasks[n_ik++];
                    tk->root_idx = i_rhip; tk->mid_idx = i_rknee;
                    memcpy(tk->end_local, r_foot_off, 12); memcpy(tk->target_w, rf_t, 12);
                    tk->pole_w[0] = 0.18f; tk->pole_w[1] = 0.05f; tk->pole_w[2] = 1.0f;
                }

                // Contralateral 3D arm swing: Left leg fwd (+c1) => Left arm BACK (-cos), Right arm FWD (+cos)
                float l_arm_s = -cosf(t_ang - 0.15f);
                float r_arm_s =  cosf(t_ang - 0.15f);
                float lh_t[3] = {
                    lh_rest[0] + (has_thg ? 0.06f : -0.04f) + (has_thg ? 0.02f : 0.05f) * l_arm_s,
                    lh_rest[1] + (has_thg ? 0.12f : 0.10f) * arm_bend + (has_thg ? 0.04f : 0.11f) * fmaxf(0.0f, l_arm_s) + 0.04f * fmaxf(0.0f, -l_arm_s),
                    lh_rest[2] + (has_thg ? 0.16f : 0.10f) * arm_bend + (has_thg ? arm_sw * 0.30f : arm_sw) * l_arm_s
                };
                float rh_t[3] = {
                    rh_rest[0] + (has_gs ? 0.10f : (has_thg ? -0.02f : 0.04f)) - (has_gs || has_thg ? 0.03f : 0.05f) * r_arm_s,
                    rh_rest[1] + (has_gs ? 0.02f : (has_thg ? 0.10f : 0.10f)) * arm_bend + (has_gs || has_thg ? 0.04f : 0.11f) * fmaxf(0.0f, r_arm_s) + 0.04f * fmaxf(0.0f, -r_arm_s),
                    rh_rest[2] + (has_gs ? 0.02f : (has_thg ? 0.16f : 0.10f)) * arm_bend + (has_gs ? arm_sw * 0.45f : (has_thg ? arm_sw * 0.30f : arm_sw)) * r_arm_s
                };
                if (has_gs && i_weap >= 0) {
                    float lag_s = cosf(t_ang - 0.55f);
                    weap_world_idx = i_weap;
                    weap_world_dir[0] = 0.64f;
                    weap_world_dir[1] = carry_lift - 0.34f + 0.08f * lag_s;
                    weap_world_dir[2] = 0.42f + 0.36f * lag_s;
                    weap_world_roll = 0.32f;
                } else if (has_thg && i_weap >= 0) {
                    float lag_s = cosf(t_ang - 0.55f);
                    weap_world_idx = i_weap;
                    weap_world_dir[0] = 0.48f;
                    weap_world_dir[1] = carry_lift + 0.54f + 0.06f * lag_s;
                    weap_world_dir[2] = 0.28f + 0.14f * lag_s;
                    weap_world_roll = 0.22f;
                }
                if (i_lsh >= 0 && i_lelb >= 0 && n_ik < 16) {
                    IKTask* tk = &ik_tasks[n_ik++];
                    tk->root_idx = i_lsh; tk->mid_idx = i_lelb;
                    memcpy(tk->end_local, l_hand_off, 12); memcpy(tk->target_w, lh_t, 12);
                    tk->pole_w[0] = -0.65f; tk->pole_w[1] = -0.10f; tk->pole_w[2] = -0.75f;
                }
                if (i_rsh >= 0 && i_relb >= 0 && n_ik < 16) {
                    IKTask* tk = &ik_tasks[n_ik++];
                    tk->root_idx = i_rsh; tk->mid_idx = i_relb;
                    memcpy(tk->end_local, r_hand_off, 12); memcpy(tk->target_w, rh_t, 12);
                    tk->pole_w[0] = 0.65f; tk->pole_w[1] = -0.10f; tk->pole_w[2] = -0.75f;
                }
            } else if (is_atk) {
                // 3-beat staging: 0..0.38 anticipation coil -> 0.38..0.68 explosive cleave -> 0.68..1.0 recoil recovery
                int dual = (strcmp(atk_style, "dual_slam") == 0);
                float wind = 0.0f, strike = 0.0f;
                if (ph < 0.38f) {
                    float u = ph / 0.38f;
                    wind = u * u * (3.0f - 2.0f * u);
                } else if (ph < 0.68f) {
                    float u = (ph - 0.38f) / 0.30f;
                    float ease = sinf(u * (float)M_PI * 0.5f);
                    wind = 1.0f - ease;
                    strike = ease;
                } else {
                    float u = (ph - 0.68f) / 0.32f;
                    float rem = 1.0f - (u * u * (3.0f - 2.0f * u));
                    strike = rem;
                }
                int draw=bow && !strcmp(atk_style,"draw");
                int cast=staff && !strcmp(atk_style,"cast");
                // Keep the sight line stable while the bow arm extends.
                if (draw || cast) {
                    float turn=draw ? -.65f*(wind+strike) : .20f*wind-.30f*strike;
                    if (i_hips>=0) {
                        dbones[i_hips].rot[1]+=.35f*turn;
                        dbones[i_hips].pos[1]-=.026f*(wind+strike);
                    }
                    if (i_chest>=0) {
                        dbones[i_chest].rot[1]+=.65f*turn;
                        dbones[i_chest].rot[0]+=cast ? .08f*wind-.10f*strike : 0;
                    }
                    if (i_head>=0) dbones[i_head].rot[1]-=.95f*turn;
                } else {
                    // Yaw convention: +rot[1] pulls right shoulder BACK (coil); -rot[1] whips right shoulder FORWARD-LEFT (cleave)
                    if (i_hips >= 0) {
                        dbones[i_hips].pos[1] += 0.03f * wind - 0.07f * strike;
                        dbones[i_hips].pos[2] += -0.08f * wind + 0.14f * strike;
                        dbones[i_hips].rot[1] += dual ? 0.0f : (0.30f * wind - 0.36f * strike);
                    }
                    if (i_chest >= 0) {
                        dbones[i_chest].rot[0] += -0.24f * wind + 0.34f * strike;
                        dbones[i_chest].rot[1] += dual ? 0.0f : (0.38f * wind - 0.48f * strike);
                    }
                    if (i_head >= 0) {
                        dbones[i_head].rot[0] += 0.14f * wind - 0.16f * strike;
                        dbones[i_head].rot[1] += dual ? 0.0f : (-0.20f * wind + 0.25f * strike);
                    }
                }
                if (i_tail >= 0) {
                    dbones[i_tail].rot[1] += 0.45f * (strike - wind);
                }
                if (i_lwing >= 0) {
                    dbones[i_lwing].rot[1] += -0.34f * wind + 0.22f * strike;
                    dbones[i_lwing].rot[2] += 0.26f * wind - 0.18f * strike;
                }
                if (i_rwing >= 0) {
                    dbones[i_rwing].rot[1] += 0.34f * wind - 0.22f * strike;
                    dbones[i_rwing].rot[2] += -0.26f * wind + 0.18f * strike;
                }
                // Plant feet firmly with wide combat stance during attack
                if (i_lhip >= 0 && i_lknee >= 0 && n_ik < 16) {
                    IKTask* tk = &ik_tasks[n_ik++];
                    tk->root_idx = i_lhip; tk->mid_idx = i_lknee;
                    memcpy(tk->end_local, l_foot_off, 12);
                    tk->target_w[0] = lf_rest[0] - (draw || cast ? 0 : 0.04f * strike);
                    tk->target_w[1] = lf_rest[1];
                    tk->target_w[2] = lf_rest[2] + (draw || cast ? 0 : 0.12f * strike);
                    tk->pole_w[0] = -0.20f; tk->pole_w[1] = 0.05f; tk->pole_w[2] = 1.0f;
                }
                if (i_rhip >= 0 && i_rknee >= 0 && n_ik < 16) {
                    IKTask* tk = &ik_tasks[n_ik++];
                    tk->root_idx = i_rhip; tk->mid_idx = i_rknee;
                    memcpy(tk->end_local, r_foot_off, 12);
                    tk->target_w[0] = rf_rest[0] + (draw || cast ? 0 : 0.04f * strike);
                    tk->target_w[1] = rf_rest[1];
                    tk->target_w[2] = rf_rest[2] - (draw || cast ? 0 : 0.10f * wind);
                    tk->pole_w[0] = 0.20f; tk->pole_w[1] = 0.05f; tk->pole_w[2] = 1.0f;
                }
                // Dynamic coiled-elbow -> whip-extension hand arcs
                float lh_t[3], rh_t[3];
                float r_pole[3] = {0.80f, 0.20f * wind, -0.60f};
                if (draw || cast) {
                    // Work in arm lengths so small and tall bipeds can share the action.
                    float reach=ff_vec3_len(r_hand_off)+(i_relb>=0 ? ff_vec3_len(rest_bones[i_relb].pos) : 0);
                    float lift=wind+strike;
                    float shoulder=i_rsh>=0 ? rest_bones[i_rsh].w_orig[1] : rh_rest[1]+reach;
                    float stance=draw ? -.23f*reach : rh_rest[0]+.14f*reach;
                    rh_t[0]=rh_rest[0]+(stance-rh_rest[0])*lift;
                    rh_t[1]=rh_rest[1]+(shoulder-rh_rest[1])*lift+reach*(draw ? .02f*lift : .24f*wind-.19f*strike);
                    rh_t[2]=rh_rest[2]+reach*(draw ? .96f*wind+1.10f*strike : -.22f*wind+.88f*strike);
                    lh_t[0]=lh_rest[0]+((draw ? -.32f*reach : lh_rest[0]*.83f)-lh_rest[0])*lift;
                    lh_t[1]=lh_rest[1]+(shoulder-lh_rest[1])*lift-.14f*reach*strike;
                    lh_t[2]=lh_rest[2]+reach*(draw ? .35f*wind+.19f*strike : .60f*wind+.88f*strike);
                    weap_world_roll*=1-.84f*lift;
                    weap_world_dir[1]+=draw ? .045f*lift : .48f*wind-.82f*strike;
                } else if (dual) {
                    lh_t[0] = lh_rest[0] - 0.12f * wind + 0.06f * strike;
                    lh_t[1] = lh_rest[1] + 0.62f * wind - 0.10f * strike;
                    lh_t[2] = lh_rest[2] - 0.18f * wind + 0.44f * strike;
                    rh_t[0] = rh_rest[0] + 0.12f * wind - 0.06f * strike;
                    rh_t[1] = rh_rest[1] + 0.62f * wind - 0.10f * strike;
                    rh_t[2] = rh_rest[2] - 0.18f * wind + 0.44f * strike;
                } else if (has_gs || has_thg) {
                    // Boss greatsword / twohand_guard overhead-to-cross-body cleave with world-space blade aim & Bezier arc
                    float p_idle[3] = { rh_rest[0] + (has_thg ? -0.02f : 0.08f), rh_rest[1] + (has_thg ? 0.10f : 0.04f) * arm_bend, rh_rest[2] + (has_thg ? 0.18f : 0.08f) * arm_bend };
                    float p_high[3] = { rh_rest[0] + 0.22f, rh_rest[1] + 0.68f, rh_rest[2] - 0.12f };
                    float p_mid[3]  = { rh_rest[0] + 0.10f, rh_rest[1] + 0.36f, rh_rest[2] + 0.62f };
                    float p_low[3]  = { rh_rest[0] - 0.68f, rh_rest[1] - 0.04f, rh_rest[2] + 0.38f };
                    float d_idle[3] = { has_thg ? 0.46f : 0.68f, carry_lift + (has_thg ? 0.58f : -0.26f), has_thg ? 0.26f : 0.68f };
                    float d_high[3] = { 0.42f,  0.88f, -0.22f };
                    float d_mid[3]  = { 0.08f,  0.22f,  0.97f };
                    float d_low[3]  = {-0.80f, -0.28f,  0.52f };
                    if (ph < 0.38f) {
                        float u = wind;
                        for (int k = 0; k < 3; ++k) {
                            rh_t[k] = p_idle[k] + (p_high[k] - p_idle[k]) * u;
                            weap_world_dir[k] = d_idle[k] + (d_high[k] - d_idle[k]) * u;
                        }
                        r_pole[0] = 0.65f - 0.15f * u;
                        r_pole[1] = -0.10f - 0.15f * u;
                        r_pole[2] = -0.75f + 1.55f * u;
                        weap_world_roll = 0.35f * (1.0f - u);
                    } else if (ph < 0.68f) {
                        float u = (ph - 0.38f) / 0.30f;
                        float e = sinf(u * (float)M_PI * 0.5f);
                        float om = 1.0f - e;
                        for (int k = 0; k < 3; ++k) {
                            rh_t[k] = om*om*p_high[k] + 2.0f*om*e*p_mid[k] + e*e*p_low[k];
                            weap_world_dir[k] = om*om*d_high[k] + 2.0f*om*e*d_mid[k] + e*e*d_low[k];
                        }
                        r_pole[0] = 0.50f + 0.15f * e;
                        r_pole[1] = -0.25f + 0.05f * e;
                        r_pole[2] = 0.80f - 1.30f * e;
                        weap_world_roll = -0.55f * e;
                    } else {
                        float u = (ph - 0.68f) / 0.32f;
                        float su = u * u * (3.0f - 2.0f * u);
                        for (int k = 0; k < 3; ++k) {
                            rh_t[k] = p_low[k] + (p_idle[k] - p_low[k]) * su;
                            weap_world_dir[k] = d_low[k] + (d_idle[k] - d_low[k]) * su;
                        }
                        r_pole[0] = 0.65f;
                        r_pole[1] = -0.20f + 0.10f * su;
                        r_pole[2] = -0.50f - 0.25f * su;
                        weap_world_roll = -0.55f * (1.0f - su) + 0.35f * su;
                    }
                    if (i_weap >= 0) weap_world_idx = i_weap;
                    // Left mutated claw guards forward during wind-up, sweeps wide back for counter-balance on cleave
                    lh_t[0] = lh_rest[0] + 0.12f * wind - 0.26f * strike;
                    lh_t[1] = lh_rest[1] + 0.24f * wind + 0.14f * strike;
                    lh_t[2] = lh_rest[2] + 0.28f * wind - 0.22f * strike;
                } else {
                    // Right arm heavy diagonal cleave; left arm guards & counter-balances
                    rh_t[0] = rh_rest[0] + 0.22f * wind - 0.46f * strike;
                    rh_t[1] = rh_rest[1] + 0.64f * wind + 0.08f * strike;
                    rh_t[2] = rh_rest[2] - 0.22f * wind + 0.50f * strike;
                    lh_t[0] = lh_rest[0] + 0.08f * wind - 0.14f * strike;
                    lh_t[1] = lh_rest[1] + 0.22f * wind + 0.12f * strike;
                    lh_t[2] = lh_rest[2] + 0.24f * wind - 0.14f * strike;
                }
                if (i_lsh >= 0 && i_lelb >= 0 && n_ik < 16) {
                    IKTask* tk = &ik_tasks[n_ik++];
                    tk->root_idx = i_lsh; tk->mid_idx = i_lelb;
                    memcpy(tk->end_local, l_hand_off, 12); memcpy(tk->target_w, lh_t, 12);
                    tk->pole_w[0] = -0.80f; tk->pole_w[1] = 0.15f * wind; tk->pole_w[2] = -0.60f;
                }
                if (i_rsh >= 0 && i_relb >= 0 && n_ik < 16) {
                    IKTask* tk = &ik_tasks[n_ik++];
                    tk->root_idx = i_rsh; tk->mid_idx = i_relb;
                    memcpy(tk->end_local, r_hand_off, 12); memcpy(tk->target_w, rh_t, 12);
                    memcpy(tk->pole_w, r_pole, 12);
                }
            } else {
                // Organic idle: breathing torso + grounded feet + relaxed bent elbows with delayed breathing sway
                if (i_hips >= 0) {
                    dbones[i_hips].pos[1] += -0.015f + 0.022f * s1;
                    dbones[i_hips].rot[2] += 0.025f * c1;
                }
                if (i_chest >= 0) {
                    dbones[i_chest].rot[0] += 0.045f * sinf(t_ang - 0.35f);
                    dbones[i_chest].rot[1] += 0.045f * c1;
                }
                if (i_head >= 0) {
                    dbones[i_head].rot[1] += -0.055f * c1;
                }
                if (i_tail >= 0) {
                    dbones[i_tail].rot[1] += 0.24f * sinf(t_ang - 0.4f);
                }
                if (i_lwing >= 0) {
                    dbones[i_lwing].rot[2] += 0.10f * sinf(t_ang - 0.5f);
                }
                if (i_rwing >= 0) {
                    dbones[i_rwing].rot[2] += -0.10f * sinf(t_ang - 0.5f);
                }
                if (i_lhip >= 0 && i_lknee >= 0 && n_ik < 16) {
                    IKTask* tk = &ik_tasks[n_ik++];
                    tk->root_idx = i_lhip; tk->mid_idx = i_lknee;
                    memcpy(tk->end_local, l_foot_off, 12); memcpy(tk->target_w, lf_rest, 12);
                    tk->pole_w[0] = -0.18f; tk->pole_w[1] = 0.05f; tk->pole_w[2] = 1.0f;
                }
                if (i_rhip >= 0 && i_rknee >= 0 && n_ik < 16) {
                    IKTask* tk = &ik_tasks[n_ik++];
                    tk->root_idx = i_rhip; tk->mid_idx = i_rknee;
                    memcpy(tk->end_local, r_foot_off, 12); memcpy(tk->target_w, rf_rest, 12);
                    tk->pole_w[0] = 0.18f; tk->pole_w[1] = 0.05f; tk->pole_w[2] = 1.0f;
                }
                float arm_lag = sinf(t_ang - 0.6f);
                float lh_t[3] = {
                    lh_rest[0] + (has_thg ? 0.06f : -0.04f) - 0.020f * arm_lag,
                    lh_rest[1] + (has_thg ? 0.12f : 0.12f) * arm_bend + 0.030f * arm_lag,
                    lh_rest[2] + (has_thg ? 0.18f : 0.11f) * arm_bend + 0.020f * c1
                };
                float rh_t[3] = {
                    rh_rest[0] + (has_gs ? 0.08f : (has_thg ? -0.02f : 0.04f)) + 0.020f * arm_lag,
                    rh_rest[1] + (has_gs ? 0.04f : (has_thg ? 0.10f : 0.12f)) * arm_bend + 0.025f * arm_lag,
                    rh_rest[2] + (has_gs ? 0.08f : (has_thg ? 0.18f : 0.11f)) * arm_bend - 0.015f * c1
                };
                if (has_gs && i_weap >= 0) {
                    weap_world_idx = i_weap;
                    weap_world_dir[0] = 0.68f;
                    weap_world_dir[1] = carry_lift - 0.26f + 0.06f * arm_lag;
                    weap_world_dir[2] = 0.68f;
                    weap_world_roll = 0.35f;
                } else if (has_thg && i_weap >= 0) {
                    weap_world_idx = i_weap;
                    weap_world_dir[0] = 0.46f;
                    weap_world_dir[1] = carry_lift + 0.58f + 0.05f * arm_lag;
                    weap_world_dir[2] = 0.26f;
                    weap_world_roll = 0.22f;
                }
                if (i_lsh >= 0 && i_lelb >= 0 && n_ik < 16) {
                    IKTask* tk = &ik_tasks[n_ik++];
                    tk->root_idx = i_lsh; tk->mid_idx = i_lelb;
                    memcpy(tk->end_local, l_hand_off, 12); memcpy(tk->target_w, lh_t, 12);
                    tk->pole_w[0] = -0.65f; tk->pole_w[1] = -0.10f; tk->pole_w[2] = -0.75f;
                }
                if (i_rsh >= 0 && i_relb >= 0 && n_ik < 16) {
                    IKTask* tk = &ik_tasks[n_ik++];
                    tk->root_idx = i_rsh; tk->mid_idx = i_relb;
                    memcpy(tk->end_local, r_hand_off, 12); memcpy(tk->target_w, rh_t, 12);
                    tk->pole_w[0] = 0.65f; tk->pole_w[1] = -0.10f; tk->pole_w[2] = -0.75f;
                }
            }
        }

        // Keep explicit IK targets in world space. Only adjust the
        // character hierarchy, leaving independent world props in place.
        preset_tasks=n_ik;
        // Optional explicit "ik" constraints array in skeleton: [{root, mid, end_offset, target, pole}]
        const JVal* ik_arr = j_obj_get(spec, "ik");
        if (ik_arr && ik_arr->type == J_ARR) {
            for (int ii = 0; ii < ik_arr->u.arr.count && n_ik < 16; ++ii) {
                const JVal* item = ik_arr->u.arr.items[ii];
                const char* rn = j_str(j_obj_get(item, "root"), "");
                const char* mn = j_str(j_obj_get(item, "mid"), "");
                int ri = FIND_DBONE(rn), mi = FIND_DBONE(mn);
                if (ri < 0 || mi < 0) continue;
                IKTask* tk = &ik_tasks[n_ik++];
                tk->root_idx = ri; tk->mid_idx = mi;
                const JVal* eo = j_obj_get(item, "end_offset");
                const JVal* tg = j_obj_get(item, "target");
                const JVal* pl = j_obj_get(item, "pole");
                for (int j = 0; j < 3; ++j) {
                    tk->end_local[j] = (float)j_num(j_arr_get(eo, j), j == 1 ? -0.3 : 0.0);
                    tk->target_w[j] = (float)j_num(j_arr_get(tg, j), 0.0);
                    tk->pole_w[j] = (float)j_num(j_arr_get(pl, j), j == 2 ? 1.0 : 0.0);
                }
            }
        }
        // Hierarchical FK resolution
        add_bone(out, "world", zero3, id3);
        for (int pass = 0; pass < ndb; ++pass) {
            int progress = 0;
            for (int b = 0; b < ndb; ++b) {
                DeclBone* db = &dbones[b];
                if (db->resolved) continue;
                int p_idx = -1;
                if (db->parent[0] && strcmp(db->parent, "world") != 0) {
                    for (int k = 0; k < ndb; ++k) {
                        if (strcmp(dbones[k].name, db->parent) == 0) { p_idx = k; break; }
                    }
                    if (p_idx >= 0 && !dbones[p_idx].resolved) continue;
                }

                float bc[9];
                if (db->has_dir) {
                    basis_from_dir(db->dir, bc);
                } else {
                    float rxm[9], rym[9], rzm[9], tmp[9];
                    rot_x(db->rot[0], rxm);
                    yaw_basis(db->rot[1], rym);
                    rot_z(db->rot[2], rzm);
                    mul3(rxm, rym, tmp);
                    mul3(tmp, rzm, bc);
                }

                if (p_idx >= 0) {
                    const DeclBone* pb = &dbones[p_idx];
                    // orig_w = orig_p + B_p^T * pos_c ; B_w = B_c * B_p
                    for (int r = 0; r < 3; ++r) {
                        db->w_orig[r] = pb->w_orig[r]
                            + pb->w_basis[0*3+r] * db->pos[0]
                            + pb->w_basis[1*3+r] * db->pos[1]
                            + pb->w_basis[2*3+r] * db->pos[2];
                    }
                    mul3(bc, pb->w_basis, db->w_basis);
                } else {
                    memcpy(db->w_orig, db->pos, 12);
                    memcpy(db->w_basis, bc, 36);
                }
                db->resolved = 1;
                progress = 1;
            }
            if (!progress) break;
        }

        if (pelvis>=0 && feet[0]>=0 && feet[1]>=0) {
            float lower=0;
            for (int i=0;i<preset_tasks;++i) {
                const IKTask* task=&ik_tasks[i];
                const DeclBone* thigh=&dbones[task->root_idx];
                const DeclBone* shin=&dbones[task->mid_idx];
                if (!thigh->resolved || !shin->resolved || strcmp(thigh->parent,"hips") ||
                    (strcmp(shin->name,"l_knee") && strcmp(shin->name,"r_knee"))) continue;
                // Match the reach limit used by ff_solve_2bone_ik.
                float reach=ff_vec3_len(shin->pos)+ff_vec3_len(task->end_local)-.005f;
                float delta[3];
                ff_vec3_sub(thigh->w_orig,task->target_w,delta);
                float vertical2=reach*reach-delta[0]*delta[0]-delta[2]*delta[2];
                if (vertical2>0) lower=fmaxf(lower,delta[1]-sqrtf(vertical2));
            }
            if (lower>0) {
                int follows[FF_MAX_BONES]={0};
                follows[pelvis]=1;
                for (int pass=0;pass<ndb;++pass) {
                    int changed=0;
                    for (int i=0;i<ndb;++i) {
                        if (follows[i] || !dbones[i].resolved) continue;
                        int parent=FIND_DBONE(dbones[i].parent);
                        if (parent>=0 && follows[parent]) { follows[i]=1; changed=1; }
                    }
                    if (!changed) break;
                }
                for (int i=0;i<ndb;++i) if (follows[i]) dbones[i].w_orig[1]-=lower;
                for (int i=0;i<preset_tasks;++i) {
                    const char* root=dbones[ik_tasks[i].root_idx].name;
                    if (follows[ik_tasks[i].root_idx] && (!strcmp(root,"l_shoulder") || !strcmp(root,"r_shoulder")))
                        ik_tasks[i].target_w[1]-=lower;
                }
            }
        }
        #undef FIND_DBONE

        // Solve 2-bone analytical IK tasks in world space
        int ik_dirty[FF_MAX_BONES];
        memset(ik_dirty, 0, sizeof(ik_dirty));
        for (int ti = 0; ti < n_ik; ++ti) {
            IKTask* tk = &ik_tasks[ti];
            DeclBone* rb = &dbones[tk->root_idx];
            DeclBone* mb = &dbones[tk->mid_idx];
            if (!rb->resolved || !mb->resolved) continue;
            float L1 = ff_vec3_len(mb->pos);
            float L2 = ff_vec3_len(tk->end_local);
            if (L1 < 1e-4f || L2 < 1e-4f) continue;

            float M[3];
            ff_solve_2bone_ik(rb->w_orig, tk->target_w, L1, L2, tk->pole_w, M);

            // Rotate root bone basis from current mid-segment direction to (M - A)
            float cur_v1[3], des_v1[3];
            ff_vec3_sub(mb->w_orig, rb->w_orig, cur_v1);
            ff_vec3_sub(M, rb->w_orig, des_v1);
            float rb_new[9];
            ff_rotate_basis_from_to(rb->w_basis, cur_v1, des_v1, rb_new);

            // Rotate mid bone basis by same delta first, then align end_local to (T - M)
            float mb_pre[9];
            ff_rotate_basis_from_to(mb->w_basis, cur_v1, des_v1, mb_pre);
            float cur_v2[3], zero_o[3] = {0, 0, 0}, des_v2[3];
            ff_basis_apply_vec(mb_pre, tk->end_local, zero_o, cur_v2);
            ff_vec3_sub(tk->target_w, M, des_v2);
            float mb_new[9];
            ff_rotate_basis_from_to(mb_pre, cur_v2, des_v2, mb_new);

            memcpy(rb->w_basis, rb_new, 36);
            memcpy(mb->w_orig, M, 12);
            memcpy(mb->w_basis, mb_new, 36);
            ik_dirty[tk->root_idx] = 1;
            ik_dirty[tk->mid_idx] = 1;
        }

        // Set the final grip before resolving weapon children (e.g. staff tip).
        float grip_basis[9];
        if (weap_world_idx>=0) {
            float aim[9],roll[9];
            basis_from_dir(weap_world_dir,aim);
            rot_z(weap_world_roll,roll);
            mul3(roll,aim,grip_basis);
            memcpy(dbones[weap_world_idx].w_basis,grip_basis,sizeof(grip_basis));
        }

        // Post-IK child-bone re-resolution (e.g. weapon attached to r_elbow inherits IK world transform)
        if (n_ik > 0) {
            for (int pass = 0; pass < ndb; ++pass) {
                int changed = 0;
                for (int b = 0; b < ndb; ++b) {
                    DeclBone* db = &dbones[b];
                    if (!db->resolved || ik_dirty[b]) continue;
                    if (!db->parent[0] || strcmp(db->parent, "world") == 0) continue;
                    int p_idx = -1;
                    for (int k = 0; k < ndb; ++k) {
                        if (strcmp(dbones[k].name, db->parent) == 0) { p_idx = k; break; }
                    }
                    if (p_idx < 0 || !ik_dirty[p_idx]) continue;
                    float bc[9];
                    if (db->has_dir) {
                        basis_from_dir(db->dir, bc);
                    } else {
                        float rxm[9], rym[9], rzm[9], tmp[9];
                        rot_x(db->rot[0], rxm);
                        yaw_basis(db->rot[1], rym);
                        rot_z(db->rot[2], rzm);
                        mul3(rxm, rym, tmp);
                        mul3(tmp, rzm, bc);
                    }
                    const DeclBone* pb = &dbones[p_idx];
                    for (int r = 0; r < 3; ++r) {
                        db->w_orig[r] = pb->w_orig[r]
                            + pb->w_basis[0*3+r] * db->pos[0]
                            + pb->w_basis[1*3+r] * db->pos[1]
                            + pb->w_basis[2*3+r] * db->pos[2];
                    }
                    if (b==weap_world_idx) memcpy(db->w_basis,grip_basis,sizeof(grip_basis));
                    else if (b==feet[0] || b==feet[1]) {
                        float pitch[9];
                        rot_x(toe_pitch[b==feet[1]],pitch);
                        mul3(bc,pitch,db->w_basis);
                    } else mul3(bc, pb->w_basis, db->w_basis);
                    ik_dirty[b] = 1;
                    changed = 1;
                }
                if (!changed) break;
            }
        }

        for (int b = 0; b < ndb; ++b) {
            if (!dbones[b].resolved) continue;
            add_bone(out, dbones[b].name, dbones[b].w_orig, dbones[b].w_basis);
            add_joint_v(out, dbones[b].name, dbones[b].w_orig);
        }

        // Resolve local/world joints
        for (int j = 0; j < ndj; ++j) {
            const DeclJoint* dj = &djoints[j];
            if (dj->parent[0] && strcmp(dj->parent, "world") != 0) {
                const FFBone* pb = ff_pose_find_bone(out, dj->parent);
                if (pb) {
                    float wpos[3];
                    for (int r = 0; r < 3; ++r) {
                        wpos[r] = pb->orig[r]
                            + pb->basis[0*3+r] * dj->pos[0]
                            + pb->basis[1*3+r] * dj->pos[1]
                            + pb->basis[2*3+r] * dj->pos[2];
                    }
                    add_joint_v(out, dj->name, wpos);
                    continue;
                }
            }
            add_joint_v(out, dj->name, dj->pos);
        }

        for (int s = 0; s < nds; ++s) add_scalar(out, dscalars[s].name, dscalars[s].val);

        // Combat bounds (supports optional bone-local hurtbox & attack_hitbox)
        const JVal* hb = j_obj_get(bp, "hurtbox");
        if (hb && hb->type == J_ARR && hb->u.arr.count >= 2) {
            const JVal* mn = hb->u.arr.items[0];
            const JVal* mx = hb->u.arr.items[1];
            out->has_hurtbox = 1;
            set_box(out->hurtbox,
                    (float)j_num(j_arr_get(mn, 0), -0.4), (float)j_num(j_arr_get(mn, 1), 0.0), (float)j_num(j_arr_get(mn, 2), -0.4),
                    (float)j_num(j_arr_get(mx, 0),  0.4), (float)j_num(j_arr_get(mx, 1), 1.2), (float)j_num(j_arr_get(mx, 2),  0.4));
        } else if (hb && hb->type == J_OBJ) {
            const JVal* box = j_obj_get(hb, "box");
            const JVal* mn = j_arr_get(box, 0);
            const JVal* mx = j_arr_get(box, 1);
            const char* bname = j_str(j_obj_get(hb, "bone"), j_str(j_obj_get(hb, "parent"), NULL));
            const FFBone* hb_bone = bname ? ff_pose_find_bone(out, bname) : NULL;
            out->has_hurtbox = 1;
            set_box_in_bone(out->hurtbox, hb_bone,
                            (float)j_num(j_arr_get(mn, 0), -0.4), (float)j_num(j_arr_get(mn, 1), 0.0), (float)j_num(j_arr_get(mn, 2), -0.4),
                            (float)j_num(j_arr_get(mx, 0),  0.4), (float)j_num(j_arr_get(mx, 1), 1.2), (float)j_num(j_arr_get(mx, 2),  0.4));
        } else {
            out->has_hurtbox = 1;
            set_box(out->hurtbox, -0.45f, 0.0f, -0.45f, 0.45f, 1.35f, 0.45f);
        }
        const JVal* ahb = j_obj_get(bp, "attack_hitbox");
        if (ahb && strcmp(anim ? anim : "", "attack") == 0) {
            const JVal* win = j_obj_get(ahb, "window");
            float t0 = (float)j_num(j_arr_get(win, 0), 0.35);
            float t1 = (float)j_num(j_arr_get(win, 1), 0.72);
            if (ph >= t0 && ph <= t1) {
                const JVal* box = j_obj_get(ahb, "box");
                const JVal* mn = j_arr_get(box, 0);
                const JVal* mx = j_arr_get(box, 1);
                const char* bname = j_str(j_obj_get(ahb, "bone"), j_str(j_obj_get(ahb, "parent"), NULL));
                const FFBone* ahb_bone = bname ? ff_pose_find_bone(out, bname) : NULL;
                out->has_weapon_hb = 1;
                out->sword_active = 1;
                set_box_in_bone(out->weapon_hb, ahb_bone,
                                (float)j_num(j_arr_get(mn, 0), -0.35), (float)j_num(j_arr_get(mn, 1), 0.2), (float)j_num(j_arr_get(mn, 2), 0.2),
                                (float)j_num(j_arr_get(mx, 0),  0.35), (float)j_num(j_arr_get(mx, 1), 1.2), (float)j_num(j_arr_get(mx, 2), 1.2));
            }
        }
        return;
    }

    // Static fallback
    add_bone(out, "world", zero3, id3);
}

const FFBone* ff_pose_find_bone(const FFPose* pose, const char* name) {
    if (!pose || !name) return NULL;
    for (int i = 0; i < pose->n_bones; ++i) {
        if (strcmp(pose->bones[i].name, name) == 0) return &pose->bones[i];
    }
    return NULL;
}

const FFJoint* ff_pose_find_joint(const FFPose* pose, const char* name) {
    if (!pose || !name) return NULL;
    for (int i = 0; i < pose->n_joints; ++i) {
        if (strcmp(pose->joints[i].name, name) == 0) return &pose->joints[i];
    }
    return NULL;
}

int ff_pose_find_scalar(const FFPose* pose, const char* name, float* out_val) {
    if (!pose || !name) return 0;
    for (int i = 0; i < pose->n_scalars; ++i) {
        if (strcmp(pose->scalars[i].name, name) == 0) {
            if (out_val) *out_val = pose->scalars[i].val;
            return 1;
        }
    }
    return 0;
}

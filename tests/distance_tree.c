// Differential check of the native query APIs. Run through distance_tree.mjs.
#include "ff_accel.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>

enum { N=8192, SIDE=16, PIXELS=64*48 };
typedef struct {
    float distance[N], depth[PIXELS];
    int32_t id[N], voxel_mat[SIDE*SIDE*SIDE], image_mat[PIXELS];
    uint8_t occupancy[SIDE*SIDE*SIDE], rgb[SIDE*SIDE*SIDE*3], rgba[PIXELS*4];
} Outputs;

static unsigned seed=71;
static float sample(void) {
    seed=1664525*seed+1013904223;
    return 2*(float)(seed>>8)/16777216.0f-1;
}

static void evaluate(const FFOp* ops, int n, const float* points, Outputs* out) {
    float lo[]={-8,-6,-5}, hi[]={8,6,5};
    ff_eval_batch(ops,n,points,N,out->distance,out->id,1);
    ff_sample_voxels(ops,n,lo,hi,SIDE,SIDE,SIDE,out->occupancy,out->voxel_mat,out->rgb);
    FFCam camera;
    float at[]={0,0,0}, cp[16];
    ff_cam_init(&camera,0,0,12,at,64,48,30);
    ff_cam_to_params(&camera,cp);
    ff_render_scene(ops,n,cp,lo,hi,0,1,1,1,1,out->rgba,out->depth,out->image_mat);
}

int main(void) {
    // A shared combat transform and a ground-lock shift surround all parts.
    FFOp ops[128]={
        {FF_OP_PUSH_TRANSFORM,0,0,0,{0,.15f,0,1,0,0,0,.8f,.6f,0,-.6f,.8f}},
        {FF_OP_PUSH_EULER,0,0,0,{0,.25f,0}},
        {FF_OP_SPHERE,1,0,0,{0,0,0,.79f}},
        {FF_OP_SPHERE,2,0,0,{0,0,0,.79f}},
        {FF_OP_UNION},
        {FF_OP_ELLIPSOID,3,0,0,{-3,1,0,2,.21f,.09f}},
        {FF_OP_TAPERED_CAPSULE,4,0,0,{-4,0,0,-2,1,0,.2f,.6f}},
        {FF_OP_SMIN,0,0,0,{.37f}},
        {FF_OP_ROUND_BOX,5,0,0,{-3,1,0,.2f,.3f,3,0}},
        {FF_OP_SUB},
        {FF_OP_UNION},
        {FF_OP_MEMBRANE_TRI,6,0,0,{1,1,0,2,3,-2,6,2,1,.01f}},
        {FF_OP_UNION},
        {FF_OP_PUSH_MIRROR_X},
        {FF_OP_PUSH_SCALE,0,0,0,{.7f}},
        {FF_OP_TORUS,7,0,0,{4,-2,0,1,.38f}},
        {FF_OP_SHELL,0,0,0,{.08f}},
        {FF_OP_POP_P,0,0,0,{.7f}},
        {FF_OP_POP_P},
        {FF_OP_UNION},
    };
    int n=20;
    for (int i=0;i<18;i++) {
        float a=i*.8f;
        ops[n++]=(FFOp){FF_OP_PUSH_TRANSFORM,0,0,0,
            {-6+i*.7f,-2.6f,0,cosf(a),sinf(a),0,-sinf(a),cosf(a),0,0,0,1}};
        ops[n++]=(FFOp){FF_OP_ROOF,8+i,0,0,{0,0,0,.9f,.09f,.4f,.12f,.32f}};
        ops[n++]=(FFOp){FF_OP_POP_P};
        ops[n++]=(FFOp){FF_OP_UNION};
    }
    ops[n++]=(FFOp){FF_OP_POP_P};
    ops[n++]=(FFOp){FF_OP_POP_P};

    static float pts[N*3];
    static Outputs ref, fast;
    for (int i=1;i<N;i++) {
        float radius=i%3==0 ? 2 : i%3==1 ? 8 : 64;
        for (int j=0;j<3;j++) pts[i*3+j]=sample()*radius;
    }
    setenv("FF_ACCEL","0",1);
    const FFOp* program=NULL;
    assert(!ff_distance_tree(ops,n,&program));
    evaluate(ops,n,pts,&ref);
    assert(ref.id[0]==1);
    unsetenv("FF_ACCEL");
    FFDistanceNode* tree=ff_distance_tree(ops,n,&program);
    assert(tree && program!=ops);
    free(tree);
    evaluate(ops,n,pts,&fast);
    assert(!memcmp(&ref,&fast,sizeof(ref)));
    ops[0].p[3]=2;  // Non-orthogonal matrices must not be culled.
    assert(!ff_distance_tree(ops,n,&program));
    puts("8192 distances and IDs, 4096 voxels, RGBA, depth and face IDs agree");
}

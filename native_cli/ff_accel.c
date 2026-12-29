#include "ff_accel.h"
#include "ff_bounds.h"
#include <stdlib.h>

// A surface AABB alone is NOT a distance bound. For example, the roof is
// evaluated as a maximum of planes and the ellipsoid uses an approximate SDF.
// Instead track a box enclosing {p : SDF(p) <= t} for *every* t >= 0:
//     box.lo - growth*t <= p <= box.hi + growth*t.
// This also allows safely skipping work on empty space far from a surface.
typedef struct {
    FFBounds box;
    float growth[3];
    int first, count;
} Range;

static int primitive_range(const FFOp* op, Range* r) {
    if (!ff_bounds(op,1,&r->box)) return 0;
    const float* p=op->p;
    for (int j=0;j<3;j++) r->growth[j]=1;
    switch (op->opcode) {
    case FF_OP_SPHERE: case FF_OP_ROUND_BOX: case FF_OP_CAPSULE:
    case FF_OP_TAPERED_CAPSULE: case FF_OP_CONE: case FF_OP_TORUS:
    case FF_OP_HEX_PRISM: case FF_OP_BLADE: case FF_OP_CAPE_SHEET:
    case FF_OP_AXE_HEAD: case FF_OP_MEMBRANE_TRI:
        return 1;
    case FF_OP_OCTAHEDRON:
        for (int j=0;j<3;j++) r->growth[j]=1.733f;
        return 1;
    case FF_OP_ELLIPSOID: {
        // k1 <= k0/min_radius so outside, d >= min_radius*(k0-1).
        float small=fminf(p[3],fminf(p[4],p[5]));
        for (int j=0;j<3;j++) {
            if (p[j+3]>=1e5f || small<1e-5f) return 0;
            r->growth[j]=p[j+3]/small;
        }
        return 1;
    }
    case FF_OP_ROOF:
        // y can extend by t below the base, increasing half-width by s*t.
        for (int j=0;j<=2;j+=2) {
            float s=(p[3+j]-p[6+j/2])/(2*p[4]);
            if (s<0 || s>1e4f) return 0;
            r->growth[j]=sqrtf(1+s*s)+s;
        }
        return 1;
    default: return 0;
    }
}

static void expand(Range* r, float amount) {
    for (int j=0;j<3;j++) {
        r->box.lo[j]-=amount*r->growth[j];
        r->box.hi[j]+=amount*r->growth[j];
    }
}

// Enclosing the union is conservative for all binary operations. Subtraction
// and intersection can keep the left bound, since their value is >= the left.
static void merge(Range* a, const Range* b) {
    for (int j=0;j<3;j++) {
        a->box.lo[j]=fminf(a->box.lo[j],b->box.lo[j]);
        a->box.hi[j]=fmaxf(a->box.hi[j],b->box.hi[j]);
        a->growth[j]=fmaxf(a->growth[j],b->growth[j]);
    }
}

static int leave_space(Range* r, const FFOp* push, const FFOp* pop) {
    const float* p=push->p;
    if (push->opcode==FF_OP_PUSH_SCALE) {
        if (!(p[0]>0) || pop->p[0]!=p[0]) return 0;
        // d_world = s*d_local: the expansion slope is unchanged.
        for (int j=0;j<3;j++) { r->box.lo[j]*=p[0]; r->box.hi[j]*=p[0]; }
        return 1;
    }
    if (pop->p[0]>0) return 0;
    if (push->opcode==FF_OP_PUSH_TRANSFORM) {
        // The compiler freezes rotations as orthonormal matrices. Reject
        // shears / arbitrary bases rather than treating them as rotations.
        Range src=*r;
        float span=1, slope=1;
        for (int j=0;j<3;j++) {
            span+=fmaxf(fabsf(src.box.lo[j]),fabsf(src.box.hi[j]));
            slope+=src.growth[j];
            for (int k=j;k<3;k++) {
                float dot=0;
                for (int m=0;m<3;m++) dot+=p[3+j*3+m]*p[3+k*3+m];
                if (fabsf(dot-(j==k))>1e-5f) return 0;
            }
        }
        for (int j=0;j<3;j++) {
            float pad=span*1e-4f;
            float lo=p[j]-pad, hi=p[j]+pad, g=slope*1e-4f;
            for (int k=0;k<3;k++) {
                float s=p[3+k*3+j];
                lo+=s*(s>=0 ? src.box.lo[k] : src.box.hi[k]);
                hi+=s*(s>=0 ? src.box.hi[k] : src.box.lo[k]);
                g+=fabsf(s)*src.growth[k];
            }
            r->box.lo[j]=lo; r->box.hi[j]=hi; r->growth[j]=g;
        }
        return 1;
    }
    if (push->opcode==FF_OP_PUSH_MIRROR_X) {
        float d=fmaxf(fabsf(r->box.lo[0]),fabsf(r->box.hi[0]));
        r->box.lo[0]=-d; r->box.hi[0]=d;
    } else if (push->opcode!=FF_OP_PUSH_EULER || p[3] || p[4] || p[5]) return 0;
    for (int j=0;j<3;j++) { r->box.lo[j]+=p[j]; r->box.hi[j]+=p[j]; }
    return 1;
}

// Split ONLY independent hard unions. A transform, modifier, smooth blend,
// or subtraction consumes the entire subexpression it encloses. The original
// contiguous bytecode for such an island remains intact, including op order.
static int ranges(const FFOp* ops, int n, Range* out, int* prefix) {
    struct { int op, base; } frames[15];
    struct { int start; Range r; } values[32];
    int sp=0,vp=0,len=0;
    for (int i=0;i<n;i++) {
        const FFOp* op=ops+i;
        int code=op->opcode;
        if ((code>=FF_OP_PUSH_MIRROR_X && code<=FF_OP_PUSH_EAVE_LIFT) || code==FF_OP_PUSH_SCALE) {
            if (sp==15) return 0;
            frames[sp].op=i; frames[sp++].base=vp;
            continue;
        }
        if (code==FF_OP_POP_P) {
            if (!sp || !vp) return 0;
            --sp;
            if (frames[sp].base!=vp-1) return 0;
            // A ground-lock shift or hit/death transform can enclose the
            // entire pose. Keep its independent leaves, transform their
            // boxes to world space, and retain the enclosing instructions.
            if (len>1 && frames[sp].op==sp && i==n-1-sp &&
                (ops[sp].opcode==FF_OP_PUSH_EULER || ops[sp].opcode==FF_OP_PUSH_TRANSFORM)) {
                for (int k=0;k<len;k++)
                    if (!leave_space(out+k,ops+sp,op)) return 0;
                ++*prefix;
                continue;
            }
            Range* r=&values[vp-1].r;
            r->first=frames[sp].op;
            if (!leave_space(r,ops+r->first,op)) return 0;
        } else if (code==FF_OP_DISPLACE_FBM || code==FF_OP_SHELL) {
            if (!vp) return 0;
            expand(&values[vp-1].r,fabsf(op->p[code==FF_OP_SHELL?0:1]));
        } else if (code>=FF_OP_UNION && code<=FF_OP_INTERSECT) {
            if (vp<2) return 0;
            --vp;
            Range* left=&values[vp-1].r;
            if (code==FF_OP_UNION || code==FF_OP_SMIN) merge(left,&values[vp].r);
            if (code==FF_OP_UNION) continue;
            if (code==FF_OP_SMIN) expand(left,0.25f*fmaxf(op->p[0],1e-5f));
        } else {
            if (vp==32) return 0;
            values[vp].start=len;
            values[vp].r.first=i;
            if (!primitive_range(op,&values[vp].r)) return 0;
            ++vp;
        }
        Range* r=&values[vp-1].r;
        r->count=i+1-r->first;
        len=values[vp-1].start;
        out[len++]=*r;
    }
    return vp==1 && sp==0 ? len : 0;
}

static int compare_axis(const Range* a, const Range* b, int j) {
    float x=a->box.lo[j]+a->box.hi[j], y=b->box.lo[j]+b->box.hi[j];
    return x<y ? -1 : x>y ? 1 : a->first-b->first;
}
static int by_x(const void* a,const void* b) { return compare_axis(a,b,0); }
static int by_y(const void* a,const void* b) { return compare_axis(a,b,1); }
static int by_z(const void* a,const void* b) { return compare_axis(a,b,2); }

static void build(FFDistanceNode* tree, int index, Range* leaves, int n) {
    FFDistanceNode* node=tree+index;
    Range bounds=leaves[0];
    for (int i=1;i<n;i++) merge(&bounds,leaves+i);
    int axis=0;
    for (int j=0;j<3;j++) {
        float lo=bounds.box.lo[j], hi=bounds.box.hi[j];
        node->center[j]=(lo+hi)*0.5f;
        node->half[j]=(hi-lo)*0.5f+1e-4f*(1+fabsf(lo)+fabsf(hi));
        node->inv_growth[j]=0.9999f/bounds.growth[j];
        if (node->half[j]>node->half[axis]) axis=j;
    }
    if (n==1) {
        node->first=bounds.first;
        node->count=bounds.count;
        return;
    }
    qsort(leaves,n,sizeof(*leaves),axis==0?by_x:axis==1?by_y:by_z);
    int split=n/2;
    node->count=0;
    node->first=index+2*split;
    build(tree,index+1,leaves,split);
    build(tree,node->first,leaves+split,n-split);
}

FFDistanceNode* ff_distance_tree(const FFOp* ops, int n_ops, const FFOp** program) {
    *program=ops;
    if (n_ops<16 || n_ops>65536) return NULL;
    const char* setting=getenv("FF_ACCEL");
    if (setting && !strcmp(setting,"0")) return NULL;
    Range* leaves=malloc(sizeof(*leaves)*(size_t)n_ops);
    if (!leaves) return NULL;
    int shared=0;
    int count=ranges(ops,n_ops,leaves,&shared);
    FFDistanceNode* tree=NULL;
    if (count>=4) {
        // Keep transforms inside the original interpreter: recomputing them
        // in the query loop can change FP contraction and perturb normals.
        // Only a pose-wide wrapper requires copying; cap that memory at 4 MiB.
        size_t capacity=shared ? (size_t)n_ops+2*shared*count : 0;
        size_t bytes=(2*count-1)*sizeof(*tree);
        if (capacity<=65536) tree=malloc(bytes+capacity*sizeof(FFOp));
        if (tree && shared) {
            FFOp* copy=(FFOp*)((char*)tree+bytes);
            int at=0;
            for (int i=0;i<count;i++) {
                Range* leaf=leaves+i;
                memcpy(copy+at,ops,shared*sizeof(*ops));
                memcpy(copy+at+shared,ops+leaf->first,leaf->count*sizeof(*ops));
                memcpy(copy+at+shared+leaf->count,ops+n_ops-shared,shared*sizeof(*ops));
                leaf->first=at;
                leaf->count+=shared*2;
                at+=leaf->count;
            }
            *program=copy;
        }
        if (tree) build(tree,0,leaves,count);
    }
    free(leaves);
    return tree;
}

void ff_distance_tree_stats(const FFDistanceNode* tree, int* out_nodes, int* out_ops_end) {
    if (!tree) {
        if (out_nodes) *out_nodes = 0;
        if (out_ops_end) *out_ops_end = 0;
        return;
    }
    int stack[32];
    int top = 0;
    stack[top++] = 0;
    int max_node = 0;
    int max_op = 0;
    while (top > 0) {
        int idx = stack[--top];
        if (idx > max_node) max_node = idx;
        const FFDistanceNode* n = tree + idx;
        if (n->count > 0) {
            int end = n->first + n->count;
            if (end > max_op) max_op = end;
        } else if (top + 2 <= 32) {
            stack[top++] = idx + 1;
            stack[top++] = n->first;
        }
    }
    if (out_nodes) *out_nodes = max_node + 1;
    if (out_ops_end) *out_ops_end = max_op;
}

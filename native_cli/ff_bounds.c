#include "ff_bounds.h"

// Interpret the same postfix program as the renderer. A subtraction cannot
// enlarge the left operand. Transform a whole subtree on leaving local space.
static void pad(FFBounds* b, float r) {
    for (int i=0; i<3; ++i) { b->lo[i]-=r; b->hi[i]+=r; }
}

static int primitive(const FFOp* op, FFBounds* out) {
    const float* p = op->p;
    float x=p[3], y=x, z=x;
    switch (op->opcode) {
    case FF_OP_MEMBRANE_TRI:
        for (int j=0;j<3;++j) {
            out->lo[j]=fminf(p[j],fminf(p[j+3],p[j+6]))-p[9];
            out->hi[j]=fmaxf(p[j],fmaxf(p[j+3],p[j+6]))+p[9];
        }
        return 1;
    case FF_OP_ELLIPSOID: case FF_OP_ROUND_BOX: y=p[4]; z=p[5]; break;
    case FF_OP_SPHERE: case FF_OP_OCTAHEDRON: break;
    case FF_OP_CAPSULE: case FF_OP_TAPERED_CAPSULE: {
        float r = op->opcode == FF_OP_CAPSULE ? p[6] : p[7];
        for (int j=0; j<3; ++j) {
            out->lo[j]=fminf(p[j]-p[6],p[j+3]-r);
            out->hi[j]=fmaxf(p[j]+p[6],p[j+3]+r);
        }
        return 1;
    }
    case FF_OP_CONE: x=z=fmaxf(p[4],p[5]); y=p[3]/2; break;
    case FF_OP_ROOF: x=p[3]/2; y=p[4]/2; z=p[5]/2; break;
    case FF_OP_TORUS: x=z=p[3]+p[4]; y=p[4]; break;
    case FF_OP_HEX_PRISM: x=1.155f*p[3]; y=p[4]; break;
    case FF_OP_BLADE: x=p[5]+0.005f; y=p[7]+0.005f; z=fmaxf(fabsf(p[3]),fabsf(p[4]))+0.005f; break;
    case FF_OP_CAPE_SHEET:
        x=fmaxf(p[4],p[5])+0.01f; y=p[3]/2+0.055f;
        z=0.21f+fabsf(p[6])*powf(p[3],1.15f)+fabsf(p[7])*p[3]; break;
    case FF_OP_AXE_HEAD: x=z=p[3]+0.004f; y=p[5]+0.004f; break;
    default: return 0;
    }
    if (x<=0 || y<=0 || z<=0) return 0;
    float c=p[1];
    if (op->opcode==FF_OP_CONE) c+=y;
    if (op->opcode==FF_OP_CAPE_SHEET) c-=p[3]/2;
    *out=(FFBounds){{p[0]-x,c-y,p[2]-z},{p[0]+x,c+y,p[2]+z}};
    return 1;
}

static void rotate(float* x, float* y, float a) {
    float c=cosf(a), s=sinf(a), u=*x;
    *x=u*c-*y*s; *y=u*s+*y*c;
}

static void transform(FFBounds* b, const FFOp* op) {
    const float* p=op->p;
    if (op->opcode==FF_OP_PUSH_SCALE) {
        for (int j=0;j<3;++j) { b->lo[j]*=p[0]; b->hi[j]*=p[0]; }
        return;
    }
    if (op->opcode==FF_OP_PUSH_MIRROR_X) {
        b->hi[0]=fmaxf(fabsf(b->lo[0]),fabsf(b->hi[0]));
        b->lo[0]=-b->hi[0];
    }
    if (op->opcode==FF_OP_PUSH_EAVE_LIFT) {
        float dx=fmaxf(0,fmaxf(fabsf(b->lo[0]),fabsf(b->hi[0]))-p[3]);
        float dz=fmaxf(0,fmaxf(fabsf(b->lo[2]),fabsf(b->hi[2]))-p[3]);
        b->lo[1]+=dx*fminf(p[4],0)+dz*fminf(p[5],0);
        b->hi[1]+=dx*fmaxf(p[4],0)+dz*fmaxf(p[5],0);
    }
    FFBounds src=*b;
    for (int k=0; k<8; ++k) {
        float q[3];
        for (int j=0; j<3; ++j) q[j]=(k & (1<<j)) ? src.hi[j] : src.lo[j];
        if (op->opcode==FF_OP_PUSH_EULER) {
            rotate(q+1,q+2,p[3]); rotate(q+2,q,p[4]); rotate(q,q+1,p[5]);
        }
        for (int j=0; j<3; ++j) {
            float v=p[j]+(op->opcode==FF_OP_PUSH_TRANSFORM ?
                q[0]*p[3+j]+q[1]*p[6+j]+q[2]*p[9+j] : q[j]);
            if (!k || v<b->lo[j]) b->lo[j]=v;
            if (!k || v>b->hi[j]) b->hi[j]=v;
        }
    }
}

int ff_bounds(const FFOp* ops, int count, FFBounds* out) {
    const FFOp* transforms[15];
    FFBounds values[32];
    int sp=0, n=0;
    for (int i=0; i<count; ++i) {
        const FFOp* op=ops+i;
        int code=op->opcode;
        if ((code>=FF_OP_PUSH_MIRROR_X && code<=FF_OP_PUSH_EAVE_LIFT) || code==FF_OP_PUSH_SCALE) {
            if (sp==15) return 0;
            transforms[sp++]=op;
        } else if (code==FF_OP_POP_P) {
            if (!sp || !n) return 0;
            transform(&values[n-1],transforms[--sp]);
        } else if (code==FF_OP_SHELL || code==FF_OP_DISPLACE_FBM) {
            if (!n) return 0;
            pad(&values[n-1],fabsf(code==FF_OP_DISPLACE_FBM ? op->p[1] : op->p[0]));
        } else if (code>=FF_OP_UNION && code<=FF_OP_INTERSECT) {
            if (n<2) return 0;
            FFBounds b=values[--n], *a=&values[n-1];
            for (int j=0; j<3; ++j) {
                if (code==FF_OP_INTERSECT) {
                    a->lo[j]=fmaxf(a->lo[j],b.lo[j]); a->hi[j]=fminf(a->hi[j],b.hi[j]);
                } else if (code==FF_OP_UNION || code==FF_OP_SMIN) {
                    a->lo[j]=fminf(a->lo[j],b.lo[j]); a->hi[j]=fmaxf(a->hi[j],b.hi[j]);
                }
            }
            if (code==FF_OP_SMIN) pad(a,0.25f*fabsf(op->p[0]));
        } else {
            if (n>=32 || !primitive(op,&values[n])) return 0;
            ++n;
        }
    }
    if (sp || n!=1) return 0;
    for (int j=0;j<3;++j)
        if (!(values[0].lo[j]<values[0].hi[j])) return 0;
    *out=values[0];
    return 1;
}

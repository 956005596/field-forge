#include "ff_compiler.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int kind; // 0=none, 1=num, 2=vec, 3=str
    double num;
    float vec[12];
    int vlen;
    const char* str;
} RVal;

static void opbuf_push(FFOpBuf* buf, const FFOp* op) {
    if (buf->count >= buf->cap) {
        buf->cap = buf->cap ? buf->cap * 2 : 128;
        buf->data = (FFOp*)realloc(buf->data, (size_t)buf->cap * sizeof(FFOp));
    }
    buf->data[buf->count++] = *op;
}

static FFOp make_op(int32_t opcode, int32_t mat_id, const float* p, int np) {
    FFOp op;
    memset(&op, 0, sizeof(op));
    // Freeze Euler rotations once per compiled pose. A ray, an AO probe and
    // a voxel test all reuse the same matrix instead of recalculating trig.
    if (opcode == FF_OP_PUSH_EULER && p && np >= 6 && (p[3] || p[4] || p[5])) {
        const float sx=sinf(p[3]), cx=cosf(p[3]);
        const float sy=sinf(p[4]), cy=cosf(p[4]);
        const float sz=sinf(p[5]), cz=cosf(p[5]);
        const float m[12]={p[0],p[1],p[2],
            cz*cy,sz*cy,-sy,
            cz*sy*sx-sz*cx,sz*sy*sx+cz*cx,cy*sx,
            cz*sy*cx+sz*sx,sz*sy*cx-cz*sx,cy*cx};
        op.opcode=FF_OP_PUSH_TRANSFORM;
        memcpy(op.p,m,sizeof(m));
        return op;
    }
    op.opcode = opcode;
    op.mat_id = mat_id;
    if (p && np > 0) {
        if (np > 12) np = 12;
        memcpy(op.p, p, (size_t)np * sizeof(float));
    }
    return op;
}

static int32_t map_csg_op(const char* op_str) {
    if (!op_str || strcmp(op_str, "union") == 0) return FF_OP_UNION;
    if (strcmp(op_str, "smin") == 0) return FF_OP_SMIN;
    if (strcmp(op_str, "sub") == 0) return FF_OP_SUB;
    if (strcmp(op_str, "ssub") == 0) return FF_OP_SSUB;
    if (strcmp(op_str, "intersect") == 0) return FF_OP_INTERSECT;
    return -1;
}

static int hex_digit(char c) {
    if (c >= '0' && c <= '9') return c - '0';
    if (c >= 'a' && c <= 'f') return 10 + (c - 'a');
    if (c >= 'A' && c <= 'F') return 10 + (c - 'A');
    return 0;
}

int ff_parse_color_val(const JVal* v, float out_rgb[3]) {
    if (!v) return 0;
    if (v->type == J_STR && v->u.str && v->u.str[0] == '#' && strlen(v->u.str) >= 7) {
        const char* h = v->u.str + 1;
        out_rgb[0] = (float)((hex_digit(h[0]) << 4) | hex_digit(h[1])) / 255.0f;
        out_rgb[1] = (float)((hex_digit(h[2]) << 4) | hex_digit(h[3])) / 255.0f;
        out_rgb[2] = (float)((hex_digit(h[4]) << 4) | hex_digit(h[5])) / 255.0f;
        return 1;
    }
    if (v->type == J_ARR && v->u.arr.count >= 3) {
        out_rgb[0] = (float)j_num(v->u.arr.items[0], 0.5);
        out_rgb[1] = (float)j_num(v->u.arr.items[1], 0.5);
        out_rgb[2] = (float)j_num(v->u.arr.items[2], 0.5);
        return 1;
    }
    return 0;
}

int ff_parse_volumetric_aura(const JVal* bp, FFVolumetricAura* out_aura) {
    if (!out_aura) return 0;
    memset(out_aura, 0, sizeof(*out_aura));
    if (!bp) return 0;
    const JVal* va = j_obj_get(bp, "volumetric_aura");
    if (!va || va->type != J_OBJ) return 0;
    const char* t = j_str(j_obj_get(va, "type"), "flame");
    if (!t || strcmp(t, "none") == 0 || strcmp(t, "off") == 0) return 0;
    out_aura->enabled       = 1;
    out_aura->thickness     = fmaxf(0.03f, (float)j_num(j_obj_get(va, "thickness"), 0.16));
    out_aura->rise          = fmaxf(0.05f, (float)j_num(j_obj_get(va, "rise"), 0.46));
    out_aura->scale         = fmaxf(0.5f,  (float)j_num(j_obj_get(va, "scale"), 5.2));
    out_aura->intensity     = fmaxf(0.1f,  (float)j_num(j_obj_get(va, "intensity"), 1.35));
    out_aura->front_opacity = fminf(1.0f, fmaxf(0.0f, (float)j_num(j_obj_get(va, "front_opacity"), 0.40)));
    out_aura->phase         = 0.0f;
    out_aura->inner[0] = 1.00f; out_aura->inner[1] = 0.96f; out_aura->inner[2] = 0.66f;
    out_aura->mid[0]   = 1.00f; out_aura->mid[1]   = 0.52f; out_aura->mid[2]   = 0.08f;
    out_aura->outer[0] = 0.90f; out_aura->outer[1] = 0.16f; out_aura->outer[2] = 0.03f;
    ff_parse_color_val(j_obj_get(va, "inner"), out_aura->inner);
    ff_parse_color_val(j_obj_get(va, "mid"),   out_aura->mid);
    ff_parse_color_val(j_obj_get(va, "outer"), out_aura->outer);
    return 1;
}

static int32_t parse_pattern_id(const char* s) {
    if (!s || strcmp(s, "none") == 0) return 0;
    if (strcmp(s, "metal_edge") == 0) return 1;
    if (strcmp(s, "fabric_wave") == 0) return 2;
    if (strcmp(s, "crack_glow") == 0) return 3;
    if (strcmp(s, "marble_vein") == 0) return 4;
    if (strcmp(s, "stone_grain") == 0) return 5;
    if (strcmp(s, "crystal_band") == 0) return 6;
    if (strcmp(s, "slime_sheen") == 0) return 7;
    if (strcmp(s, "reptile_scale") == 0) return 8;
    if (strcmp(s, "cloth_drape") == 0 || strcmp(s, "cloth_folds") == 0) return 9;
    if (strcmp(s, "chiseled_stone") == 0 || strcmp(s, "carved_stone") == 0) return 10;
    if (strcmp(s, "hammered_metal") == 0 || strcmp(s, "forged_metal") == 0) return 11;
    if (strcmp(s, "anime_skin") == 0 || strcmp(s, "chibi_skin") == 0) return 12;
    if (strcmp(s, "anime_hair") == 0 || strcmp(s, "chibi_hair") == 0) return 13;
    return 0;
}

static uint8_t clamp_u8(float x) {
    if (x < 0.0f) return 0;
    if (x > 1.0f) return 255;
    return (uint8_t)roundf(x * 255.0f);
}

static void register_mats_from_obj(const JVal* mats_obj, FFMatTable* tbl) {
    if (!mats_obj || mats_obj->type != J_OBJ) return;
    for (int i = 0; i < mats_obj->u.obj.count; ++i) {
        const char* name = mats_obj->u.obj.pairs[i].key;
        const JVal* mdef = mats_obj->u.obj.pairs[i].val;
        if (!name || !mdef || mdef->type != J_OBJ) continue;

        FFCustomMat cm;
        memset(&cm, 0, sizeof(cm));
        cm.base[0] = 0.5f; cm.base[1] = 0.5f; cm.base[2] = 0.5f;
        ff_parse_color_val(j_obj_get(mdef, "base"), cm.base);
        cm.metallic  = (float)j_num(j_obj_get(mdef, "metallic"), 0.15);
        cm.roughness = (float)j_num(j_obj_get(mdef, "roughness"), 0.55);
        cm.specular_gain = fminf(1.0f, fmaxf(0.0f,(float)j_num(j_obj_get(mdef,"specular_gain"),1.0)));
        ff_parse_color_val(j_obj_get(mdef, "emissive"), cm.emissive);
        if (!ff_parse_color_val(j_obj_get(mdef, "rim"), cm.rim)) {
            cm.rim[0] = fminf(1.0f, cm.base[0] * 1.25f + 0.18f);
            cm.rim[1] = fminf(1.0f, cm.base[1] * 1.25f + 0.18f);
            cm.rim[2] = fminf(1.0f, cm.base[2] * 1.25f + 0.22f);
        }
        const JVal* pat_v = j_obj_get(mdef, "surface");
        if (!pat_v) pat_v = j_obj_get(mdef, "pattern");
        const JVal* sc_v = j_obj_get(mdef, "relief_scale");
        if (!sc_v) sc_v = j_obj_get(mdef, "pattern_scale");
        const JVal* amp_v = j_obj_get(mdef, "relief");
        if (!amp_v) amp_v = j_obj_get(mdef, "pattern_amp");
        cm.pattern       = parse_pattern_id(j_str(pat_v, "none"));
        cm.pattern_scale = (float)j_num(sc_v, 4.5);
        cm.pattern_amp   = (float)j_num(amp_v, 1.0);
        if (!ff_parse_color_val(j_obj_get(mdef, "crack_col"), cm.crack_col)) {
            if (cm.emissive[0] + cm.emissive[1] + cm.emissive[2] > 0.05f) {
                memcpy(cm.crack_col, cm.emissive, sizeof(cm.crack_col));
            } else {
                memcpy(cm.crack_col, cm.rim, sizeof(cm.crack_col));
            }
        }

        int32_t mid = ff_register_custom_material(&cm);
        int found = -1;
        for (int k = 0; k < tbl->count; ++k) {
            if (strcmp(tbl->items[k].name, name) == 0) { found = k; break; }
        }
        if (found >= 0) {
            tbl->items[found].id = mid;
        } else if (tbl->count < FF_MAX_CUSTOM_MATS) {
            snprintf(tbl->items[tbl->count].name, sizeof(tbl->items[tbl->count].name), "%s", name);
            tbl->items[tbl->count].id = mid;
            tbl->count++;
        }

        // Auto-add 3 shade stops (dark / mid / highlight) to custom 48px pixel palette
        ff_add_custom_palette_rgb(clamp_u8(cm.base[0] * 0.48f), clamp_u8(cm.base[1] * 0.48f), clamp_u8(cm.base[2] * 0.48f));
        ff_add_custom_palette_rgb(clamp_u8(cm.base[0] + cm.emissive[0] * 0.35f),
                                  clamp_u8(cm.base[1] + cm.emissive[1] * 0.35f),
                                  clamp_u8(cm.base[2] + cm.emissive[2] * 0.35f));
        ff_add_custom_palette_rgb(clamp_u8(cm.base[0] * 1.25f + cm.emissive[0] * 0.55f + cm.rim[0] * 0.22f),
                                  clamp_u8(cm.base[1] * 1.25f + cm.emissive[1] * 0.55f + cm.rim[1] * 0.22f),
                                  clamp_u8(cm.base[2] * 1.25f + cm.emissive[2] * 0.55f + cm.rim[2] * 0.22f));
        if (cm.pattern == 3) {
            ff_add_custom_palette_rgb(clamp_u8(cm.crack_col[0] * 0.9f), clamp_u8(cm.crack_col[1] * 0.9f), clamp_u8(cm.crack_col[2] * 0.9f));
        }
    }
}

void ff_load_blueprint_materials(const JVal* bp, const JVal* skin_override, FFMatTable* out_tbl) {
    memset(out_tbl, 0, sizeof(*out_tbl));
    ff_reset_custom_materials();
    ff_reset_custom_palette();
    if (bp) register_mats_from_obj(j_obj_get(bp, "materials"), out_tbl);
    if (skin_override) {
        const JVal* smats = j_obj_get(skin_override, "materials");
        register_mats_from_obj(smats ? smats : skin_override, out_tbl);
    }
}

int32_t ff_mat_table_find(const FFMatTable* tbl, const char* name) {
    if (!tbl || !name) return -1;
    for (int i = 0; i < tbl->count; ++i) {
        if (strcmp(tbl->items[i].name, name) == 0) return tbl->items[i].id;
    }
    return -1;
}

static RVal resolve_depth(const JVal* v, const JVal* params, const JVal* param_ov, const FFPose* pose, int depth) {
    RVal r;
    memset(&r, 0, sizeof(r));
    if (!v || depth>32) return r;

    if (v->type == J_NUM) {
        r.kind = 1;
        r.num = v->u.num;
        return r;
    }
    if (v->type == J_BOOL) {
        r.kind = 1;
        r.num = v->u.b ? 1.0 : 0.0;
        return r;
    }
    if (v->type == J_STR && v->u.str) {
        const char* s = v->u.str;
        if (s[0] == '$') {
            const JVal* pv = param_ov ? j_obj_get(param_ov, s + 1) : NULL;
            if (!pv && params) pv = j_obj_get(params, s + 1);
            if (pv) return resolve_depth(pv, params, param_ov, pose, depth+1);
        }
        if (s[0] == '@' && pose) {
            const char* name = s + 1;
            const FFJoint* j = ff_pose_find_joint(pose, name);
            if (j) {
                r.kind = 2;
                r.vlen = 3;
                r.vec[0] = j->xyz[0]; r.vec[1] = j->xyz[1]; r.vec[2] = j->xyz[2];
                return r;
            }
            float sv = 0.0f;
            if (ff_pose_find_scalar(pose, name, &sv)) {
                r.kind = 1;
                r.num = sv;
                return r;
            }
            if (strcmp(name, "cape_phase") == 0) {
                r.kind = 1;
                r.num = pose->cape_phase;
                return r;
            }
        }
        r.kind = 3;
        r.str = s;
        return r;
    }
    if (v->type == J_ARR) {
        int n = v->u.arr.count;
        if (n == 3 && v->u.arr.items[0]->type == J_STR) {
            const char* op = v->u.arr.items[0]->u.str;
            if (op && (strcmp(op, "*") == 0 || strcmp(op, "+") == 0)) {
                RVal a = resolve_depth(v->u.arr.items[1], params, param_ov, pose, depth+1);
                if (a.kind!=1 && a.kind!=2) return r;
                RVal b = resolve_depth(v->u.arr.items[2], params, param_ov, pose, depth+1);
                if (strcmp(op, "*") == 0) {
                    if (a.kind == 2 && b.kind == 1) {
                        r.kind = 2; r.vlen = a.vlen;
                        for (int i = 0; i < a.vlen; ++i) r.vec[i] = a.vec[i] * (float)b.num;
                        return r;
                    }
                    if (a.kind == 1 && b.kind == 2) {
                        r.kind = 2; r.vlen = b.vlen;
                        for (int i = 0; i < b.vlen; ++i) r.vec[i] = (float)a.num * b.vec[i];
                        return r;
                    }
                    if (a.kind!=1 || b.kind!=1) return r;
                    r.kind = 1; r.num = a.num * b.num;
                    return r;
                } else {
                    if (a.kind == 2 && b.kind == 2) {
                        if (a.vlen!=b.vlen) return r;
                        r.kind = 2; r.vlen = a.vlen;
                        for (int i = 0; i < r.vlen; ++i) r.vec[i] = a.vec[i] + b.vec[i];
                        return r;
                    }
                    if (a.kind!=1 || b.kind!=1) return r;
                    r.kind = 1; r.num = a.num + b.num;
                    return r;
                }
            }
        }
        r.kind = 2;
        r.vlen = n > 12 ? 12 : n;
        for (int i = 0; i < r.vlen; ++i) {
            RVal item = resolve_depth(v->u.arr.items[i], params, param_ov, pose, depth+1);
            if (item.kind!=1) return (RVal){0};
            r.vec[i] = (float)item.num;
        }
        return r;
    }
    return r;
}

static RVal resolve_val(const JVal* v, const JVal* params, const JVal* param_ov, const FFPose* pose) {
    return resolve_depth(v, params, param_ov, pose, 0);
}

static float res_float(const JVal* obj, const char* key, float def, const JVal* params, const JVal* param_ov, const FFPose* pose) {
    const JVal* v = j_obj_get(obj, key);
    if (!v) return def;
    RVal rv = resolve_val(v, params, param_ov, pose);
    return (rv.kind == 1) ? (float)rv.num : def;
}

static void res_vec3(const JVal* obj, const char* key, const float def[3], const JVal* params, const JVal* param_ov, const FFPose* pose, float out[3]) {
    const JVal* v = j_obj_get(obj, key);
    if (!v) {
        if (def) { out[0]=def[0]; out[1]=def[1]; out[2]=def[2]; }
        else { out[0]=0; out[1]=0; out[2]=0; }
        return;
    }
    RVal rv = resolve_val(v, params, param_ov, pose);
    if (rv.kind == 2 && rv.vlen >= 3) {
        out[0]=rv.vec[0]; out[1]=rv.vec[1]; out[2]=rv.vec[2];
    } else if (def) {
        out[0]=def[0]; out[1]=def[1]; out[2]=def[2];
    } else {
        out[0]=0; out[1]=0; out[2]=0;
    }
}

static void problem(FFOpBuf* ops, const char* reason, const char* value) {
    if (!ops->error[0]) snprintf(ops->error, sizeof(ops->error), "parts[%d]: %s (%s)",
                                 ops->source_index, reason, value ? value : "");
}

// Unit-radius stylized head. Lower to regular primitives so CPU, Metal,
// voxels and material channels all see the same geometry.
static void face_op(FFOpBuf* ops,int code,int mat,const float* p,int n) {
    FFOp op=make_op(code,mat,p,n);
    opbuf_push(ops,&op);
}

static void face_oval(FFOpBuf* ops,int mat,float x,float y,float z,float a,float b,float c) {
    face_op(ops,FF_OP_ELLIPSOID,mat,(float[]){x,y,z,a,b,c},6);
    face_op(ops,FF_OP_UNION,0,NULL,0);
}

static void face_line(FFOpBuf* ops,int mat,float x,float y,float z,float u,float v,float w,float r,float tip) {
    face_op(ops,FF_OP_TAPERED_CAPSULE,mat,(float[]){x,y,z,u,v,w,r,tip},8);
    face_op(ops,FF_OP_UNION,0,NULL,0);
}

static void emit_face(const JVal* node,const JVal* params,const JVal* overrides,
                      const FFMatTable* mats,const FFPose* pose,FFOpBuf* ops,int skin) {
    const char* keys[]={"ink","iris","highlight"};
    int ids[3];
    for (int i=0;i<3;++i) {
        RVal m=resolve_val(j_obj_get(node,keys[i]),params,overrides,pose);
        if (m.kind!=3) { problem(ops,"face needs a named material",keys[i]); return; }
        ids[i]=ff_mat_table_find(mats,m.str);
        if (ids[i]<0) ids[i]=ff_mat_id_from_name(m.str);
        if (ids[i]<0) { problem(ops,"unknown face material",m.str); return; }
    }
    const int ink=ids[0],iris=ids[1],light=ids[2];
    const char* controls[]={"eye_open","brow","smile"};
    float value[]={1,0,0};
    for (int i=0;i<3;++i) {
        if (!j_obj_get(node,controls[i])) continue;
        RVal v=resolve_val(j_obj_get(node,controls[i]),params,overrides,pose);
        if (v.kind!=1 || v.num<(i ? -1 : 0) || v.num>1) {
            problem(ops,i ? "face control outside -1..1" : "face control outside 0..1",controls[i]); return;
        }
        value[i]=v.num;
    }
    float eye=value[0], brow=value[1], smile=value[2];
    face_op(ops,FF_OP_ELLIPSOID,skin,(float[]){0,.055f,-.035f,1,.92f,.94f},6);
    face_op(ops,FF_OP_ELLIPSOID,skin,(float[]){0,-.325f,.22f,.814f,.595f,.64f},6);
    face_op(ops,FF_OP_SMIN,0,(float[]){.145f},1);
    face_oval(ops,skin,0,-.303f,.849f,.064f,.062f,.066f);
    for (int side=-1;side<=1;side+=2) {
        float s=side;
        face_oval(ops,skin,s*.936f,-.152f,.017f,.15f,.219f,.124f);
        face_line(ops,ink,0,-.531f,.822f,s*.146f,-.527f+.077f*smile,.805f+.026f*smile,.026f,.014f);
        // Tangent frame for each eye. The lids move with the aperture.
        face_op(ops,FF_OP_PUSH_EULER,0,(float[]){s*.372f,-.10f,.829f,.085f,s*.39f,0},6);
        float lid=.167f*eye;
        face_op(ops,FF_OP_ELLIPSOID,ink,(float[]){0,0,0,.16f,fmaxf(.026f,.207f*eye),.049f},6);
        if (eye>.1f) {
            face_oval(ops,light,0,-.009f,.018f,.148f,.186f*eye,.042f);
            face_oval(ops,iris,-s*.011f,0,.045f,.109f,.179f*eye,.038f);
            face_oval(ops,ink,-s*.011f,.027f*eye,.071f,.065f,.126f*eye,.023f);
            face_oval(ops,light,-.047f,.081f*eye,.093f,.039f,.044f*eye,.015f);
        }
        face_line(ops,ink,-s*.142f,lid-.049f-.044f*brow,.046f,s*.159f,lid+.033f*brow,.028f,.025f,.039f);
        face_line(ops,ink,s*.159f,lid+.033f*brow,.028f,s*.219f,lid+.059f+.033f*brow,-.006f,.038f,.008f);
        face_line(ops,ink,-s*.175f,.292f-.088f*brow,.001f,s*.045f,.337f,.001f,.038f,.032f);
        face_line(ops,ink,s*.045f,.337f,.001f,s*.196f,.297f+.041f*brow,-.023f,.032f,.013f);
        face_op(ops,FF_OP_POP_P,0,NULL,0);
        face_op(ops,FF_OP_UNION,0,NULL,0);
    }
}

static void emit_primitive(const JVal* node, const JVal* params, const JVal* param_ov, const FFMatTable* mats, const FFPose* pose, FFOpBuf* ops) {
    const char* ptype = j_str(j_obj_get(node, "type"), "");
    RVal mrv = resolve_val(j_obj_get(node, "mat"), params, param_ov, pose);
    const char* mat_name = (mrv.kind == 3 && mrv.str) ? mrv.str : "dark_steel";
    int32_t mat_id = ff_mat_table_find(mats, mat_name);
    if (mat_id < 0) mat_id = ff_mat_id_from_name(mat_name);
    if (mat_id < 0) { problem(ops,"unknown material",mat_name); return; }
    float z3[3] = {0, 0, 0};

    if (!strcmp(ptype,"face")) {
        emit_face(node,params,param_ov,mats,pose,ops,mat_id);
    } else if (!strcmp(ptype,"membrane_tri")) {
        const char* keys[]={"a","b","c"};
        float p[10];
        for (int i=0;i<3;++i) {
            RVal v=resolve_val(j_obj_get(node,keys[i]),params,param_ov,pose);
            if (v.kind!=2 || v.vlen!=3) { problem(ops,"membrane_tri needs a point or joint for vertex",keys[i]); return; }
            for (int j=0;j<3;++j) {
                if (!(v.vec[j]>=-1e5f && v.vec[j]<=1e5f)) { problem(ops,"membrane_tri vertex is out of range",keys[i]); return; }
                p[3*i+j]=v.vec[j];
            }
        }
        const JVal* thickness=j_obj_get(node,"half_thickness");
        RVal half=resolve_val(thickness,params,param_ov,pose);
        p[9]=thickness ? (float)half.num : 0.035f;
        if ((thickness && half.kind!=1) || !(p[9]>=1e-4f && p[9]<=100.0f)) {
            problem(ops,"membrane_tri half_thickness must be 0.0001..100",ptype); return;
        }
        float u[3],v[3];
        for (int j=0;j<3;++j) { u[j]=p[3+j]-p[j]; v[j]=p[6+j]-p[j]; }
        float x=u[1]*v[2]-u[2]*v[1],y=u[2]*v[0]-u[0]*v[2],z=u[0]*v[1]-u[1]*v[0];
        if (!(x*x+y*y+z*z>1e-12f)) { problem(ops,"membrane_tri vertices are collinear or coincident",ptype); return; }
        FFOp op=make_op(FF_OP_MEMBRANE_TRI,mat_id,p,10); opbuf_push(ops,&op);
    } else if (strcmp(ptype, "box")==0 || strcmp(ptype, "roof")==0) {
        float c[3], size[3];
        res_vec3(node, "center", z3, params, param_ov, pose, c);
        res_vec3(node, "size", z3, params, param_ov, pose, size);
        if (size[0]<=0 || size[1]<=0 || size[2]<=0) { problem(ops,"expected positive size [x,y,z]",ptype); return; }
        if (strcmp(ptype, "box")==0) {
            float rad=res_float(node, "rad", 0, params, param_ov, pose);
            float p[]={c[0],c[1],c[2],size[0]/2,size[1]/2,size[2]/2,rad};
            FFOp op=make_op(FF_OP_ROUND_BOX,mat_id,p,7); opbuf_push(ops,&op);
        } else {
            RVal top=resolve_val(j_obj_get(node,"top"),params,param_ov,pose);
            if (top.vlen!=2 || top.vec[0]<0 || top.vec[1]<0 || top.vec[0]>size[0] || top.vec[1]>size[2]) {
                problem(ops,"top must fit base [width,depth]",ptype); return;
            }
            float p[]={c[0],c[1],c[2],size[0],size[1],size[2],top.vec[0],top.vec[1]};
            FFOp op=make_op(FF_OP_ROOF,mat_id,p,8); opbuf_push(ops,&op);
        }
    } else if (strcmp(ptype,"cylinder")==0) {
        float c[3]; res_vec3(node,"center",z3,params,param_ov,pose,c);
        float h=res_float(node,"height",0,params,param_ov,pose);
        float r=res_float(node,"r",0,params,param_ov,pose);
        float p[]={c[0],c[1]-h/2,c[2],h,r,r};
        FFOp op=make_op(FF_OP_CONE,mat_id,p,6); opbuf_push(ops,&op);
    } else if (strcmp(ptype, "sphere") == 0) {
        float c[3]; res_vec3(node, "center", z3, params, param_ov, pose, c);
        float r = res_float(node, "r", 0.2f, params, param_ov, pose);
        float p[4] = {c[0], c[1], c[2], r};
        FFOp op = make_op(FF_OP_SPHERE, mat_id, p, 4); opbuf_push(ops, &op);
    } else if (strcmp(ptype, "ellipsoid") == 0) {
        float c[3], rad[3];
        res_vec3(node, "center", z3, params, param_ov, pose, c);
        res_vec3(node, "radii", z3, params, param_ov, pose, rad);
        float p[6] = {c[0], c[1], c[2], rad[0], rad[1], rad[2]};
        FFOp op = make_op(FF_OP_ELLIPSOID, mat_id, p, 6); opbuf_push(ops, &op);
    } else if (strcmp(ptype, "round_box") == 0) {
        float c[3], b[3];
        res_vec3(node, "center", z3, params, param_ov, pose, c);
        res_vec3(node, "half_extents", z3, params, param_ov, pose, b);
        float rad = res_float(node, "rad", 0.02f, params, param_ov, pose);
        float p[7] = {c[0], c[1], c[2], b[0], b[1], b[2], rad};
        FFOp op = make_op(FF_OP_ROUND_BOX, mat_id, p, 7); opbuf_push(ops, &op);
    } else if (strcmp(ptype, "capsule") == 0) {
        float a[3], b[3];
        res_vec3(node, "a", z3, params, param_ov, pose, a);
        res_vec3(node, "b", z3, params, param_ov, pose, b);
        float r = res_float(node, "r", 0.05f, params, param_ov, pose);
        float p[7] = {a[0], a[1], a[2], b[0], b[1], b[2], r};
        FFOp op = make_op(FF_OP_CAPSULE, mat_id, p, 7); opbuf_push(ops, &op);
    } else if (strcmp(ptype, "tapered_capsule") == 0) {
        float a[3], b[3];
        res_vec3(node, "a", z3, params, param_ov, pose, a);
        res_vec3(node, "b", z3, params, param_ov, pose, b);
        float ra = res_float(node, "ra", 0.05f, params, param_ov, pose);
        float rb = res_float(node, "rb", 0.03f, params, param_ov, pose);
        float p[8] = {a[0], a[1], a[2], b[0], b[1], b[2], ra, rb};
        FFOp op = make_op(FF_OP_TAPERED_CAPSULE, mat_id, p, 8); opbuf_push(ops, &op);
    } else if (strcmp(ptype, "spline_tube") == 0) {
        const JVal* pts = j_obj_get(node, "points");
        int npts = j_arr_len(pts);
        if (npts < 2) {
            problem(ops, "spline_tube requires >= 2 points", NULL);
            return;
        }
        if (npts > 32) npts = 32;
        float cp[32][4];
        float def_ra = res_float(node, "ra", res_float(node, "r", 0.04f, params, param_ov, pose), params, param_ov, pose);
        float def_rb = res_float(node, "rb", def_ra, params, param_ov, pose);
        for (int i = 0; i < npts; ++i) {
            const JVal* pt = j_arr_get(pts, i);
            float t_lin = (npts > 1) ? ((float)i / (float)(npts - 1)) : 0.0f;
            RVal point=resolve_val(pt,params,param_ov,pose);
            if (point.kind!=2 || (point.vlen!=3 && point.vlen!=4)) {
                problem(ops,"spline_tube needs [x,y,z], [x,y,z,r] or a joint",NULL);
                return;
            }
            memcpy(cp[i],point.vec,3*sizeof(float));
            cp[i][3]=point.vlen==4 ? point.vec[3] : def_ra+(def_rb-def_ra)*t_lin;
            if (cp[i][3] < 0.002f) cp[i][3] = 0.002f;
        }
        int subdiv = (int)j_num(j_obj_get(node, "subdiv"), 4.0);
        if (subdiv < 1) subdiv = 1;
        if (subdiv > 10) subdiv = 10;
        float smooth_k = res_float(node, "smooth_k", 0.0f, params, param_ov, pose);
        int seg_count = 0;
        for (int i = 0; i < npts - 1; ++i) {
            int i0 = (i > 0) ? (i - 1) : 0;
            int i1 = i;
            int i2 = i + 1;
            int i3 = (i + 2 < npts) ? (i + 2) : (npts - 1);
            float prev[4] = { cp[i1][0], cp[i1][1], cp[i1][2], cp[i1][3] };
            for (int s = 1; s <= subdiv; ++s) {
                float t = (float)s / (float)subdiv;
                float t2 = t * t, t3 = t2 * t;
                float cur[4];
                for (int c = 0; c < 3; ++c) {
                    float p0 = cp[i0][c], p1 = cp[i1][c], p2 = cp[i2][c], p3 = cp[i3][c];
                    cur[c] = 0.5f * (
                        (2.0f * p1) +
                        (-p0 + p2) * t +
                        (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t2 +
                        (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t3
                    );
                }
                cur[3] = cp[i1][3] + (cp[i2][3] - cp[i1][3]) * t;
                float p[8] = { prev[0], prev[1], prev[2], cur[0], cur[1], cur[2], prev[3], cur[3] };
                FFOp op = make_op(FF_OP_TAPERED_CAPSULE, mat_id, p, 8);
                opbuf_push(ops, &op);
                seg_count++;
                if (seg_count > 1) {
                    FFOp comb = make_op(smooth_k > 0.0001f ? FF_OP_SMIN : FF_OP_UNION, 0, &smooth_k, 1);
                    opbuf_push(ops, &comb);
                }
                for (int c = 0; c < 4; ++c) prev[c] = cur[c];
            }
        }
    } else if (strcmp(ptype, "cone") == 0) {
        float c[3]; res_vec3(node, "base_center", z3, params, param_ov, pose, c);
        float h = res_float(node, "height", 0.2f, params, param_ov, pose);
        float r1 = res_float(node, "r_base", 0.1f, params, param_ov, pose);
        float r2 = res_float(node, "r_tip", 0.0f, params, param_ov, pose);
        float p[6] = {c[0], c[1], c[2], h, r1, r2};
        FFOp op = make_op(FF_OP_CONE, mat_id, p, 6); opbuf_push(ops, &op);
    } else if (strcmp(ptype, "octahedron") == 0) {
        float c[3]; res_vec3(node, "center", z3, params, param_ov, pose, c);
        float s = res_float(node, "size", 0.1f, params, param_ov, pose);
        float p[4] = {c[0], c[1], c[2], s};
        FFOp op = make_op(FF_OP_OCTAHEDRON, mat_id, p, 4); opbuf_push(ops, &op);
    } else if (strcmp(ptype, "torus") == 0) {
        float c[3]; res_vec3(node, "center", z3, params, param_ov, pose, c);
        float maj = res_float(node, "major_r", 0.2f, params, param_ov, pose);
        float mn = res_float(node, "minor_r", 0.03f, params, param_ov, pose);
        float p[5] = {c[0], c[1], c[2], maj, mn};
        FFOp op = make_op(FF_OP_TORUS, mat_id, p, 5); opbuf_push(ops, &op);
    } else if (strcmp(ptype, "hex_prism") == 0) {
        float c[3]; res_vec3(node, "center", z3, params, param_ov, pose, c);
        float r = res_float(node, "radius", 0.1f, params, param_ov, pose);
        float hh = res_float(node, "half_height", 0.1f, params, param_ov, pose);
        float p[5] = {c[0], c[1], c[2], r, hh};
        FFOp op = make_op(FF_OP_HEX_PRISM, mat_id, p, 5); opbuf_push(ops, &op);
    } else if (strcmp(ptype, "blade") == 0) {
        float c[3]; res_vec3(node, "origin", z3, params, param_ov, pose, c);
        float z0 = res_float(node, "z_start", 0.0f, params, param_ov, pose);
        float z1 = res_float(node, "z_end", 0.5f, params, param_ov, pose);
        float bw = res_float(node, "base_width", 0.06f, params, param_ov, pose);
        float tt = res_float(node, "tip_taper", 0.65f, params, param_ov, pose);
        float th = res_float(node, "thickness", 0.018f, params, param_ov, pose);
        float p[8] = {c[0], c[1], c[2], z0, z1, bw, tt, th};
        FFOp op = make_op(FF_OP_BLADE, mat_id, p, 8); opbuf_push(ops, &op);
    } else if (strcmp(ptype, "cape_sheet") == 0) {
        float c[3]; res_vec3(node, "anchor", z3, params, param_ov, pose, c);
        float dl = res_float(node, "drop_len", 0.5f, params, param_ov, pose);
        float thw = res_float(node, "top_hw", 0.15f, params, param_ov, pose);
        float bhw = res_float(node, "bot_hw", 0.25f, params, param_ov, pose);
        float zc = res_float(node, "z_curve_amp", 0.24f, params, param_ov, pose);
        float wa = res_float(node, "wave_amp", 0.045f, params, param_ov, pose);
        float wp = res_float(node, "wave_phase", pose ? pose->cape_phase : 0.0f, params, param_ov, pose);
        float p[9] = {c[0], c[1], c[2], dl, thw, bhw, zc, wa, wp};
        FFOp op = make_op(FF_OP_CAPE_SHEET, mat_id, p, 9); opbuf_push(ops, &op);
    } else if (strcmp(ptype, "axe_head") == 0) {
        float c[3]; res_vec3(node, "origin", z3, params, param_ov, pose, c);
        float ro = res_float(node, "r_outer", 0.2f, params, param_ov, pose);
        float ri = res_float(node, "r_inner", 0.03f, params, param_ov, pose);
        float ht = res_float(node, "half_thick", 0.025f, params, param_ov, pose);
        float aspan = res_float(node, "angle_span", 0.78f, params, param_ov, pose);
        float p[7] = {c[0], c[1], c[2], ro, ri, ht, aspan};
        FFOp op = make_op(FF_OP_AXE_HEAD, mat_id, p, 7); opbuf_push(ops, &op);
    } else problem(ops,"unknown primitive",ptype);
}

static int eval_when(const JVal* cond, const JVal* params, const JVal* param_ov, const FFPose* pose) {
    if (!cond || cond->type != J_ARR || cond->u.arr.count < 3) return 1;
    const char* cmp = j_str(cond->u.arr.items[0], "==");
    RVal lhs = resolve_val(cond->u.arr.items[1], params, param_ov, pose);
    RVal rhs = resolve_val(cond->u.arr.items[2], params, param_ov, pose);
    int eq = 0;
    if (lhs.kind == 1 && rhs.kind == 1) {
        eq = fabs(lhs.num - rhs.num) < 1e-5;
    } else if (lhs.kind == 3 && rhs.kind == 3 && lhs.str && rhs.str) {
        eq = strcmp(lhs.str, rhs.str) == 0;
    }
    if (strcmp(cmp, "==") == 0) return eq;
    if (strcmp(cmp, "!=") == 0) return !eq;
    return 1;
}

static int compile_node(const JVal* node, const JVal* params, const JVal* param_ov, const FFMatTable* mats, const FFPose* pose, FFOpBuf* ops);

static int compile_one(const JVal* node, const JVal* params, const JVal* param_ov, const FFMatTable* mats, const FFPose* pose, FFOpBuf* ops) {
    int pushes = 0;
    const char* bname = j_str(j_obj_get(node, "attach_bone"), NULL);
    if (bname && pose) {
        const FFBone* b = ff_pose_find_bone(pose, bname);
        if (!b) { problem(ops,"unknown bone",bname); return 0; }
        if (b) {
            float p[12] = {
                b->orig[0], b->orig[1], b->orig[2],
                b->basis[0], b->basis[1], b->basis[2],
                b->basis[3], b->basis[4], b->basis[5],
                b->basis[6], b->basis[7], b->basis[8]
            };
            FFOp op = make_op(FF_OP_PUSH_TRANSFORM, 0, p, 12);
            opbuf_push(ops, &op);
            pushes++;
        }
    }

    if (j_obj_get(node, "euler") || j_obj_get(node, "euler_origin")) {
        float e[3], off[3];
        float z3[3] = {0, 0, 0};
        res_vec3(node, "euler", z3, params, param_ov, pose, e);
        res_vec3(node, "euler_origin", z3, params, param_ov, pose, off);
        float p[6] = {off[0], off[1], off[2], e[0], e[1], e[2]};
        FFOp op = make_op(FF_OP_PUSH_EULER, 0, p, 6);
        opbuf_push(ops, &op);
        pushes++;
    }

    if (j_obj_get(node, "eave_lift")) {
        RVal el = resolve_val(j_obj_get(node, "eave_lift"), params, param_ov, pose);
        if (el.kind == 2 && el.vlen >= 6) {
            FFOp op = make_op(FF_OP_PUSH_EAVE_LIFT, 0, el.vec, 6);
            opbuf_push(ops, &op);
            pushes++;
        }
    }

    if (j_bool(j_obj_get(node, "mirror_x"), 0)) {
        float mc[3];
        float z3[3] = {0, 0, 0};
        res_vec3(node, "mirror_center", z3, params, param_ov, pose, mc);
        FFOp op = make_op(FF_OP_PUSH_MIRROR_X, 0, mc, 3);
        opbuf_push(ops, &op);
        pushes++;
    }

    int emitted = 0;
    const char* ptype = j_str(j_obj_get(node, "type"), "");
    const char* ref=j_str(j_obj_get(node,"use"),NULL);
    if (ref) {
        const JVal* def=j_obj_get(ops->defs,ref);
        if (!def) problem(ops,"unknown definition",ref);
        else emitted=compile_node(def,params,param_ov,mats,pose,ops);
    } else if (strcmp(ptype, "group") == 0 || j_obj_get(node,"children")) {
        const JVal* children = j_obj_get(node, "children");
        int n = j_arr_len(children);
        int count = 0;
        for (int i = 0; i < n; ++i) {
            const JVal* ch = j_arr_get(children, i);
            if (compile_node(ch, params, param_ov, mats, pose, ops)) {
                count++;
                if (count > 1) {
                    const char* cop = j_str(j_obj_get(ch, "op"), "union");
                    float ck = res_float(ch, "k", 0.06f, params, param_ov, pose);
                    FFOp op = make_op(map_csg_op(cop), 0, &ck, 1);
                    opbuf_push(ops, &op);
                }
            }
        }
        emitted = (count > 0);
    } else {
        int before=ops->count;
        emit_primitive(node, params, param_ov, mats, pose, ops);
        emitted = ops->count>before;
    }

    if (emitted) {
        if (j_obj_get(node, "displace_fbm")) {
            RVal df = resolve_val(j_obj_get(node, "displace_fbm"), params, param_ov, pose);
            if (df.kind == 2 && df.vlen >= 3) {
                FFOp op = make_op(FF_OP_DISPLACE_FBM, 0, df.vec, 3);
                opbuf_push(ops, &op);
            }
        }
        if (j_obj_get(node, "shell")) {
            float sh = res_float(node, "shell", 0.01f, params, param_ov, pose);
            FFOp op = make_op(FF_OP_SHELL, 0, &sh, 1);
            opbuf_push(ops, &op);
        }
    }

    for (int i = 0; i < pushes; ++i) {
        FFOp op = make_op(FF_OP_POP_P, 0, NULL, 0);
        opbuf_push(ops, &op);
    }
    return emitted;
}

static int compile_node(const JVal* node, const JVal* params, const JVal* param_ov, const FFMatTable* mats, const FFPose* pose, FFOpBuf* ops) {
    if (ops->error[0]) return 0;
    const JVal* when=j_obj_get(node,"when");
    if (when && !eval_when(when,params,param_ov,pose)) return 0;
    if (ops->depth >= 24) { problem(ops,"cyclic use or nesting over 24",j_str(j_obj_get(node,"use"),"")); return 0; }
    const char* op=j_str(j_obj_get(node,"op"),"union");
    if (map_csg_op(op)<0) { problem(ops,"unknown CSG operation",op); return 0; }
    const JVal* rep=j_obj_get(node,"repeat");
    const char* type=j_str(j_obj_get(node,"type"),"group");
    if (j_obj_get(node,"children") && strcmp(type,"group")) {
        problem(ops,"only groups accept children",type); return 0;
    }
    // Validate explicit geometry before optional defaults can hide a broken reference.
    static const char* vectors[]={"at","rot_deg","center","euler","euler_origin","mirror_center",
        "half_extents","radii","base_center","origin","anchor","displace_fbm","a","b","c"};
    for (size_t i=0;i<sizeof(vectors)/sizeof(*vectors);++i) {
        const JVal* v=j_obj_get(node,vectors[i]);
        if (!v) continue;
        RVal r=resolve_val(v,params,param_ov,pose);
        if (r.kind!=2 || r.vlen!=3) { problem(ops,"expected [x,y,z] point or joint",vectors[i]); return 0; }
    }
    static const char* numbers[]={"scale","r","rad","height","r_base","r_tip","ra","rb","major_r",
        "minor_r","radius","half_height","shell","k"};
    for (size_t i=0;i<sizeof(numbers)/sizeof(*numbers);++i) {
        const JVal* v=j_obj_get(node,numbers[i]);
        if (v && resolve_val(v,params,param_ov,pose).kind!=1) {
            problem(ops,"expected number or valid parameter",numbers[i]); return 0;
        }
    }
    if (rep) for (int i=0;i<2;++i) {
        const char* key=i ? "turn_deg" : "step";
        const JVal* v=j_obj_get(rep,key);
        if (v && resolve_val(v,params,param_ov,pose).vlen!=3) {
            problem(ops,"expected repeat vector [x,y,z]",key); return 0;
        }
    }
    float n=rep ? res_float(rep,"count",0,params,param_ov,pose) : 1;
    if (!(n>=1 && n<=256 && n==floorf(n))) { problem(ops,"repeat.count must be 1..256","repeat"); return 0; }
    float scale=res_float(node,"scale",1,params,param_ov,pose);
    if (!(scale>0 && scale<=1e5f)) { problem(ops,"expected positive uniform scale","scale"); return 0; }
    float at[3], rot[3], step[3], turn[3];
    res_vec3(node,"at",NULL,params,param_ov,pose,at);
    res_vec3(node,"rot_deg",NULL,params,param_ov,pose,rot);
    res_vec3(rep,"step",NULL,params,param_ov,pose,step);
    res_vec3(rep,"turn_deg",NULL,params,param_ov,pose,turn);
    int emitted=0;
    ++ops->depth;
    for (int i=0; i<(int)n && !ops->error[0]; ++i) {
        if (++ops->expanded>4096) { problem(ops,"expanded node limit 4096","repeat"); break; }
        int mark=ops->count;
        float p[6]; int push=0;
        for (int j=0; j<3; ++j) {
            p[j]=at[j]+step[j]*i;
            p[j+3]=(rot[j]+turn[j]*i)*0.01745329252f;
            if (p[j]!=0 || p[j+3]!=0) push=1;
        }
        if (push) { FFOp op=make_op(FF_OP_PUSH_EULER,0,p,6); opbuf_push(ops,&op); }
        if (scale!=1) { FFOp op=make_op(FF_OP_PUSH_SCALE,0,&scale,1); opbuf_push(ops,&op); }
        if (!compile_one(node,params,param_ov,mats,pose,ops)) { ops->count=mark; continue; }
        if (scale!=1) { FFOp op=make_op(FF_OP_POP_P,0,&scale,1); opbuf_push(ops,&op); }
        if (push) { FFOp op=make_op(FF_OP_POP_P,0,NULL,0); opbuf_push(ops,&op); }
        if (emitted++) { FFOp op=make_op(FF_OP_UNION,0,NULL,0); opbuf_push(ops,&op); }
    }
    --ops->depth;
    return emitted>0;
}

static const FFPart* find_part(const FFOpBuf* ops, const char* id) {
    for (int i=0; id && i<ops->n_parts; ++i)
        if (ops->parts[i].id && !strcmp(ops->parts[i].id,id)) return &ops->parts[i];
    return NULL;
}

// Place whole footprints in XZ, respecting dependencies in declaration order.
static int place(FFOpBuf* ops, const JVal* spec, const FFBounds* b, float offset[3]) {
    const char* id=j_str(j_obj_get(spec,"place_on"),NULL);
    const FFPart* support=find_part(ops,id);
    if (!support) { problem(ops,"place_on needs an earlier id",id); return 0; }
    const JVal *clear=j_obj_get(spec,"clear_of"), *pref=j_obj_get(spec,"prefer_xz");
    float gap=j_num(j_obj_get(spec,"min_gap"),0);
    float lo[2], hi[2], want[2];
    for (int j=0; j<2; ++j) {
        int axis=2*j;
        const JVal* range=j_obj_get(spec,j ? "search_z" : "search_x");
        lo[j]=fmaxf(support->bounds.lo[axis]-b->lo[axis],j_num(j_arr_get(range,0),-1e20));
        hi[j]=fminf(support->bounds.hi[axis]-b->hi[axis],j_num(j_arr_get(range,1),1e20));
        want[j]=j_num(j_arr_get(pref,j),(lo[j]+hi[j])/2);
        if (lo[j]>hi[j]+1e-5f) { problem(ops,"footprint exceeds support",id); return 0; }
    }
    float best=1e30f;
    for (int ix=-1; ix<=32; ++ix) for (int iz=-1; iz<=32; ++iz) {
        float x=ix<0 ? fminf(hi[0],fmaxf(lo[0],want[0])) : lo[0]+(hi[0]-lo[0])*ix/32;
        float z=iz<0 ? fminf(hi[1],fmaxf(lo[1],want[1])) : lo[1]+(hi[1]-lo[1])*iz/32;
        float cost=hypotf(x-want[0],z-want[1]);
        if (cost>=best) continue;
        int valid=1;
        for (int i=0; i<j_arr_len(clear); ++i) {
            const char* name=j_str(j_arr_get(clear,i),NULL);
            const FFPart* obstacle=find_part(ops,name);
            if (!obstacle) { problem(ops,"clear_of needs an earlier id",name); return 0; }
            const FFBounds* a=&obstacle->bounds;
            float dx=fmaxf(a->lo[0]-x-b->hi[0],b->lo[0]+x-a->hi[0]);
            float dz=fmaxf(a->lo[2]-z-b->hi[2],b->lo[2]+z-a->hi[2]);
            if (dx<gap && dz<gap) { valid=0; break; }
        }
        if (valid) { best=cost; offset[0]=x; offset[2]=z; }
    }
    if (best==1e30f) { problem(ops,"no free footprint on support",id); return 0; }
    offset[1]=support->bounds.hi[1]-j_num(j_obj_get(spec,"prop_base_y"),b->lo[1]);
    return 1;
}

void ff_opbuf_free(FFOpBuf* buf) {
    if (!buf) return;
    free(buf->parts); buf->parts=NULL;
    free(buf->data);
    buf->data = NULL;
    buf->count = 0;
    buf->cap = 0;
}

int ff_compile_blueprint_ex(const JVal* bp, const char* anim, float phase,
                            float y_shift, const char* only_part_id,
                            const FFMatTable* mats, const JVal* param_override,
                            FFOpBuf* out_ops, FFPose* out_pose) {
    memset(out_ops, 0, sizeof(*out_ops));
    FFPose local_pose;
    FFPose* pose = out_pose ? out_pose : &local_pose;
    ff_compute_rig_pose(bp, anim ? anim : "idle", phase, pose);

    const JVal* params = j_obj_get(bp, "params");
    const JVal* parts = j_obj_get(bp, "parts");
    if (!j_arr_len(parts)) { problem(out_ops,"expected nonempty geometry array","parts"); return -1; }
    out_ops->defs=j_obj_get(bp,"defs");
    out_ops->parts=calloc(j_arr_len(parts),sizeof(FFPart));

    const JVal* tracks_root = j_obj_get(bp, "tracks");
    int has_custom_track = (tracks_root && anim && j_obj_get(tracks_root, anim) != NULL);
    int combat_pushes = 0;

    if (!has_custom_track && anim && strcmp(anim, "hit") == 0) {
        float p = fmodf(phase, 1.0f); if (p < 0.0f) p += 1.0f;
        float recoil = (p < 0.35f) ? sinf((p / 0.35f) * 1.5707963f) : (1.0f - (p - 0.35f) / 0.65f);
        float piv_y = 0.15f;
        float p1[6] = {0.0f, piv_y + 0.05f * recoil, -0.20f * recoil, -0.30f * recoil, 0.0f, 0.0f};
        float p2[6] = {0.0f, -piv_y, 0.0f, 0.0f, 0.0f, 0.0f};
        FFOp op1 = make_op(FF_OP_PUSH_EULER, 0, p1, 6);
        FFOp op2 = make_op(FF_OP_PUSH_EULER, 0, p2, 6);
        opbuf_push(out_ops, &op1);
        opbuf_push(out_ops, &op2);
        combat_pushes = 2;
    } else if (!has_custom_track && anim && strcmp(anim, "death") == 0) {
        float p = fmodf(phase, 1.0f); if (p < 0.0f) p += 1.0f;
        float cu = fminf(1.0f, p / 0.58f);
        float collapse = cu * cu * (3.0f - 2.0f * cu);
        float piv_y = 0.12f;
        float p1[6] = {0.0f, piv_y - 0.04f * collapse, -0.10f * collapse, -1.28f * collapse, 0.0f, 0.18f * collapse};
        float p2[6] = {0.0f, -piv_y, 0.0f, 0.0f, 0.0f, 0.0f};
        FFOp op1 = make_op(FF_OP_PUSH_EULER, 0, p1, 6);
        FFOp op2 = make_op(FF_OP_PUSH_EULER, 0, p2, 6);
        opbuf_push(out_ops, &op1);
        opbuf_push(out_ops, &op2);
        combat_pushes = 2;
    }

    if (fabsf(y_shift) > 1e-6f) {
        float p[6] = {0.0f, y_shift, 0.0f, 0.0f, 0.0f, 0.0f};
        FFOp op = make_op(FF_OP_PUSH_EULER, 0, p, 6);
        opbuf_push(out_ops, &op);
    }

    int emitted_count = 0;
    int np = parts->u.arr.count;
    for (int i = 0; i < np; ++i) {
        out_ops->source_index=i;
        const JVal* part = parts->u.arr.items[i];
        const char* id=j_str(j_obj_get(part,"id"),NULL);
        const JVal* constraint=j_obj_get(part,"constraint");
        int start=out_ops->count;
        if (constraint) {
            FFOp offset=make_op(FF_OP_PUSH_EULER,0,NULL,0);
            opbuf_push(out_ops,&offset);
        }
        int emitted=compile_node(part,params,param_override,mats,pose,out_ops);
        if (out_ops->error[0]) return -1;
        if (!emitted) { out_ops->count=start; continue; }
        if (find_part(out_ops,id)) { problem(out_ops,"duplicate id",id); return -1; }
        FFPart* rec=&out_ops->parts[out_ops->n_parts];
        if (constraint) {
            FFOp pop=make_op(FF_OP_POP_P,0,NULL,0);
            opbuf_push(out_ops,&pop);
            FFBounds local;
            if (!ff_bounds(out_ops->data+start,out_ops->count-start,&local)) {
                problem(out_ops,"invalid constrained geometry",id); return -1;
            }
            if (!place(out_ops,constraint,&local,out_ops->data[start].p)) return -1;
        }
        if (!ff_bounds(out_ops->data+start,out_ops->count-start,&rec->bounds)) {
            problem(out_ops,"invalid dimensions or transform depth",id); return -1;
        }
        rec->id=id; rec->start=start; rec->count=out_ops->count-start;
        ++out_ops->n_parts;
        if (only_part_id && (!id || strcmp(only_part_id,id))) { out_ops->count=start; continue; }
        {
            emitted_count++;
            if (emitted_count > 1) {
                const char* cop = j_str(j_obj_get(part, "op"), "union");
                float ck = res_float(part, "k", 0.06f, params, param_override, pose);
                FFOp op = make_op(map_csg_op(cop), 0, &ck, 1);
                opbuf_push(out_ops, &op);
            }
        }
    }

    if (fabsf(y_shift) > 1e-6f) {
        FFOp op = make_op(FF_OP_POP_P, 0, NULL, 0);
        opbuf_push(out_ops, &op);
    }
    for (int i = 0; i < combat_pushes; ++i) {
        FFOp op = make_op(FF_OP_POP_P, 0, NULL, 0);
        opbuf_push(out_ops, &op);
    }
    if (!ff_bounds(out_ops->data,out_ops->count,&out_ops->bounds)) {
        problem(out_ops,"empty selection or invalid geometry stack",only_part_id);
        return -1;
    }
    return 0;
}

int ff_compile_blueprint(const JVal* bp, const char* anim, float phase,
                         float y_shift, const char* only_part_id,
                         FFOpBuf* out_ops, FFPose* out_pose) {
    return ff_compile_blueprint_ex(bp, anim, phase, y_shift, only_part_id, NULL, NULL, out_ops, out_pose);
}

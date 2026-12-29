#include "ff_platform.h"
#include "ff_scene.h"
#include "ff_compiler.h"
#include "ff_png.h"
#include "ff_solver.h"
#include "ff_v3_kernel.h"
#include <ctype.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static void quoted(const char* s) {
    putchar('"');
    for (const unsigned char* p=(const unsigned char*)s; *p; ++p) {
        if (*p=='"' || *p=='\\') putchar('\\');
        if (*p<32) printf("\\u%04x",*p); else putchar(*p);
    }
    putchar('"');
}

static int fail(const char* message) {
    printf("{\"ok\":false,\"error\":"); quoted(message); puts("}");
    return 1;
}

static JVal* read_input(const char* path) {
    if (strcmp(path,"-")) return j_parse_file(path);
    size_t len=0;
    char* buf=NULL;
    size_t capacity=0;
    char block[4096];
    size_t n;
    while ((n=fread(block,1,sizeof(block),stdin)) != 0) {
        if (len > SIZE_MAX-n-1) { free(buf); return NULL; }
        if (len+n+1 > capacity) {
            capacity = (len+n+1 <= SIZE_MAX/2) ? (len+n+1)*2 : len+n+1;
            char* next = realloc(buf,capacity);
            if (!next) { free(buf); return NULL; }
            buf=next;
        }
        memcpy(buf+len,block,n);
        len+=n;
    }
    if (!len || ferror(stdin)) { free(buf); return NULL; }
    buf[len]=0;
    JVal* bp=j_parse_str(buf,len);
    free(buf);
    return bp;
}

static void print_bounds(const FFBounds* b) {
    printf("[[%.6g,%.6g,%.6g],[%.6g,%.6g,%.6g]]",b->lo[0],b->lo[1],b->lo[2],b->hi[0],b->hi[1],b->hi[2]);
}

typedef struct {
    int w,h,style,draft,mem_cache,size_set,anim_set;
    float az,el,phase;
    uint32_t channels;
    const char *out,*anim,*part;
} Options;

static int parse_style(const char* v, int* out_style) {
    if (!strcmp(v,"legacy") || !strcmp(v,"default") || !strcmp(v,"0")) { *out_style=0; return 1; }
    if (!strcmp(v,"pixel") || !strcmp(v,"1")) { *out_style=1; return 1; }
    if (!strcmp(v,"cel") || !strcmp(v,"2")) { *out_style=2; return 1; }
    if (!strcmp(v,"painterly") || !strcmp(v,"3")) { *out_style=3; return 1; }
    if (!strcmp(v,"clay") || !strcmp(v,"4")) { *out_style=4; return 1; }
    if (!strcmp(v,"ink") || !strcmp(v,"5")) { *out_style=5; return 1; }
    if (!strcmp(v,"watercolor") || !strcmp(v,"6")) { *out_style=6; return 1; }
    if (!strcmp(v,"hd2d") || !strcmp(v,"7")) { *out_style=7; return 1; }
    return 0;
}

static int number(const char* arg, float* dst) {
    char* end;
    float n=strtof(arg,&end);
    if (end==arg || *end || !(n>=-3600 && n<=3600)) return 0;
    *dst=n;
    return 1;
}

static int configure(Options* o, const JVal* camera, int argc, char** argv) {
    const char* mc_env=getenv("FF_MEM_CACHE");
    *o=(Options){.w=(int)j_num(j_obj_get(camera,"width"),512), .h=(int)j_num(j_obj_get(camera,"height"),512),
                 .az=(float)j_num(j_obj_get(camera,"azimuth_deg"),26),.el=(float)j_num(j_obj_get(camera,"elevation_deg"),22),.anim="idle",
                 .mem_cache=(mc_env && !strcmp(mc_env,"1")) ? 1 : 0};
    for (int i=3; i<argc; ++i) {
        const char* k=argv[i];
        if (!strcmp(k,"--draft")) { o->draft=1; continue; }
        if (!strcmp(k,"--pixel")) { o->style=1; continue; }
        if (!strcmp(k,"--mem-cache")) { o->mem_cache=1; continue; }
        if (!strcmp(k,"--no-mem-cache")) { o->mem_cache=0; continue; }
        if (!strcmp(k,"--gpu") || !strcmp(k,"--no-gpu") || !strcmp(k,"--cpu")) continue;
        if (++i==argc) return 0;
        const char* v=argv[i];
        if (!strcmp(k,"--out")) o->out=v;
        else if (!strcmp(k,"--anim")) { o->anim=v; o->anim_set=1; }
        else if (!strcmp(k,"--part")) o->part=v;
        else if (!strcmp(k,"--style")) { if (!parse_style(v,&o->style)) return 0; }
        else if (!strcmp(k,"--size")) {
            char tail;
            int sq=0;
            if (sscanf(v,"%dx%d%c",&o->w,&o->h,&tail)==2) {
                o->size_set=1;
            } else if (sscanf(v,"%d%c",&sq,&tail)==1) {
                o->w=sq; o->h=sq; o->size_set=1;
            } else return 0;
        } else if (!strcmp(k,"--az")) { if (!number(v,&o->az)) return 0; }
        else if (!strcmp(k,"--el")) { if (!number(v,&o->el)) return 0; }
        else if (!strcmp(k,"--phase")) { if (!number(v,&o->phase)) return 0; }
        else if (!strcmp(k,"--channels")) { if (!ff_parse_channels(v,&o->channels)) return 0; }
        else return 0;
    }
    if (o->w<16 || o->h<16 || o->w>4096 || o->h>4096 || o->el < -90 || o->el > 90 ||
        o->phase<0 || o->phase>1) return 0;
    if (o->draft) {
        float scale=fminf(1,256.0f/fmaxf(o->w,o->h));
        o->w=fmaxf(1,roundf(o->w*scale)); o->h=fmaxf(1,roundf(o->h*scale));
    }
    return 1;
}

static void fit_camera(const Options* o, const JVal* camera, const FFBounds* b, FFCam* cam) {
    float span=ff_span(b), center[3], dims[3], target[3];
    const JVal* aim=j_obj_get(camera,"target");
    for (int i=0; i<3; ++i) {
        dims[i]=b->hi[i]-b->lo[i];
        center[i]=(b->hi[i]+b->lo[i])*0.5f;
        target[i]=o->part ? center[i] : j_num(j_arr_get(aim,i),center[i]);
    }
    ff_cam_init(cam,o->az,o->el,1,target,o->w,o->h,12);
    float x=0,y=0,depth=span*2+1;
    for (int i=0; i<3; ++i) {
        float extent=dims[i]+2*fabsf(target[i]-center[i]);
        x+=extent*fabsf(cam->right[i]); y+=extent*fabsf(cam->up[i]);
        depth+=fabsf(target[i]-center[i]);
    }
    float size=fmaxf(x*o->h/o->w,y)/0.90f;
    float manual=j_num(j_obj_get(camera,"ortho_height"),0);
    if (!o->part && manual>0) size=manual;
    ff_cam_init(cam,o->az,o->el,size,target,o->w,o->h,depth);
}

static void derive_channel_path(const char* out_png, const char* suffix, char* dst, size_t cap) {
    size_t len=strlen(out_png);
    size_t stem=(len>=4 && !strcmp(out_png+len-4,".png")) ? len-4 : len;
    snprintf(dst,cap,"%.*s_%s.png",(int)stem,out_png,suffix);
}

static int render(const Options* o, FFOpBuf* ops, const FFCam* view, int* counts, int rect[4], float depth_range[2]) {
    int pixels=o->w*o->h;
    uint8_t* rgba=malloc((size_t)pixels*4);
    int32_t* ids=malloc((size_t)pixels*sizeof(int32_t));
    float* depth=(o->channels & (FF_CH_DEPTH | FF_CH_ID)) ? malloc((size_t)pixels*sizeof(float)) : NULL;
    float* normal_xyz=(o->channels & FF_CH_NORMAL) ? malloc((size_t)pixels*3*sizeof(float)) : NULL;
    uint8_t* albedo=(o->channels & FF_CH_ALBEDO) ? malloc((size_t)pixels*4) : NULL;
    float* emissive_rgb=(o->channels & FF_CH_EMISSIVE) ? malloc((size_t)pixels*3*sizeof(float)) : NULL;
    uint8_t* enc=o->channels ? malloc((size_t)pixels*4) : NULL;
    if (!rgba || !ids ||
        ((o->channels & (FF_CH_DEPTH | FF_CH_ID)) && !depth) ||
        ((o->channels & FF_CH_NORMAL) && !normal_xyz) ||
        ((o->channels & FF_CH_ALBEDO) && !albedo) ||
        ((o->channels & FF_CH_EMISSIVE) && !emissive_rgb) ||
        (o->channels && !enc)) {
        free(rgba); free(ids); free(depth); free(normal_xyz); free(albedo); free(emissive_rgb); free(enc);
        return -3;
    }
    float params[16],lo[3],hi[3];
    ff_cam_to_params(view,params);
    for (int j=0;j<3;++j) {
        lo[j]=ops->bounds.lo[j]-view->ortho_height*0.02f;
        hi[j]=ops->bounds.hi[j]+view->ortho_height*0.02f;
    }
    for (int i=0; i<ops->n_parts; ++i) {
        const FFPart* p=ops->parts+i;
        if (o->part && (!p->id || strcmp(o->part,p->id))) continue;
        for (int k=p->start; k<p->start+p->count; ++k)
            if (ops->data[k].mat_id>0) ops->data[k].mat_id |= (i+1)<<16;
    }
    int ssaa=(o->draft || pixels>1024*1024) ? 1 : 2;
    if (o->mem_cache && !ff_gpu_is_active()) {
        FFFieldCache* cache=ff_field_cache_create(ops->data,ops->count,lo,hi,1,10);
        ff_render_scene_cached_em(cache,NULL,params,lo,hi,o->style,ssaa,1,1,10,rgba,depth,ids,normal_xyz,albedo,emissive_rgb);
        ff_field_cache_destroy(cache);
    } else {
        ff_render_scene_ex_em(ops->data,ops->count,params,lo,hi,o->style,ssaa,1,1,10,rgba,depth,ids,normal_xyz,albedo,emissive_rgb);
    }
    rect[0]=o->w; rect[1]=o->h;
    for (int i=0; i<pixels; ++i) {
        if (!rgba[i*4+3]) continue;
        int x=i%o->w, y=i/o->w, id=ids[i]>>16;
        if (id>0 && id<=ops->n_parts) counts[id-1]++;
        if (x<rect[0]) rect[0]=x;
        if (y<rect[1]) rect[1]=y;
        if (x+1>rect[2]) rect[2]=x+1;
        if (y+1>rect[3]) rect[3]=y+1;
    }
    int rc=rect[2] ? ff_write_png_rgba(o->out,rgba,o->w,o->h) : -2;
    if (rc==0 && o->channels) {
        char ch_path[1024];
        if (!rc && (o->channels & FF_CH_NORMAL)) {
            ff_encode_normal_rgba(normal_xyz,rgba,pixels,enc);
            derive_channel_path(o->out,"normal",ch_path,sizeof(ch_path));
            if (ff_write_png_rgba(ch_path,enc,o->w,o->h)!=0) rc=-1;
        }
        if (!rc && (o->channels & FF_CH_DEPTH)) {
            depth_range[0]=1e9f; depth_range[1]=-1e9f;
            ff_compute_depth_range(depth,pixels,&depth_range[0],&depth_range[1]);
            if (depth_range[0]>depth_range[1]) { depth_range[0]=0.0f; depth_range[1]=0.0f; }
            ff_encode_depth_rgba(depth,rgba,pixels,depth_range[0],depth_range[1],enc);
            derive_channel_path(o->out,"depth",ch_path,sizeof(ch_path));
            if (ff_write_png_rgba(ch_path,enc,o->w,o->h)!=0) rc=-1;
        }
        if (!rc && (o->channels & FF_CH_MASK)) {
            ff_encode_mask_rgba(rgba,pixels,enc);
            derive_channel_path(o->out,"mask",ch_path,sizeof(ch_path));
            if (ff_write_png_rgba(ch_path,enc,o->w,o->h)!=0) rc=-1;
        }
        if (!rc && (o->channels & FF_CH_ID)) {
            ff_encode_id_rgba(ids,depth,pixels,enc);
            derive_channel_path(o->out,"id",ch_path,sizeof(ch_path));
            if (ff_write_png_rgba(ch_path,enc,o->w,o->h)!=0) rc=-1;
        }
        if (!rc && (o->channels & FF_CH_ALBEDO)) {
            derive_channel_path(o->out,"albedo",ch_path,sizeof(ch_path));
            if (ff_write_png_rgba(ch_path,albedo,o->w,o->h)!=0) rc=-1;
        }
        if (!rc && (o->channels & FF_CH_EMISSIVE)) {
            ff_encode_emissive_rgba(emissive_rgb,rgba,pixels,enc);
            derive_channel_path(o->out,"emissive",ch_path,sizeof(ch_path));
            if (ff_write_png_rgba(ch_path,enc,o->w,o->h)!=0) rc=-1;
        }
    }
    free(rgba); free(ids); free(depth); free(normal_xyz); free(albedo); free(emissive_rgb); free(enc);
    return rc;
}

// The v3 sanctuary is a parameterized recipe, not an empty parts blueprint.
static int legacy_heaven(const JVal* bp) {
    return !j_obj_get(bp,"parts") &&
           !strcmp(j_str(j_obj_get(bp,"category"),""),"scene") &&
           !strcmp(j_str(j_obj_get(bp,"name"),""),"heaven_sanctuary");
}

static int process_heaven(const JVal* bp, const JVal* camera, const Options* o, int draw) {
    static const char* keys[] = {"plaza_half_w","plaza_half_d","obelisk_height","halo_radius","gold_inlay_scale"};
    static const float defaults[] = {11.4f,4.4f,3.25f,1.32f,1.0f};
    // This recipe's scenery has fixed landmark positions and a fixed raymarch volume.
    static const float min_values[] = {0.25f,0.25f,0.25f,0.10f,0.10f};
    static const float max_values[] = {13.0f,6.0f,4.0f,1.8f,4.0f};
    const FFBounds volume={{-13.8f,-6.2f,-8.5f},{13.8f,6.2f,8.5f}};
    const JVal* params=j_obj_get(bp,"params");
    if (params && params->type!=J_OBJ) return fail("heaven_sanctuary: params must be an object");
    if (o->part || strcmp(o->anim,"idle") || o->phase || o->style || o->channels)
        return fail("heaven_sanctuary is static: omit --part, --pixel, --style, --channels and animation overrides; use parts for editable geometry");
    float cfg[5];
    for (int i=0;i<5;++i) {
        const JVal* v=j_obj_get(params,keys[i]);
        double x=j_num(v,defaults[i]);
        if ((v && v->type!=J_NUM) || !(x>=min_values[i] && x<=max_values[i])) {
            char msg[128];
            snprintf(msg,sizeof(msg),"heaven_sanctuary: params.%s must be a number in [%.3g, %.3g]",keys[i],min_values[i],max_values[i]);
            return fail(msg);
        }
        cfg[i]=(float)x;
    }
    FFCam view;
    fit_camera(o,camera,&volume,&view);
    int rect[4]={o->w,o->h,0,0};
    int hits=0;
    if (draw) {
        const int pixels=o->w*o->h;
        uint8_t* rgba=calloc((size_t)pixels,4);
        if (!rgba) return fail("heaven_sanctuary: out of memory");
        float cp[16];
        ff_cam_to_params(&view,cp);
        ff_render_heaven_sanctuary(cfg,cp,10,NULL,NULL,rgba,NULL,NULL);
        for (int i=0;i<pixels;++i) {
            if (!rgba[i*4+3]) continue;
            int x=i%o->w,y=i/o->w;
            if (x<rect[0]) rect[0]=x;
            if (y<rect[1]) rect[1]=y;
            if (x+1>rect[2]) rect[2]=x+1;
            if (y+1>rect[3]) rect[3]=y+1;
            hits++;
        }
        if (!hits) { free(rgba); return fail("empty render: check heaven_sanctuary camera or remove its fixed target and ortho_height"); }
        const int rc=ff_write_png_rgba(o->out,rgba,o->w,o->h);
        free(rgba);
        if (rc) return fail("heaven_sanctuary: could not write PNG; check --out and its directory");
    }
    printf("{\"ok\":true,\"recipe\":\"heaven_sanctuary\",\"size\":[%d,%d],\"bounds_kind\":\"render_volume\",\"bounds\":",o->w,o->h);
    print_bounds(&volume);
    printf(",\"camera\":{\"azimuth_deg\":%.6g,\"elevation_deg\":%.6g,\"ortho_height\":%.7g,\"target\":[%.7g,%.7g,%.7g]}",
           o->az,o->el,view.ortho_height,view.target[0],view.target[1],view.target[2]);
    float xy[2], zero[3]={0};
    ff_cam_project(&view,zero,xy);
    printf(",\"origin_px\":[%.2f,%.2f],\"part_inspection\":false,\"parts\":[],\"params\":{",xy[0],xy[1]);
    for (int i=0;i<5;++i) printf("%s\"%s\":%.6g",i?",":"",keys[i],cfg[i]);
    putchar('}');
    if (draw) {
        printf(",\"png\":"); quoted(o->out);
        printf(",\"content_xywh\":[%d,%d,%d,%d],\"visible_px\":%d,\"touches_edge\":%s",rect[0],rect[1],rect[2]-rect[0],rect[3]-rect[1],hits,
               !rect[0]||!rect[1]||rect[2]==o->w||rect[3]==o->h ? "true" : "false");
    }
    puts("}");
    return 0;
}

static int point(const JVal* p) {
    if (j_arr_len(p)!=3) return 0;
    for (int i=0;i<3;++i) if (j_arr_get(p,i)->type!=J_NUM) return 0;
    return 1;
}

static double scene_now_ms(void) {
    return ff_monotonic_seconds() * 1000.0;
}

static uint16_t glyph3x5(char ch) {
    static const uint16_t dig[10] = {
        0x7B6F,0x2492,0x73E7,0x72CF,0x5BC9,0x79CF,0x79EF,0x7249,0x7BEF,0x7BCF
    };
    static const uint16_t alpha[26] = {
        0x7BED,0x6BEB,0x7927,0x6B6E,0x79E7,0x79E4,0x796F,0x5BED,0x7497,0x124E,
        0x5BAD,0x4927,0x5FFD,0x5FED,0x7B6F,0x7BC8,0x7B7F,0x7BAD,0x79CF,0x7492,
        0x5B6F,0x5B6A,0x5BFF,0x5AAD,0x5AA2,0x72A7
    };
    unsigned char u = (unsigned char)toupper((unsigned char)ch);
    if (u >= '0' && u <= '9') return dig[u - '0'];
    if (u >= 'A' && u <= 'Z') return alpha[u - 'A'];
    if (u == '-') return 0x01C0;
    if (u == '_') return 0x0007;
    if (u == '.') return 0x0002;
    if (u == '/') return 0x12A4;
    if (u == ':') return 0x0410;
    return 0;
}

static void draw_label_rgba(uint8_t* dst, int dw, int dh, int x0, int y0, const char* text, int scale) {
    int cx = x0;
    for (const char* p = text; *p; ++p) {
        uint16_t g = glyph3x5(*p);
        for (int gy = 0; gy < 5; ++gy) {
            for (int gx = 0; gx < 3; ++gx) {
                if (!((g >> (14 - (gy * 3 + gx))) & 1)) continue;
                for (int sy = 0; sy < scale; ++sy) {
                    int py = y0 + gy * scale + sy;
                    if (py < 0 || py >= dh) continue;
                    for (int sx = 0; sx < scale; ++sx) {
                        int px = cx + gx * scale + sx;
                        if (px < 0 || px >= dw) continue;
                        uint8_t* o = dst + ((size_t)py * dw + px) * 4;
                        o[0] = 232; o[1] = 236; o[2] = 244; o[3] = 255;
                    }
                }
            }
        }
        cx += 4 * scale;
    }
}

typedef struct {
    float fill_pct;
    int touches_edge;
    float emissive_clip_pct;
    float dark_readability;
    int visible_px;
} InspectCellMetrics;

static void inspect_analyze_rgba(const uint8_t* rgba, int w, int h, InspectCellMetrics* m) {
    int total = w * h, vis = 0, edge = 0, clip = 0, dark_cnt = 0;
    double dark_luma_sum = 0.0;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const uint8_t* p = rgba + ((size_t)y * w + x) * 4;
            if (p[3] <= 16) continue;
            vis++;
            if (x == 0 || y == 0 || x == w - 1 || y == h - 1) edge = 1;
            if (p[0] >= 250 && p[1] >= 242 && p[2] >= 215) clip++;
            double luma = (0.2126 * p[0] + 0.7152 * p[1] + 0.0722 * p[2]) / 255.0;
            if (luma < 0.45) { dark_cnt++; dark_luma_sum += luma; }
        }
    }
    m->visible_px = vis;
    m->fill_pct = total > 0 ? 100.0f * (float)vis / (float)total : 0.0f;
    m->touches_edge = edge;
    m->emissive_clip_pct = vis > 0 ? 100.0f * (float)clip / (float)vis : 0.0f;
    m->dark_readability = dark_cnt > 0 ? (float)(dark_luma_sum / (double)dark_cnt) : 0.0f;
}

static void blit_cell_rgba(uint8_t* sheet, int sw, int sh, int ox, int oy, int cell,
                           const uint8_t* src, int src_w, int src_h, const char* label) {
    int hdr = 22;
    for (int y = 0; y < hdr; ++y) {
        int py = oy + y;
        if (py < 0 || py >= sh) continue;
        for (int x = 0; x < cell; ++x) {
            int px = ox + x;
            if (px < 0 || px >= sw) continue;
            uint8_t* o = sheet + ((size_t)py * sw + px) * 4;
            o[0] = 32; o[1] = 36; o[2] = 46; o[3] = 255;
        }
    }
    draw_label_rgba(sheet, sw, sh, ox + 6, oy + 6, label, 2);
    for (int y = 0; y < cell; ++y) {
        int py = oy + hdr + y;
        if (py < 0 || py >= sh) continue;
        int sy = (int)((long long)y * src_h / cell);
        if (sy >= src_h) sy = src_h - 1;
        for (int x = 0; x < cell; ++x) {
            int px = ox + x;
            if (px < 0 || px >= sw) continue;
            int sx = (int)((long long)x * src_w / cell);
            if (sx >= src_w) sx = src_w - 1;
            int chk = ((x >> 4) ^ (y >> 4)) & 1;
            uint8_t bg_r = chk ? 38 : 30;
            uint8_t bg_g = chk ? 41 : 33;
            uint8_t bg_b = chk ? 50 : 41;
            const uint8_t* s = src + ((size_t)sy * src_w + sx) * 4;
            float a = s[3] / 255.0f;
            uint8_t* o = sheet + ((size_t)py * sw + px) * 4;
            o[0] = (uint8_t)(s[0] * a + bg_r * (1.0f - a) + 0.5f);
            o[1] = (uint8_t)(s[1] * a + bg_g * (1.0f - a) + 0.5f);
            o[2] = (uint8_t)(s[2] * a + bg_b * (1.0f - a) + 0.5f);
            o[3] = 255;
        }
    }
}

static int run_inspect_sheet(const JVal* bp, const JVal* camera, const Options* o) {
    double t0 = scene_now_ms();
    int cell = o->size_set ? o->w : 256;
    if (cell < 64) cell = 64;
    if (cell > 512) cell = 512;
    const char* anim_name = o->anim;
    if (!o->anim_set) {
        const JVal* anims = j_obj_get(bp, "animations");
        const JVal* tracks = j_obj_get(bp, "tracks");
        if (j_obj_get(anims, "walk") || j_obj_get(tracks, "walk")) anim_name = "walk";
        else if (j_obj_get(anims, "move") || j_obj_get(tracks, "move")) anim_name = "move";
        else anim_name = "idle";
    }
    if (strcmp(anim_name,"idle") && strcmp(anim_name,"hit") && strcmp(anim_name,"death") &&
        !j_obj_get(j_obj_get(bp,"animations"),anim_name) && !j_obj_get(j_obj_get(bp,"tracks"),anim_name))
        return fail("unknown animation");

    FFMatTable mats;
    ff_load_blueprint_materials(bp, NULL, &mats);
    FFVolumetricAura va;
    int has_aura = ff_parse_volumetric_aura(bp, &va);
    int grounded = j_bool(j_obj_get(bp, "grounded"), 1);

    FFOpBuf idle_ops;
    if (ff_compile_blueprint_ex(bp, "idle", 0.0f, 0, o->part, &mats, NULL, &idle_ops, NULL) != 0) {
        ff_opbuf_free(&idle_ops);
        return fail(idle_ops.error);
    }
    float idle_min_y = idle_ops.bounds.lo[1];
    FFBounds cam_bounds = idle_ops.bounds;
    if (has_aura) {
        float pad_xz = va.thickness + 0.14f;
        float pad_up = va.rise + va.thickness * 0.85f;
        cam_bounds.lo[0] -= pad_xz; cam_bounds.hi[0] += pad_xz;
        cam_bounds.lo[2] -= pad_xz; cam_bounds.hi[2] += pad_xz;
        cam_bounds.hi[1] += pad_up;
    }

    int cols = 4, rows = (o->style == 1) ? 3 : 2;
    int pad = 8, hdr = 22;
    int sw = cols * cell + (cols + 1) * pad;
    int sh = rows * (cell + hdr) + (rows + 1) * pad;
    uint8_t* sheet = malloc((size_t)sw * sh * 4);
    uint8_t* cell_rgba = malloc((size_t)cell * cell * 4);
    if (!sheet || !cell_rgba) {
        free(sheet); free(cell_rgba); ff_opbuf_free(&idle_ops);
        return fail("out of memory");
    }
    for (int i = 0; i < sw * sh; ++i) {
        sheet[i*4+0] = 20; sheet[i*4+1] = 22; sheet[i*4+2] = 28; sheet[i*4+3] = 255;
    }

    int gpu_used = ff_gpu_is_active();
    float lo[3], hi[3];
    for (int j = 0; j < 3; ++j) {
        lo[j] = idle_ops.bounds.lo[j] - 0.12f;
        hi[j] = idle_ops.bounds.hi[j] + 0.12f;
    }
    if (has_aura) { va.phase = 0.0f; ff_set_volumetric_aura(&va); }
    else ff_set_volumetric_aura(NULL);

    FFFieldCache* idle_cache = NULL;
    if (!gpu_used) {
        idle_cache = ff_field_cache_create(idle_ops.data, idle_ops.count, lo, hi, 1, 10);
    }

    int sheet_style = (o->style == 1) ? 0 : o->style;
    const float turn_az[4] = {0.0f, 90.0f, 180.0f, 270.0f};
    const char* turn_lbl[4] = {"0 FRONT", "90 RIGHT", "180 BACK", "270 LEFT"};
    double fill_sum = 0.0, dark_sum = 0.0;
    float max_em_clip = 0.0f;
    int touches_any = 0, dark_valid = 0;

    for (int c = 0; c < 4; ++c) {
        Options co = *o;
        co.w = cell; co.h = cell; co.az = turn_az[c];
        FFCam view;
        fit_camera(&co, camera, &cam_bounds, &view);
        float params[16];
        ff_cam_to_params(&view, params);
        if (idle_cache) {
            ff_render_scene_cached_em(idle_cache, NULL, params, lo, hi, sheet_style, 1, 1, 1, 10, cell_rgba, NULL, NULL, NULL, NULL, NULL);
        } else {
            ff_render_scene_ex_em(idle_ops.data, idle_ops.count, params, lo, hi, sheet_style, 1, 1, 1, 10, cell_rgba, NULL, NULL, NULL, NULL, NULL);
        }
        InspectCellMetrics cm;
        inspect_analyze_rgba(cell_rgba, cell, cell, &cm);
        fill_sum += cm.fill_pct;
        if (cm.touches_edge) touches_any = 1;
        if (cm.emissive_clip_pct > max_em_clip) max_em_clip = cm.emissive_clip_pct;
        if (cm.dark_readability > 0.0f) { dark_sum += cm.dark_readability; dark_valid++; }
        blit_cell_rgba(sheet, sw, sh, pad + c * (cell + pad), pad, cell, cell_rgba, cell, cell, turn_lbl[c]);
    }

    if (rows == 3) {
        int ps = cell < 80 ? cell : 80;
        uint8_t* px_rgba = malloc((size_t)ps * ps * 4);
        const char* px_lbl[4] = {"PX 0", "PX 90", "PX 180", "PX 270"};
        if (px_rgba) {
            for (int c = 0; c < 4; ++c) {
                Options co = *o;
                co.w = ps; co.h = ps; co.az = turn_az[c];
                FFCam view;
                fit_camera(&co, camera, &cam_bounds, &view);
                float params[16];
                ff_cam_to_params(&view, params);
                if (idle_cache) {
                    ff_render_scene_cached_em(idle_cache, NULL, params, lo, hi, 1, 1, 1, 1, 10, px_rgba, NULL, NULL, NULL, NULL, NULL);
                } else {
                    ff_render_scene_ex_em(idle_ops.data, idle_ops.count, params, lo, hi, 1, 1, 1, 1, 10, px_rgba, NULL, NULL, NULL, NULL, NULL);
                }
                blit_cell_rgba(sheet, sw, sh, pad + c * (cell + pad), pad + 2 * (cell + hdr + pad), cell, px_rgba, ps, ps, px_lbl[c]);
            }
            free(px_rgba);
        }
    }
    if (idle_cache) ff_field_cache_destroy(idle_cache);

    const float phases[4] = {0.0f, 0.25f, 0.50f, 0.75f};
    const int fidx[4] = {0, 2, 4, 6};
    float min_y_pf[4] = {0};
    float foot_float_max = 0.0f;
    int airborne_frames = 0;

    Options anim_o = *o;
    anim_o.w = cell; anim_o.h = cell;
    FFCam anim_view;
    fit_camera(&anim_o, camera, &cam_bounds, &anim_view);
    float anim_params[16];
    ff_cam_to_params(&anim_view, anim_params);

    for (int k = 0; k < 4; ++k) {
        FFOpBuf aops;
        if (ff_compile_blueprint_ex(bp, anim_name, phases[k], 0, o->part, &mats, NULL, &aops, NULL) != 0) {
            ff_opbuf_free(&aops);
            continue;
        }
        min_y_pf[k] = aops.bounds.lo[1];
        float dy = min_y_pf[k] - idle_min_y;
        if (dy > foot_float_max) foot_float_max = dy;
        if (dy > 0.04f) airborne_frames++;
        if (has_aura) { va.phase = phases[k]; ff_set_volumetric_aura(&va); }
        float alo[3], ahi[3];
        for (int j = 0; j < 3; ++j) {
            alo[j] = aops.bounds.lo[j] - 0.12f;
            ahi[j] = aops.bounds.hi[j] + 0.12f;
        }
        ff_render_scene_ex_em(aops.data, aops.count, anim_params, alo, ahi, sheet_style, 1, 1, 1, 10, cell_rgba, NULL, NULL, NULL, NULL, NULL);
        InspectCellMetrics cm;
        inspect_analyze_rgba(cell_rgba, cell, cell, &cm);
        if (cm.touches_edge) touches_any = 1;
        if (cm.emissive_clip_pct > max_em_clip) max_em_clip = cm.emissive_clip_pct;
        char lbl[32];
        snprintf(lbl, sizeof(lbl), "%s F%d", anim_name, fidx[k]);
        blit_cell_rgba(sheet, sw, sh, pad + k * (cell + pad), pad + (cell + hdr + pad), cell, cell_rgba, cell, cell, lbl);
        ff_opbuf_free(&aops);
    }
    ff_set_volumetric_aura(NULL);

    int rc = ff_write_png_rgba(o->out, sheet, sw, sh);
    double elapsed_ms = scene_now_ms() - t0;
    free(sheet); free(cell_rgba);
    if (rc) { ff_opbuf_free(&idle_ops); return fail("could not write inspect sheet PNG"); }

    float avg_fill = (float)(fill_sum / 4.0);
    float dark_read = dark_valid > 0 ? (float)(dark_sum / (double)dark_valid) : 0.0f;
    const char* ground_verdict = (!grounded || (foot_float_max <= 0.05f && airborne_frames == 0)) ? "PASS" : "WARN";

    printf("{\"ok\":true,\"png\":"); quoted(o->out);
    printf(",\"sheet_size\":[%d,%d],\"cell_size\":%d,\"rows\":%d,\"anim\":", sw, sh, cell, rows); quoted(anim_name);
    printf(",\"render_ms\":%.1f,\"gpu_used\":%s,\"nodes\":%d,\"parts_count\":%d,\"bounds\":",
           elapsed_ms, ff_gpu_used() ? "true" : "false", idle_ops.expanded, idle_ops.n_parts);
    print_bounds(&idle_ops.bounds);
    printf(",\"silhouette_fill_pct\":%.2f,\"touches_edge_any\":%s,\"emissive_clip_pct\":%.2f,\"body_dark_readability\":%.3f",
           avg_fill, touches_any ? "true" : "false", max_em_clip, dark_read);
    printf(",\"anim_foot_audit\":{\"grounded\":%s,\"idle_min_y\":%.4f,\"min_y_per_frame\":[%.4f,%.4f,%.4f,%.4f],\"foot_float_max\":%.4f,\"airborne_frames\":%d,\"grounded_verdict\":\"%s\"}",
           grounded ? "true" : "false", idle_min_y, min_y_pf[0], min_y_pf[1], min_y_pf[2], min_y_pf[3],
           foot_float_max, airborne_frames, ground_verdict);
    printf(",\"warnings\":[");
    int nw = 0;
    if (touches_any) { printf("%s\"silhouette_clipped_at_edge\"", nw++ ? "," : ""); }
    if (avg_fill < 12.0f) { printf("%s\"silhouette_too_small\"", nw++ ? "," : ""); }
    if (avg_fill > 78.0f) { printf("%s\"silhouette_too_tight\"", nw++ ? "," : ""); }
    if (max_em_clip > 35.0f) { printf("%s\"emissive_clip_high\"", nw++ ? "," : ""); }
    if (dark_read < 0.08f) { printf("%s\"dark_body_crushed\"", nw++ ? "," : ""); }
    if (grounded && airborne_frames > 0) { printf("%s\"foot_floating_in_anim\"", nw++ ? "," : ""); }
    puts("]}");
    ff_opbuf_free(&idle_ops);
    return 0;
}

static int process(int argc, char** argv, const JVal* bp) {
    int draw=!strcmp(argv[1],"render");
    const JVal *camera=j_obj_get(bp,"camera"), *anchors=j_obj_get(bp,"anchors");
    if (camera && camera->type!=J_OBJ) return fail("camera must be an object");
    if (j_obj_get(camera,"target") && !point(j_obj_get(camera,"target")))
        return fail("camera.target must be [x,y,z]");
    if (anchors && anchors->type!=J_OBJ) return fail("anchors must map names to [x,y,z]");
    if (anchors) for (int i=0;i<anchors->u.obj.count;++i)
        if (!point(anchors->u.obj.pairs[i].val)) return fail("each anchor must be [x,y,z]");
    Options o;
    if (!configure(&o,camera,argc,argv)) return fail("invalid option, phase or size (16..4096 per side)");
    if (draw && (!o.out || strlen(o.out)<4 || strcmp(o.out+strlen(o.out)-4,".png"))) return fail("render requires --out path.png");
    if (!draw && o.out) {
        if (strlen(o.out)<4 || strcmp(o.out+strlen(o.out)-4,".png")) return fail("inspect --out requires a .png path");
        return run_inspect_sheet(bp,camera,&o);
    }
    if (legacy_heaven(bp)) return process_heaven(bp,camera,&o,draw);
    if (!j_obj_get(bp,"parts") && !strcmp(j_str(j_obj_get(bp,"category"),""),"scene"))
        return fail("unknown scene recipe: use the legacy heaven_sanctuary recipe or supply a nonempty parts array");
    if (strcmp(o.anim,"idle") && strcmp(o.anim,"hit") && strcmp(o.anim,"death") &&
        !j_obj_get(j_obj_get(bp,"animations"),o.anim) && !j_obj_get(j_obj_get(bp,"tracks"),o.anim))
        return fail("unknown animation");
    FFMatTable mats;
    ff_load_blueprint_materials(bp,NULL,&mats);
    FFVolumetricAura va;
    int has_aura = ff_parse_volumetric_aura(bp, &va);
    if (has_aura) {
        va.phase = o.phase;
        ff_set_volumetric_aura(&va);
    } else {
        ff_set_volumetric_aura(NULL);
    }
    FFOpBuf ops;
    if (ff_compile_blueprint_ex(bp,o.anim,o.phase,0,o.part,&mats,NULL,&ops,NULL)!=0) {
        ff_set_volumetric_aura(NULL);
        ff_opbuf_free(&ops);
        return fail(ops.error);
    }
    FFBounds cam_bounds = ops.bounds;
    if (has_aura) {
        float pad_xz = va.thickness + 0.14f;
        float pad_up = va.rise + va.thickness * 0.85f;
        cam_bounds.lo[0] -= pad_xz; cam_bounds.hi[0] += pad_xz;
        cam_bounds.lo[2] -= pad_xz; cam_bounds.hi[2] += pad_xz;
        cam_bounds.hi[1] += pad_up;
    }
    FFCam view;
    fit_camera(&o,camera,&cam_bounds,&view);
    int* counts=calloc(ops.n_parts,sizeof(int));
    if (!counts) { ff_set_volumetric_aura(NULL); ff_opbuf_free(&ops); return fail("out of memory"); }
    int rect[4]={0};
    float depth_range[2]={0.0f,0.0f};
    if (draw) {
        int rc=render(&o,&ops,&view,counts,rect,depth_range);
        ff_set_volumetric_aura(NULL);
        if (rc) {
            free(counts); ff_opbuf_free(&ops);
            if (rc==-3) return fail("out of memory");
            return fail(rc==-2 ? "empty render: check placement, boolean operations or camera" : strerror(errno));
        }
    } else {
        ff_set_volumetric_aura(NULL);
    }
    printf("{\"ok\":true,\"size\":[%d,%d],\"bounds\":",o.w,o.h);
    print_bounds(&ops.bounds);
    printf(",\"camera\":{\"azimuth_deg\":%.6g,\"elevation_deg\":%.6g,\"ortho_height\":%.7g,\"target\":[%.7g,%.7g,%.7g]},",
           o.az,o.el,view.ortho_height,view.target[0],view.target[1],view.target[2]);
    if (draw) {
        printf("\"png\":"); quoted(o.out);
        printf(",\"content_xywh\":[%d,%d,%d,%d],\"touches_edge\":%s,",rect[0],rect[1],rect[2]-rect[0],rect[3]-rect[1],
            !rect[0]||!rect[1]||rect[2]==o.w||rect[3]==o.h ? "true" : "false");
        if (ff_gpu_used()) {
            printf("\"gpu\":true,");
#ifdef _WIN32
            printf("\"gpu_backend\":\"opencl\",\"gpu_device\":");
            quoted(ff_opencl_device());
            printf(",");
#endif
        }
        if (o.mem_cache) printf("\"mem_cache\":true,");
        if (o.channels) {
            static const struct { uint32_t bit; const char* key; } chs[] = {
                {FF_CH_NORMAL,"normal"},{FF_CH_DEPTH,"depth"},{FF_CH_MASK,"mask"},{FF_CH_ID,"id"},{FF_CH_ALBEDO,"albedo"},{FF_CH_EMISSIVE,"emissive"}
            };
            printf("\"channels\":{");
            int first_ch=1;
            for (int c=0; c<6; ++c) {
                if (!(o.channels & chs[c].bit)) continue;
                char ch_path[1024];
                derive_channel_path(o.out,chs[c].key,ch_path,sizeof(ch_path));
                if (!first_ch) putchar(',');
                first_ch=0;
                quoted(chs[c].key); putchar(':'); quoted(ch_path);
            }
            printf("},");
            if (o.channels & FF_CH_DEPTH) printf("\"depth_range\":[%.6g,%.6g],",depth_range[0],depth_range[1]);
        }
    }
    float xy[2], zero[3]={0};
    ff_cam_project(&view,zero,xy);
    printf("\"origin_px\":[%.2f,%.2f],\"anchors_px\":{",xy[0],xy[1]);
    if (anchors && anchors->type==J_OBJ) for (int i=0;i<anchors->u.obj.count;++i) {
        JKV entry=anchors->u.obj.pairs[i];
        float pt[3];
        for (int j=0;j<3;++j) pt[j]=j_num(j_arr_get(entry.val,j),0);
        ff_cam_project(&view,pt,xy);
        if (i) putchar(',');
        quoted(entry.key); printf(":[%.2f,%.2f]",xy[0],xy[1]);
    }
    printf("},\"nodes\":%d,\"parts\":[",ops.expanded);
    int emitted=0;
    for (int i=0; i<ops.n_parts; ++i) {
        const FFPart* part=ops.parts+i;
        if (o.part && (!part->id || strcmp(o.part,part->id))) continue;
        if (emitted++) putchar(',');
        printf("{\"id\":"); quoted(part->id ? part->id : "");
        printf(",\"bounds\":"); print_bounds(&part->bounds);
        if (draw) printf(",\"visible_px\":%d",counts[i]);
        putchar('}');
    }
    puts("]}");
    free(counts); ff_opbuf_free(&ops);
    return 0;
}

// One printable ASCII symbol per pixel. A dot is always transparent.
static int sprite(const JVal* bp, const char* path) {
    const JVal* palette=j_obj_get(bp,"palette");
    const JVal* rows=j_obj_get(bp,"rows");
    int h=j_arr_len(rows);
    size_t w=strlen(j_str(j_arr_get(rows,0),""));
    if (!w || w>4096 || h<1 || h>4096) return fail("sprite rows must be 1..4096 pixels per axis");
    if (!palette || palette->type!=J_OBJ) return fail("sprite needs a palette object");
    uint8_t colors[256][4]={{0}};
    for (int i=0;i<palette->u.obj.count;i++) {
        JKV item=palette->u.obj.pairs[i];
        unsigned char k=item.key[0];
        const char* hex=j_str(item.val,"");
        if (k<33 || k>126 || k=='.' || item.key[1] || colors[k][3])
            return fail("expected unique printable palette symbols except dot");
        if (strlen(hex)!=7 || hex[0]!='#' || strspn(hex+1,"0123456789abcdefABCDEF")!=6)
            return fail("expected #RRGGBB palette colors");
        unsigned long rgb=strtoul(hex+1,NULL,16);
        colors[k][0]=rgb>>16; colors[k][1]=rgb>>8; colors[k][2]=rgb; colors[k][3]=255;
    }
    uint8_t* rgba=malloc(w*h*4);
    if (!rgba) return fail("cannot allocate sprite");
    for (int y=0;y<h;y++) {
        const char* row=j_str(j_arr_get(rows,y),"");
        if (strlen(row)!=w) { free(rgba); return fail("sprite rows must have equal width"); }
        for (size_t x=0;x<w;x++) {
            unsigned char k=row[x];
            if (k!='.' && !colors[k][3]) {
                free(rgba);
                char msg[96];
                snprintf(msg,sizeof(msg),"unknown palette symbol at x=%zu y=%d",x,y);
                return fail(msg);
            }
            memcpy(rgba+(y*w+x)*4,colors[k],4);
        }
    }
    int rc=ff_write_png_rgba(path,rgba,(int)w,h);
    free(rgba);
    if (rc) return fail("cannot write sprite");
    printf("{\"ok\":true,\"width\":%zu,\"height\":%d}\n",w,h);
    return 0;
}

int ff_scene_command(int argc, char** argv) {
    if (argc<3) return fail("expected blueprint path or - for stdin");
    JVal* bp=read_input(argv[2]);
    if (!bp) return fail("unreadable input or invalid JSON");
    int rc;
    if (!strcmp(argv[1],"sprite"))
        rc=(argc==5 && !strcmp(argv[3],"--out")) ? sprite(bp,argv[4]) : fail("expected sprite <file|-> --out sprite.png");
    else rc=process(argc,argv,bp);
    j_free(bp);
    return rc;
}

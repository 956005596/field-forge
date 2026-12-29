#include "ff_platform.h"
#include "ff_compiler.h"
#include "ff_json.h"
#include "ff_png.h"
#include "ff_rig.h"
#include "ff_server.h"
#include "ff_scene.h"
#include "ff_solver.h"
#include "ff_types.h"
#include "ff_vfx.hpp"
#include "ff_creature.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>

static const char* MOB_ORDER[6] = {
    "heaven_cherub",
    "sanctum_warden",
    "bone_skirmisher",
    "abyss_slime",
    "void_crawler",
    "ember_imp",
};

#define FF_EXE_CAP 4096
static char g_exe_dir[FF_EXE_CAP] = ".";

static double now_sec(void) { return ff_monotonic_seconds(); }

// This executable handles one command per process. Never report a partial write as success.
static void output_error(const char* path) {
    fprintf(stderr, "ERROR: cannot write %s (%s)\n", path, strerror(errno ? errno : EIO));
    exit(EXIT_FAILURE);
}

static FILE* open_output(const char* path) {
    FILE* f = ff_open(path, "wb");
    if (!f) output_error(path);
    return f;
}

static void finish_output(FILE* f, const char* path) {
    int failed = ferror(f);
    if (fclose(f) != 0 || failed) output_error(path);
}

static void write_data(const char* path, const void* data, size_t len) {
    FILE* f = open_output(path);
    if (fwrite(data, 1, len, f) != len) output_error(path);
    finish_output(f, path);
}

static void mkdir_p(const char* path) {
    // Leave space for the longest generated filename.
    if (!*path || strlen(path) + 144 >= 1024) {
        errno = *path ? ENAMETOOLONG : EINVAL;
        output_error(path);
    }
    if (ff_mkdirs(path) != 0) output_error(path);
}

static char* read_text_file(const char* path, size_t* out_len) {
    FILE* f = ff_open(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long sz = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (sz < 0) { fclose(f); return NULL; }
    char* buf = (char*)malloc((size_t)sz + 1);
    if (!buf) { fclose(f); return NULL; }
    size_t rd = fread(buf, 1, (size_t)sz, f);
    if (rd != (size_t)sz || ferror(f)) { fclose(f); free(buf); return NULL; }
    buf[rd] = '\0';
    fclose(f);
    if (out_len) *out_len = rd;
    return buf;
}

static void copy_file(const char* src, const char* dst) {
    size_t n = 0;
    char* data = read_text_file(src, &n);
    if (!data) { perror(src); exit(EXIT_FAILURE); }
    write_data(dst, data, n);
    free(data);
}

static void compute_arena_median_rgb(const uint8_t* rgb, int w, int h, uint8_t out_rgb[3]) {
    int y0 = h / 3, y1 = (2 * h) / 3;
    int x0 = w / 3, x1 = (2 * w) / 3;
    int total = 0;
    uint32_t hist[3][256];
    memset(hist, 0, sizeof(hist));
    for (int y = y0; y < y1; ++y) {
        for (int x = x0; x < x1; ++x) {
            const uint8_t* p = rgb + ((size_t)y * (size_t)w + (size_t)x) * 3;
            hist[0][p[0]]++;
            hist[1][p[1]]++;
            hist[2][p[2]]++;
            total++;
        }
    }
    int half = total / 2;
    for (int c = 0; c < 3; ++c) {
        int acc = 0;
        out_rgb[c] = 0;
        for (int v = 0; v < 256; ++v) {
            acc += (int)hist[c][v];
            if (acc >= half) { out_rgb[c] = (uint8_t)v; break; }
        }
    }
}

#define FF_MAX_SOCKETS 16

typedef struct {
    char name[32];
    char target[32];
    float offset[3];
} SocketDef;

typedef struct {
    int index;
    float hurtbox_px[4];
    int has_weapon_hb;
    float weapon_hb_px[4];
    int has_trim;
    int trim_rect[4];
    float* sockets_px; // heap-allocated n_sockets * 2 when n_sockets > 0
    uint32_t socket_valid;
} FrameRec;

enum { FF_MAX_ANIM_ROWS = 16, FF_MAX_ANIM_FRAMES = 24 };
static const char* const base_anims[] = {"idle", "walk", "attack", "hit", "death"};

static int is_base_animation(const char* name) {
    for (size_t i = 0; i < sizeof(base_anims) / sizeof(base_anims[0]); ++i)
        if (!strcmp(name, base_anims[i])) return 1;
    return 0;
}

static int valid_clip_name(const char* name) {
    // The same id is a JSON key, a Lua manifest key and a preview button.
    if (!name || !((*name >= 'A' && *name <= 'Z') || (*name >= 'a' && *name <= 'z'))) return 0;
    for (const char* p = name; *p; ++p) {
        char c = *p;
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') ||
              (c >= '0' && c <= '9') || c == '_' || c == '-')) return 0;
    }
    return 1;
}

typedef struct {
    char name[32];
    int row;
    int frames;
    int fps;
    FrameRec recs[8][FF_MAX_ANIM_FRAMES];
} AnimInfo;

typedef struct {
    char name[8];
    float az;
    char sheet[96];
    char pixel_sheet[96];
    char normal_sheet[96];
    char depth_sheet[96];
    char mask_sheet[96];
    char id_sheet[96];
    char albedo_sheet[96];
    char emissive_sheet[96];
} DirEntry;

typedef struct {
    char id[64];
    char display_zh[128];
    char role_zh[128];
    int grounded;
    int voxel_count;
    int hd_size;
    int pixel_size;
    uint32_t channels;
    float depth_range[2];
    float foot_anchor_px[2];
    float pixel_foot_anchor_px[2];
    AnimInfo anims[FF_MAX_ANIM_ROWS];
    int n_anims;
    DirEntry directions[8];
    int n_dirs;
    FFCriticReport critic;
    int checked_frames, edge_frames, empty_frames;

    SocketDef sockets[FF_MAX_SOCKETS];
    int n_sockets;
    int has_trim;
    int trim_union[4];
    int trim_has_pixels;
    float trim_saved_pct;
    int has_ppu;
    float ortho_world[2];
    float hd_ppu;
    float pixel_ppu;
    float target_ppu;
    float ppu_ratio;

    uint8_t* idle0_rgba;
    uint8_t* walk2_rgba;
    uint8_t* atk3_rgba;
    uint8_t* pix0_rgba;
    uint8_t* vox_rgba;
} MobBuildResult;

static void write_json_escaped(FILE* f, const char* s) {
    fputc('"', f);
    for (const char* p = s; p && *p; ++p) {
        unsigned char c = (unsigned char)*p;
        if (c == '"') fputs("\\\"", f);
        else if (c == '\\') fputs("\\\\", f);
        else if (c == '\n') fputs("\\n", f);
        else if (c == '\r') fputs("\\r", f);
        else if (c == '\t') fputs("\\t", f);
        else fputc(c, f);
    }
    fputc('"', f);
}

static void check_frame(MobBuildResult* m, const uint8_t* pixels, int size, int di,
                        const char* anim, int fi, int count) {
    int visible = 0, edge = 0;
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            if (!pixels[(y*size+x)*4+3]) continue;
            visible = 1;
            if (!x || !y || x == size-1 || y == size-1) edge = 1;
        }
    }
    ++m->checked_frames;
    // A fully dissolved final pose is valid.
    if (!visible && fi == count-1 && strcmp(anim, "death") == 0) return;
    if (edge || !visible) {
        m->edge_frames += edge;
        m->empty_frames += !visible;
        fprintf(stderr, "WARN: %s %s %s[%d] %dpx %s\n", m->id, m->directions[di].name,
                anim, fi, size, edge ? "touches frame edge" : "empty frame");
    }
}

static void merge_report(FFCriticReport* dst, const FFCriticReport* src, int di) {
    if (!di) { *dst = *src; return; }
    dst->file_size_kb = fmaxf(dst->file_size_kb, src->file_size_kb);
    dst->ground_err_px = fmaxf(dst->ground_err_px, src->ground_err_px);
    dst->contrast_p75 = fminf(dst->contrast_p75, src->contrast_p75);
    dst->fill_48px = fminf(dst->fill_48px, src->fill_48px);
    dst->jitter_px = fmaxf(dst->jitter_px, src->jitter_px);
    dst->quality_score = fminf(dst->quality_score, src->quality_score);
    if (strcmp(src->verdict, "PASS") != 0) strcpy(dst->verdict, "WARN");
}

static uint64_t hash_pose_state(const FFOp* ops, int32_t n_ops, float hit_flash, float dissolve, float aura_phase) {
    uint64_t h = 14695981039346656037ULL;
    const uint8_t* p = (const uint8_t*)ops;
    size_t len = (size_t)n_ops * sizeof(FFOp);
    for (size_t i = 0; i < len; ++i) {
        h ^= p[i];
        h *= 1099511628211ULL;
    }
    uint32_t hf_bits = 0, ds_bits = 0, ap_bits = 0;
    memcpy(&hf_bits, &hit_flash, 4);
    memcpy(&ds_bits, &dissolve, 4);
    memcpy(&ap_bits, &aura_phase, 4);
    for (int b = 0; b < 4; ++b) { h ^= (hf_bits >> (b * 8)) & 0xFFu; h *= 1099511628211ULL; }
    for (int b = 0; b < 4; ++b) { h ^= (ds_bits >> (b * 8)) & 0xFFu; h *= 1099511628211ULL; }
    for (int b = 0; b < 4; ++b) { h ^= (ap_bits >> (b * 8)) & 0xFFu; h *= 1099511628211ULL; }
    return h;
}

static void copy_sheet_tile_u8(uint8_t* sheet, int sheet_w, int cell_w, int cell_h,
                               int src_col, int dst_col, int row) {
    size_t bpr = (size_t)cell_w * 4;
    int sx = src_col * cell_w, dx = dst_col * cell_w, sy = row * cell_h;
    for (int y = 0; y < cell_h; ++y) {
        uint8_t* s = sheet + ((size_t)(sy + y) * (size_t)sheet_w + (size_t)sx) * 4;
        uint8_t* d = sheet + ((size_t)(sy + y) * (size_t)sheet_w + (size_t)dx) * 4;
        memcpy(d, s, bpr);
    }
}

static void extract_sheet_tile_u8(const uint8_t* sheet, int sheet_w, int cell_w, int cell_h,
                                  int col, int row, uint8_t* dst) {
    size_t bpr = (size_t)cell_w * 4;
    int sx = col * cell_w, sy = row * cell_h;
    for (int y = 0; y < cell_h; ++y) {
        const uint8_t* s = sheet + ((size_t)(sy + y) * (size_t)sheet_w + (size_t)sx) * 4;
        memcpy(dst + (size_t)y * bpr, s, bpr);
    }
}

static int parse_sockets(const JVal* bp, SocketDef out[FF_MAX_SOCKETS]) {
    const JVal* sock = j_obj_get(bp, "sockets");
    if (!sock) return 0;
    int n = 0;
    if (sock->type == J_ARR) {
        for (int i = 0; i < sock->u.arr.count && n < FF_MAX_SOCKETS; ++i) {
            const char* name = j_str(sock->u.arr.items[i], NULL);
            if (!name || !name[0]) continue;
            memset(&out[n], 0, sizeof(out[n]));
            snprintf(out[n].name, sizeof(out[n].name), "%s", name);
            snprintf(out[n].target, sizeof(out[n].target), "%s", name);
            n++;
        }
    } else if (sock->type == J_OBJ) {
        for (int i = 0; i < sock->u.obj.count && n < FF_MAX_SOCKETS; ++i) {
            const char* name = sock->u.obj.pairs[i].key;
            const JVal* v = sock->u.obj.pairs[i].val;
            if (!name || !name[0]) continue;
            memset(&out[n], 0, sizeof(out[n]));
            snprintf(out[n].name, sizeof(out[n].name), "%s", name);
            if (v && v->type == J_STR) {
                snprintf(out[n].target, sizeof(out[n].target), "%s", j_str(v, name));
            } else if (v && v->type == J_OBJ) {
                const char* tgt = j_str(j_obj_get(v, "bone"), j_str(j_obj_get(v, "joint"), name));
                snprintf(out[n].target, sizeof(out[n].target), "%s", tgt);
                const JVal* off = j_obj_get(v, "offset");
                if (!off) off = j_obj_get(v, "pos");
                if (off && off->type == J_ARR) {
                    out[n].offset[0] = (float)j_num(j_arr_get(off, 0), 0.0);
                    out[n].offset[1] = (float)j_num(j_arr_get(off, 1), 0.0);
                    out[n].offset[2] = (float)j_num(j_arr_get(off, 2), 0.0);
                }
            } else {
                snprintf(out[n].target, sizeof(out[n].target), "%s", name);
            }
            n++;
        }
    }
    return n;
}

static int eval_socket_world(const FFPose* pose, const SocketDef* s, float y_shift, float out_xyz[3]) {
    const FFBone* b = ff_pose_find_bone(pose, s->target);
    if (b) {
        for (int r = 0; r < 3; ++r) {
            out_xyz[r] = b->orig[r]
                + b->basis[0*3+r] * s->offset[0]
                + b->basis[1*3+r] * s->offset[1]
                + b->basis[2*3+r] * s->offset[2];
        }
        out_xyz[1] += y_shift;
        return 1;
    }
    const FFJoint* j = ff_pose_find_joint(pose, s->target);
    if (j) {
        out_xyz[0] = j->xyz[0] + s->offset[0];
        out_xyz[1] = j->xyz[1] + s->offset[1] + y_shift;
        out_xyz[2] = j->xyz[2] + s->offset[2];
        return 1;
    }
    return 0;
}

static int compute_trim_rect(const uint8_t* rgba, int w, int h, int out_xywh[4]) {
    int x0 = w, y0 = h, x1 = -1, y1 = -1;
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            if (rgba[((size_t)y * (size_t)w + (size_t)x) * 4 + 3] == 0) continue;
            if (x < x0) x0 = x;
            if (x > x1) x1 = x;
            if (y < y0) y0 = y;
            if (y > y1) y1 = y;
        }
    }
    if (x1 < x0 || y1 < y0) {
        out_xywh[0] = 0; out_xywh[1] = 0; out_xywh[2] = 0; out_xywh[3] = 0;
        return 0;
    }
    out_xywh[0] = x0;
    out_xywh[1] = y0;
    out_xywh[2] = x1 - x0 + 1;
    out_xywh[3] = y1 - y0 + 1;
    return 1;
}

static void free_mob_sockets(MobBuildResult* m) {
    for (int a = 0; a < m->n_anims; ++a) {
        for (int di = 0; di < m->n_dirs; ++di) {
            for (int fi = 0; fi < m->anims[a].frames; ++fi) {
                free(m->anims[a].recs[di][fi].sockets_px);
                m->anims[a].recs[di][fi].sockets_px = NULL;
            }
        }
    }
}

static int compile_one_mob(const JVal* bp, const JVal* skin_override, const char* mob_id, const char* out_dir,
                           const uint8_t arena_bg_rgb[3], int keep_board_frames,
                           int n_dirs_req, int include_combat, int pixel_size_cli,
                           int hd_size_cli, uint32_t channels, int use_mem_cache,
                           const char* only_part_id, int enable_trim, float target_ppu,
                           int hd_style_cli,
                           MobBuildResult* out_res) {
    memset(out_res, 0, sizeof(*out_res));
    snprintf(out_res->id, sizeof(out_res->id), "%s", mob_id);
    snprintf(out_res->display_zh, sizeof(out_res->display_zh), "%s", j_str(j_obj_get(bp, "display_zh"), mob_id));
    snprintf(out_res->role_zh, sizeof(out_res->role_zh), "%s", j_str(j_obj_get(bp, "role_zh"), "mob"));
    const JVal* critic = j_obj_get(bp, "critic");
    const JVal* cam_bp = j_obj_get(bp, "camera");
    out_res->grounded = j_bool(j_obj_get(critic, "ground_lock"), j_bool(j_obj_get(bp, "grounded"), 1));
    int auto_frame = j_bool(j_obj_get(critic, "auto_frame"), 1);
    float target_contrast = (float)j_num(j_obj_get(critic, "target_contrast"), 2.55);
    int bp_hs = (int)j_num(j_obj_get(bp, "hd_size"), 128.0);
    int HS = (hd_size_cli > 0) ? hd_size_cli : bp_hs;
    if (HS < 64) HS = 64;
    if (HS > 512) HS = 512;
    out_res->hd_size = HS;
    out_res->channels = channels;
    out_res->depth_range[0] = 1e9f;
    out_res->depth_range[1] = -1e9f;

    int bp_ps = (int)j_num(j_obj_get(bp, "pixel_size"), 48.0);
    int ps = (pixel_size_cli > 0) ? pixel_size_cli : bp_ps;
    if (ps < 32) ps = 32;
    if (ps > 256) ps = 256;
    out_res->pixel_size = ps;

    FFMatTable mats;
    ff_load_blueprint_materials(bp, skin_override, &mats);
    const JVal* param_ov = skin_override ? j_obj_get(skin_override, "params") : NULL;
    ff_set_render_fx(0.0f, 0.0f);
    FFVolumetricAura vol_aura;
    int has_vol_aura = ff_parse_volumetric_aura(bp, &vol_aura);
    ff_set_volumetric_aura(NULL);

    out_res->n_sockets = parse_sockets(bp, out_res->sockets);
    out_res->has_trim = enable_trim ? 1 : 0;
    if (enable_trim) {
        out_res->trim_union[0] = HS;
        out_res->trim_union[1] = HS;
        out_res->trim_union[2] = 0;
        out_res->trim_union[3] = 0;
    }

    float y_shift = 0.0f;
    if (out_res->grounded) {
        y_shift = ff_solve_ground_lock_part(bp, "idle", 0.0f, only_part_id, &mats, param_ov);
    }

    float cam_el = (float)j_num(j_obj_get(cam_bp, "elevation_deg"), 22.0);
    if (cam_el < -89.0f) cam_el = -89.0f;
    if (cam_el > 89.0f) cam_el = 89.0f;

    const JVal* anims_obj = j_obj_get(bp, "animations");
    int nd = (n_dirs_req == 4 || n_dirs_req == 8) ? n_dirs_req : 1;
    out_res->n_dirs = nd;
    if (nd == 1) {
        snprintf(out_res->directions[0].name, 8, "iso");
        out_res->directions[0].az = (float)j_num(j_obj_get(cam_bp, "azimuth_deg"), 26.0);
        snprintf(out_res->directions[0].sheet, 96, "%s_sheet.png", mob_id);
        snprintf(out_res->directions[0].pixel_sheet, 96, "%s_pixel_sheet.png", mob_id);
        snprintf(out_res->directions[0].normal_sheet, 96, "%s_normal_sheet.png", mob_id);
        snprintf(out_res->directions[0].depth_sheet, 96, "%s_depth_sheet.png", mob_id);
        snprintf(out_res->directions[0].mask_sheet, 96, "%s_mask_sheet.png", mob_id);
        snprintf(out_res->directions[0].id_sheet, 96, "%s_id_sheet.png", mob_id);
        snprintf(out_res->directions[0].albedo_sheet, 96, "%s_albedo_sheet.png", mob_id);
        snprintf(out_res->directions[0].emissive_sheet, 96, "%s_emissive_sheet.png", mob_id);
    } else {
        static const char* D4_N[4] = {"s", "w", "n", "e"};
        static const float D4_A[4] = {0.0f, 90.0f, 180.0f, -90.0f};
        static const char* D8_N[8] = {"s", "sw", "w", "nw", "n", "ne", "e", "se"};
        static const float D8_A[8] = {0.0f, 45.0f, 90.0f, 135.0f, 180.0f, -135.0f, -90.0f, -45.0f};
        for (int di = 0; di < nd; ++di) {
            const char* dn = (nd == 4) ? D4_N[di] : D8_N[di];
            float az = (nd == 4) ? D4_A[di] : D8_A[di];
            snprintf(out_res->directions[di].name, 8, "%s", dn);
            out_res->directions[di].az = az;
            snprintf(out_res->directions[di].sheet, 96, "%s_%s_sheet.png", mob_id, dn);
            snprintf(out_res->directions[di].pixel_sheet, 96, "%s_%s_pixel_sheet.png", mob_id, dn);
            snprintf(out_res->directions[di].normal_sheet, 96, "%s_%s_normal_sheet.png", mob_id, dn);
            snprintf(out_res->directions[di].depth_sheet, 96, "%s_%s_depth_sheet.png", mob_id, dn);
            snprintf(out_res->directions[di].mask_sheet, 96, "%s_%s_mask_sheet.png", mob_id, dn);
            snprintf(out_res->directions[di].id_sheet, 96, "%s_%s_id_sheet.png", mob_id, dn);
            snprintf(out_res->directions[di].albedo_sheet, 96, "%s_%s_albedo_sheet.png", mob_id, dn);
            snprintf(out_res->directions[di].emissive_sheet, 96, "%s_%s_emissive_sheet.png", mob_id, dn);
        }
    }

    // Preserve legacy row order. Declared custom clips are appended below.
    int max_cols = 1;
    int n_rows = 0;
    for (size_t r = 0; r < sizeof(base_anims) / sizeof(base_anims[0]); ++r) {
        const JVal* sp = anims_obj ? j_obj_get(anims_obj, base_anims[r]) : NULL;
        int cnt = 0, fps = 10;
        if (!include_combat && r >= 3) continue;
        if (sp) {
            cnt = (int)j_num(j_obj_get(sp, "frames"), 6);
            fps = (int)j_num(j_obj_get(sp, "fps"), 10);
        } else if (include_combat && anims_obj && j_obj_get(anims_obj, "idle") &&
                   (strcmp(base_anims[r], "hit") == 0 || strcmp(base_anims[r], "death") == 0)) {
            cnt = (strcmp(base_anims[r], "hit") == 0) ? 4 : 6;
            fps = (strcmp(base_anims[r], "hit") == 0) ? 14 : 10;
        } else {
            continue;
        }
        if (cnt < 1 || cnt > FF_MAX_ANIM_FRAMES || fps < 1) {
            fprintf(stderr, "ERROR: %s.%s requires 1–24 frames and positive fps\n", mob_id, base_anims[r]);
            return -1;
        }
        if (cnt > max_cols) max_cols = cnt;
        AnimInfo* ai = &out_res->anims[n_rows];
        snprintf(ai->name, sizeof(ai->name), "%s", base_anims[r]);
        ai->row = n_rows;
        ai->frames = cnt;
        ai->fps = fps;
        n_rows++;
    }
    if (n_rows == 0) {
        n_rows = 1;
        max_cols = 1;
        strcpy(out_res->anims[0].name, "idle");
        out_res->anims[0].row = 0;
        out_res->anims[0].frames = 1;
        out_res->anims[0].fps = 8;
    }
    int base_rows = n_rows;
    if (anims_obj && anims_obj->type == J_OBJ) {
        for (int i = 0; i < anims_obj->u.obj.count; ++i) {
            const JKV* entry = &anims_obj->u.obj.pairs[i];
            const char* name = entry->key;
            if (is_base_animation(name)) continue;
            const JVal* frames = j_obj_get(entry->val, "frames");
            const JVal* fps_value = j_obj_get(entry->val, "fps");
            double count = j_num(frames, 6), fps = j_num(fps_value, 10);
            if (!valid_clip_name(name) || strlen(name) >= sizeof(out_res->anims[0].name)) {
                fprintf(stderr, "ERROR: %s invalid animation id '%s' (1–31 characters, first an ASCII letter, then letters, numbers, _ or -)\n", mob_id, name);
                return -1;
            }
            if (entry->val->type != J_OBJ || (frames && frames->type != J_NUM) ||
                (fps_value && fps_value->type != J_NUM) ||
                !(count >= 1 && count <= FF_MAX_ANIM_FRAMES && count == floor(count)) ||
                !(fps >= 1 && fps <= INT_MAX && fps == floor(fps))) {
                fprintf(stderr, "ERROR: %s.%s requires 1–24 whole frames and a positive integer fps\n", mob_id, name);
                return -1;
            }
            for (int row = base_rows; row < n_rows; ++row) {
                if (!strcmp(out_res->anims[row].name, name)) {
                    fprintf(stderr, "ERROR: %s duplicate animation '%s'\n", mob_id, name);
                    return -1;
                }
            }
            if (n_rows >= FF_MAX_ANIM_ROWS) {
                fprintf(stderr, "ERROR: %s exceeds %d animation rows per sheet\n", mob_id, FF_MAX_ANIM_ROWS);
                return -1;
            }
            AnimInfo* ai = &out_res->anims[n_rows];
            snprintf(ai->name, sizeof(ai->name), "%s", name);
            ai->row = n_rows++;
            ai->frames = (int)count;
            ai->fps = (int)fps;
            if (ai->frames > max_cols) max_cols = ai->frames;
        }
    }
    out_res->n_anims = n_rows;

    int sheet_w = HS * max_cols, sheet_h = HS * n_rows;
    int pix_w = ps * max_cols, pix_h = ps * n_rows;
    size_t sheet_px = (size_t)sheet_w * (size_t)sheet_h;
    size_t cell_px = (size_t)HS * (size_t)HS;

    if (n_rows != base_rows) {
        // Prevent newly supported rows from allocating an unbounded set of atlases.
        size_t bytes_per_hd_px = 4 + ((channels & FF_CH_DEPTH) ? 5 : 0);
        for (uint32_t flag = FF_CH_NORMAL; flag <= FF_CH_EMISSIVE; flag <<= 1)
            if (flag != FF_CH_DEPTH && (channels & flag)) bytes_per_hd_px += 4;
        size_t bytes = nd * (sheet_px * bytes_per_hd_px + (size_t)pix_w * pix_h * 4);
        if (bytes > (size_t)512 * 1024 * 1024) {
            fprintf(stderr, "ERROR: %s custom animation atlas exceeds 512 MiB; reduce --hd-size, directions or channels\n", mob_id);
            return -1;
        }
    }

    FFAnimSample samples[FF_MAX_ANIM_ROWS * FF_MAX_ANIM_FRAMES];
    int ns = 0;
    if (strcmp(out_res->anims[0].name, "idle") != 0) {
        fprintf(stderr, "ERROR: %s needs an idle animation\n", mob_id);
        return -1;
    }
    for (int ri = 0; ri < n_rows; ++ri) {
        const AnimInfo* ai = &out_res->anims[ri];
        for (int fi = 0; fi < ai->frames; ++fi)
            samples[ns++] = (FFAnimSample){ai->name, (float)fi / ai->frames};
    }
    FFCam views[8];
    const float default_target[3] = {0, 1, 0};
    for (int di = 0; di < nd; ++di)
        ff_cam_init(&views[di], out_res->directions[di].az, cam_el, 4, default_target, HS, HS, 12);
    float bmin[3], bmax[3], idle_min[3], idle_max[3], ground_y[8];
    if (ff_solve_auto_frame_part(bp, samples, ns, views, nd, y_shift, auto_frame, only_part_id, &mats, param_ov,
                                 bmin, bmax, idle_min, idle_max, ground_y) != 0) {
        fprintf(stderr, "ERROR: auto_frame failed for %s\n", mob_id);
        return -1;
    }
    out_res->ortho_world[0] = views[0].ortho_width;
    out_res->ortho_world[1] = views[0].ortho_height;
    out_res->hd_ppu = (views[0].ortho_height > 1e-5f) ? ((float)HS / views[0].ortho_height) : 0.0f;
    out_res->pixel_ppu = (views[0].ortho_height > 1e-5f) ? ((float)ps / views[0].ortho_height) : 0.0f;
    if (target_ppu > 0.0f) {
        out_res->has_ppu = 1;
        out_res->target_ppu = target_ppu;
        out_res->ppu_ratio = out_res->pixel_ppu / target_ppu;
        if (fabsf(out_res->ppu_ratio - 1.0f) > 0.25f) {
            fprintf(stderr, "WARN: %s pixel_ppu=%.2f vs target_ppu=%.2f (ratio=%.2f, deviated >25%%)\n",
                    mob_id, out_res->pixel_ppu, target_ppu, out_res->ppu_ratio);
        }
    }
    const float zero_pt[3] = {0};
    ff_cam_project(&views[0], zero_pt, out_res->foot_anchor_px);
    for (int j = 0; j < 2; ++j)
        out_res->pixel_foot_anchor_px[j] = out_res->foot_anchor_px[j] * (float)ps / (float)HS;

    FFOpBuf ops0;
    ff_compile_blueprint_ex(bp, samples[0].anim, 0, y_shift, only_part_id, &mats, param_ov, &ops0, NULL);
    float cg = 1.0f, rg = 1.0f;
    for (int di = 0; di < nd; ++di) {
        float c, r;
        ff_solve_auto_contrast(ops0.data, ops0.count, &views[di], bmin, bmax, arena_bg_rgb, target_contrast, &c, &r);
        cg = fmaxf(cg, c);
        rg = fmaxf(rg, r);
    }

    uint8_t* turn_board = NULL;
    int tb_w = nd * 136 + 16, tb_h = 276;
    if (nd > 1) {
        turn_board = (uint8_t*)malloc((size_t)tb_w * (size_t)tb_h * 4);
        const uint8_t tbg[4] = {15, 19, 30, 255};
        ff_fill_rect(turn_board, tb_w, tb_h, 0, 0, tb_w, tb_h, tbg, 0);
    }

    uint8_t* idle_frames[8][24] = {{0}};
    int n_idle[8] = {0};
    // Negative selects the blueprint default. Explicit smooth is style zero.
    int hd_style = hd_style_cli;
    if (hd_style < 0) {
        hd_style = 0;
        const char* bp_style = j_str(j_obj_get(bp, "style"), NULL);
        if (bp_style && !strcmp(bp_style, "hd2d")) hd_style = 7;
    }
    int hd_ssaa = (HS > 256 || hd_style == 7) ? 1 : 2;
    uint8_t* tmp_hd = (uint8_t*)malloc(cell_px * 4);
    uint8_t* tmp_pix = (uint8_t*)malloc((size_t)ps * (size_t)ps * 4);
    float* tmp_depth = (channels & (FF_CH_DEPTH | FF_CH_ID)) ? (float*)malloc(cell_px * sizeof(float)) : NULL;
    int32_t* tmp_mat = (channels & FF_CH_ID) ? (int32_t*)malloc(cell_px * sizeof(int32_t)) : NULL;
    float* tmp_normal = (channels & FF_CH_NORMAL) ? (float*)malloc(cell_px * 3 * sizeof(float)) : NULL;
    uint8_t* tmp_albedo = (channels & FF_CH_ALBEDO) ? (uint8_t*)malloc(cell_px * 4) : NULL;
    float* tmp_emissive = (channels & FF_CH_EMISSIVE) ? (float*)malloc(cell_px * 3 * sizeof(float)) : NULL;
    uint8_t* tmp_enc = channels ? (uint8_t*)malloc(cell_px * 4) : NULL;

    FFCam hd_cams[8], pix_cams[8];
    float cparams[8][16], pparams[8][16];
    uint8_t* sheet_rgbas[8]   = {0};
    uint8_t* pix_sheets[8]    = {0};
    uint8_t* normal_sheets[8] = {0};
    uint8_t* mask_sheets[8]   = {0};
    uint8_t* id_sheets[8]     = {0};
    uint8_t* albedo_sheets[8] = {0};
    uint8_t* emissive_sheets[8] = {0};
    float*   depth_sheets[8]  = {0};
    uint8_t* alpha_sheets[8]  = {0};

    for (int di = 0; di < nd; ++di) {
        hd_cams[di] = views[di];
        pix_cams[di] = views[di];
        pix_cams[di].width = pix_cams[di].height = ps;
        ff_cam_to_params(&hd_cams[di], cparams[di]);
        ff_cam_to_params(&pix_cams[di], pparams[di]);

        sheet_rgbas[di]   = (uint8_t*)calloc(sheet_px * 4, 1);
        pix_sheets[di]    = (uint8_t*)calloc((size_t)pix_w * (size_t)pix_h * 4, 1);
        normal_sheets[di] = (channels & FF_CH_NORMAL) ? (uint8_t*)calloc(sheet_px * 4, 1) : NULL;
        mask_sheets[di]   = (channels & FF_CH_MASK)   ? (uint8_t*)calloc(sheet_px * 4, 1) : NULL;
        id_sheets[di]     = (channels & FF_CH_ID)     ? (uint8_t*)calloc(sheet_px * 4, 1) : NULL;
        albedo_sheets[di] = (channels & FF_CH_ALBEDO) ? (uint8_t*)calloc(sheet_px * 4, 1) : NULL;
        emissive_sheets[di] = (channels & FF_CH_EMISSIVE) ? (uint8_t*)calloc(sheet_px * 4, 1) : NULL;
        if (mask_sheets[di]) {
            for (size_t p = 0; p < sheet_px; ++p) mask_sheets[di][p * 4 + 3] = 255;
        }
        if (channels & FF_CH_DEPTH) {
            depth_sheets[di] = (float*)malloc(sheet_px * sizeof(float));
            alpha_sheets[di] = (uint8_t*)calloc(sheet_px, 1);
            for (size_t k = 0; k < sheet_px; ++k) depth_sheets[di][k] = 1e9f;
        }
    }

    FFRenderScratch* scratch = ff_render_scratch_create();

    for (int ri = 0; ri < n_rows; ++ri) {
        AnimInfo* ai = &out_res->anims[ri];
        uint64_t row_hashes[24] = {0};
        int32_t  row_op_counts[24] = {0};

        for (int fi = 0; fi < ai->frames; ++fi) {
            float phase = (float)fi / (float)(ai->frames > 0 ? ai->frames : 1);
            float hit_flash = 0.0f, dissolve = 0.0f;
            if (strcmp(ai->name, "hit") == 0) {
                hit_flash = (fi == 0) ? 0.78f : ((fi == 1) ? 0.36f : 0.0f);
            } else if (strcmp(ai->name, "death") == 0) {
                dissolve = (phase > 0.38f) ? fminf(0.92f, ((phase - 0.38f) / 0.62f) * 0.92f) : 0.0f;
            }
            ff_set_render_fx(hit_flash, dissolve);
            if (has_vol_aura) {
                vol_aura.phase = phase;
                ff_set_volumetric_aura(&vol_aura);
            }

            FFOpBuf fops;
            FFPose pose;
            ff_compile_blueprint_ex(bp, ai->name, phase, y_shift, only_part_id, &mats, param_ov, &fops, &pose);
            if (channels & FF_CH_ID) {
                for (int pi = 0; pi < fops.n_parts; ++pi) {
                    const FFPart* pt = fops.parts + pi;
                    for (int k = pt->start; k < pt->start + pt->count; ++k) {
                        if (fops.data[k].mat_id > 0) fops.data[k].mat_id |= (pi + 1) << 16;
                    }
                }
            }

            uint64_t ph = hash_pose_state(fops.data, fops.count, hit_flash, dissolve, has_vol_aura ? phase : 0.0f);
            row_hashes[fi] = ph;
            row_op_counts[fi] = fops.count;
            int dup_col = -1;
            for (int k = 0; k < fi; ++k) {
                if (row_hashes[k] == ph && row_op_counts[k] == fops.count) {
                    dup_col = k;
                    break;
                }
            }

            FFFieldCache* cache = (dup_col < 0)
                ? ff_field_cache_create(fops.data, fops.count, bmin, bmax, use_mem_cache, 10)
                : NULL;
            ff_opbuf_free(&fops);

            for (int di = 0; di < nd; ++di) {
                int dst_x = fi * HS, dst_y = ri * HS;
                if (dup_col >= 0) {
                    copy_sheet_tile_u8(sheet_rgbas[di], sheet_w, HS, HS, dup_col, fi, ri);
                    copy_sheet_tile_u8(pix_sheets[di], pix_w, ps, ps, dup_col, fi, ri);
                    extract_sheet_tile_u8(sheet_rgbas[di], sheet_w, HS, HS, fi, ri, tmp_hd);
                    extract_sheet_tile_u8(pix_sheets[di], pix_w, ps, ps, fi, ri, tmp_pix);
                    if (normal_sheets[di]) copy_sheet_tile_u8(normal_sheets[di], sheet_w, HS, HS, dup_col, fi, ri);
                    if (mask_sheets[di])   copy_sheet_tile_u8(mask_sheets[di],   sheet_w, HS, HS, dup_col, fi, ri);
                    if (id_sheets[di])     copy_sheet_tile_u8(id_sheets[di],     sheet_w, HS, HS, dup_col, fi, ri);
                    if (albedo_sheets[di]) copy_sheet_tile_u8(albedo_sheets[di], sheet_w, HS, HS, dup_col, fi, ri);
                    if (emissive_sheets[di]) copy_sheet_tile_u8(emissive_sheets[di], sheet_w, HS, HS, dup_col, fi, ri);
                    if (channels & FF_CH_DEPTH) {
                        int sx0 = dup_col * HS;
                        for (int sy = 0; sy < HS; ++sy) {
                            size_t srow = (size_t)(dst_y + sy) * (size_t)sheet_w + (size_t)sx0;
                            size_t drow = (size_t)(dst_y + sy) * (size_t)sheet_w + (size_t)dst_x;
                            memcpy(depth_sheets[di] + drow, depth_sheets[di] + srow, (size_t)HS * sizeof(float));
                            memcpy(alpha_sheets[di] + drow, alpha_sheets[di] + srow, (size_t)HS);
                        }
                    }
                } else {
                    ff_render_scene_cached_em(cache, scratch, cparams[di], bmin, bmax, hd_style, hd_ssaa, cg, rg, 10,
                                              tmp_hd, tmp_depth, tmp_mat, tmp_normal, tmp_albedo, tmp_emissive);
                    ff_render_scene_cached(cache, scratch, pparams[di], bmin, bmax, 1, 1, cg, rg, 10,
                                           tmp_pix, NULL, NULL, NULL, NULL);

                    ff_blit_rgba(sheet_rgbas[di], sheet_w, sheet_h, tmp_hd, HS, HS, dst_x, dst_y, 0);
                    ff_blit_rgba(pix_sheets[di], pix_w, pix_h, tmp_pix, ps, ps, fi * ps, ri * ps, 0);

                    if (normal_sheets[di]) {
                        ff_encode_normal_rgba(tmp_normal, tmp_hd, (int32_t)cell_px, tmp_enc);
                        ff_blit_rgba(normal_sheets[di], sheet_w, sheet_h, tmp_enc, HS, HS, dst_x, dst_y, 0);
                    }
                    if (mask_sheets[di]) {
                        ff_encode_mask_rgba(tmp_hd, (int32_t)cell_px, tmp_enc);
                        ff_blit_rgba(mask_sheets[di], sheet_w, sheet_h, tmp_enc, HS, HS, dst_x, dst_y, 0);
                    }
                    if (id_sheets[di]) {
                        ff_encode_id_rgba(tmp_mat, tmp_depth, (int32_t)cell_px, tmp_enc);
                        ff_blit_rgba(id_sheets[di], sheet_w, sheet_h, tmp_enc, HS, HS, dst_x, dst_y, 0);
                    }
                    if (albedo_sheets[di]) {
                        ff_blit_rgba(albedo_sheets[di], sheet_w, sheet_h, tmp_albedo, HS, HS, dst_x, dst_y, 0);
                    }
                    if (emissive_sheets[di]) {
                        ff_encode_emissive_rgba(tmp_emissive, tmp_hd, (int32_t)cell_px, tmp_enc);
                        ff_blit_rgba(emissive_sheets[di], sheet_w, sheet_h, tmp_enc, HS, HS, dst_x, dst_y, 0);
                    }
                    if (channels & FF_CH_DEPTH) {
                        ff_compute_depth_range(tmp_depth, (int32_t)cell_px, &out_res->depth_range[0], &out_res->depth_range[1]);
                        for (int sy = 0; sy < HS; ++sy) {
                            for (int sx = 0; sx < HS; ++sx) {
                                size_t sidx = (size_t)sy * (size_t)HS + (size_t)sx;
                                size_t didx = (size_t)(dst_y + sy) * (size_t)sheet_w + (size_t)(dst_x + sx);
                                depth_sheets[di][didx] = tmp_depth[sidx];
                                alpha_sheets[di][didx] = tmp_hd[sidx * 4 + 3];
                            }
                        }
                    }
                }

                check_frame(out_res, tmp_hd, HS, di, ai->name, fi, ai->frames);
                check_frame(out_res, tmp_pix, ps, di, ai->name, fi, ai->frames);
                if (ri == 0) {
                    idle_frames[di][n_idle[di]] = malloc(cell_px * 4);
                    memcpy(idle_frames[di][n_idle[di]++], tmp_hd, cell_px * 4);
                }
                if (di == 0 && keep_board_frames) {
                    if (strcmp(ai->name, "idle") == 0 && fi == 0) {
                        out_res->idle0_rgba = (HS == 128) ? (uint8_t*)malloc(128 * 128 * 4)
                                                          : ff_resize_rgba_bilinear(tmp_hd, HS, HS, 128, 128);
                        if (HS == 128) memcpy(out_res->idle0_rgba, tmp_hd, 128 * 128 * 4);
                        out_res->pix0_rgba = (ps == 48) ? (uint8_t*)malloc(48 * 48 * 4) : ff_resize_rgba_nearest(tmp_pix, ps, ps, 48, 48);
                        if (ps == 48) memcpy(out_res->pix0_rgba, tmp_pix, 48 * 48 * 4);
                    } else if (strcmp(ai->name, "walk") == 0 && fi == (ai->frames > 2 ? 2 : 0)) {
                        out_res->walk2_rgba = (HS == 128) ? (uint8_t*)malloc(128 * 128 * 4)
                                                          : ff_resize_rgba_bilinear(tmp_hd, HS, HS, 128, 128);
                        if (HS == 128) memcpy(out_res->walk2_rgba, tmp_hd, 128 * 128 * 4);
                    } else if (strcmp(ai->name, "attack") == 0 && fi == (ai->frames > 3 ? 3 : 0)) {
                        out_res->atk3_rgba = (HS == 128) ? (uint8_t*)malloc(128 * 128 * 4)
                                                         : ff_resize_rgba_bilinear(tmp_hd, HS, HS, 128, 128);
                        if (HS == 128) memcpy(out_res->atk3_rgba, tmp_hd, 128 * 128 * 4);
                    }
                }
                {
                    FrameRec* rec = &ai->recs[di][fi];
                    rec->index = fi;
                    if (pose.has_hurtbox) {
                        ff_cam_project_box(&hd_cams[di], &pose.hurtbox[0], &pose.hurtbox[3], rec->hurtbox_px);
                    } else {
                        float k = (float)HS / 128.0f;
                        rec->hurtbox_px[0] = 24.0f * k; rec->hurtbox_px[1] = 20.0f * k;
                        rec->hurtbox_px[2] = 80.0f * k; rec->hurtbox_px[3] = 96.0f * k;
                    }
                    rec->has_weapon_hb = pose.has_weapon_hb;
                    if (pose.has_weapon_hb) {
                        ff_cam_project_box(&hd_cams[di], &pose.weapon_hb[0], &pose.weapon_hb[3], rec->weapon_hb_px);
                    }
                    if (enable_trim) {
                        rec->has_trim = 1;
                        if (compute_trim_rect(tmp_hd, HS, HS, rec->trim_rect)) {
                            int rx0 = rec->trim_rect[0], ry0 = rec->trim_rect[1];
                            int rx1 = rx0 + rec->trim_rect[2], ry1 = ry0 + rec->trim_rect[3];
                            if (!out_res->trim_has_pixels) {
                                out_res->trim_union[0] = rx0;
                                out_res->trim_union[1] = ry0;
                                out_res->trim_union[2] = rx1;
                                out_res->trim_union[3] = ry1;
                                out_res->trim_has_pixels = 1;
                            } else {
                                if (rx0 < out_res->trim_union[0]) out_res->trim_union[0] = rx0;
                                if (ry0 < out_res->trim_union[1]) out_res->trim_union[1] = ry0;
                                if (rx1 > out_res->trim_union[2]) out_res->trim_union[2] = rx1;
                                if (ry1 > out_res->trim_union[3]) out_res->trim_union[3] = ry1;
                            }
                        }
                    }
                    if (out_res->n_sockets > 0) {
                        rec->sockets_px = (float*)calloc((size_t)out_res->n_sockets * 2, sizeof(float));
                        rec->socket_valid = 0;
                        for (int si = 0; si < out_res->n_sockets; ++si) {
                            float sw[3];
                            if (eval_socket_world(&pose, &out_res->sockets[si], y_shift, sw)) {
                                ff_cam_project(&hd_cams[di], sw, &rec->sockets_px[si * 2]);
                                rec->socket_valid |= (1u << si);
                            }
                        }
                    }
                }

                if (turn_board && strcmp(ai->name, "idle") == 0 && fi == 0) {
                    int x0 = 12 + di * 136;
                    if (HS == 128) {
                        ff_blit_rgba(turn_board, tb_w, tb_h, tmp_hd, 128, 128, x0, 26, 1);
                    } else {
                        uint8_t* h128 = ff_resize_rgba_bilinear(tmp_hd, HS, HS, 128, 128);
                        ff_blit_rgba(turn_board, tb_w, tb_h, h128, 128, 128, x0, 26, 1);
                        free(h128);
                    }
                    uint8_t* p96 = ff_resize_rgba_nearest(tmp_pix, ps, ps, 96, 96);
                    ff_blit_rgba(turn_board, tb_w, tb_h, p96, 96, 96, x0 + 16, 162, 1);
                    free(p96);

                    char lbl[16];
                    snprintf(lbl, sizeof(lbl), "%s", out_res->directions[di].name);
                    for (char* c = lbl; *c; ++c) *c = (char)toupper((unsigned char)*c);
                    const uint8_t tc[4] = {255, 218, 112, 255}, lb[4] = {22, 28, 44, 240};
                    ff_draw_label(turn_board, tb_w, tb_h, x0 + 54, 10, lbl, tc, lb);
                }
            }

            if (cache) ff_field_cache_destroy(cache);
        }
    }

    ff_render_scratch_destroy(scratch);
    if (enable_trim) {
        if (out_res->trim_has_pixels) {
            int ux = out_res->trim_union[0], uy = out_res->trim_union[1];
            int uw = out_res->trim_union[2] - ux, uh = out_res->trim_union[3] - uy;
            out_res->trim_union[0] = ux; out_res->trim_union[1] = uy;
            out_res->trim_union[2] = uw; out_res->trim_union[3] = uh;
            out_res->trim_saved_pct = 100.0f * (1.0f - (float)(uw * uh) / (float)(HS * HS));
        } else {
            out_res->trim_union[0] = 0; out_res->trim_union[1] = 0;
            out_res->trim_union[2] = 0; out_res->trim_union[3] = 0;
            out_res->trim_saved_pct = 100.0f;
        }
    }

    for (int di = 0; di < nd; ++di) {
        char sp[1024], pp[1024], cp[1024];
        snprintf(sp, sizeof(sp), "%s/%s", out_dir, out_res->directions[di].sheet);
        snprintf(pp, sizeof(pp), "%s/%s", out_dir, out_res->directions[di].pixel_sheet);
        if (ff_write_png_rgba(sp, sheet_rgbas[di], sheet_w, sheet_h) != 0) output_error(sp);
        if (ff_write_png_rgba(pp, pix_sheets[di], pix_w, pix_h) != 0) output_error(pp);
        if (normal_sheets[di]) {
            snprintf(cp, sizeof(cp), "%s/%s", out_dir, out_res->directions[di].normal_sheet);
            if (ff_write_png_rgba(cp, normal_sheets[di], sheet_w, sheet_h) != 0) output_error(cp);
            free(normal_sheets[di]);
        }
        if (mask_sheets[di]) {
            snprintf(cp, sizeof(cp), "%s/%s", out_dir, out_res->directions[di].mask_sheet);
            if (ff_write_png_rgba(cp, mask_sheets[di], sheet_w, sheet_h) != 0) output_error(cp);
            free(mask_sheets[di]);
        }
        if (id_sheets[di]) {
            snprintf(cp, sizeof(cp), "%s/%s", out_dir, out_res->directions[di].id_sheet);
            if (ff_write_png_rgba(cp, id_sheets[di], sheet_w, sheet_h) != 0) output_error(cp);
            free(id_sheets[di]);
        }
        if (albedo_sheets[di]) {
            snprintf(cp, sizeof(cp), "%s/%s", out_dir, out_res->directions[di].albedo_sheet);
            if (ff_write_png_rgba(cp, albedo_sheets[di], sheet_w, sheet_h) != 0) output_error(cp);
            free(albedo_sheets[di]);
        }
        if (emissive_sheets[di]) {
            snprintf(cp, sizeof(cp), "%s/%s", out_dir, out_res->directions[di].emissive_sheet);
            if (ff_write_png_rgba(cp, emissive_sheets[di], sheet_w, sheet_h) != 0) output_error(cp);
            free(emissive_sheets[di]);
        }

        int64_t bytes = ff_file_size(sp);
        if (bytes < 0) output_error(sp);
        FFCriticReport view;
        ff_evaluate_frames(mob_id, (const uint8_t* const*)idle_frames[di], n_idle[di], HS, HS,
                           out_res->grounded, ground_y[di], arena_bg_rgb, bytes / 1024.0f, &view);
        merge_report(&out_res->critic, &view, di);
        for (int i = 0; i < n_idle[di]; ++i) free(idle_frames[di][i]);
        free(sheet_rgbas[di]);
        free(pix_sheets[di]);
    }

    if (channels & FF_CH_DEPTH) {
        if (out_res->depth_range[0] > out_res->depth_range[1]) {
            out_res->depth_range[0] = 0.0f;
            out_res->depth_range[1] = 0.0f;
        }
        uint8_t* depth_rgba = (uint8_t*)malloc(sheet_px * 4);
        uint8_t* tmp_alpha_rgba = (uint8_t*)calloc(sheet_px * 4, 1);
        for (int di = 0; di < nd; ++di) {
            for (size_t k = 0; k < sheet_px; ++k) tmp_alpha_rgba[k * 4 + 3] = alpha_sheets[di][k];
            ff_encode_depth_rgba(depth_sheets[di], tmp_alpha_rgba, (int32_t)sheet_px,
                                 out_res->depth_range[0], out_res->depth_range[1], depth_rgba);
            char dp[1024];
            snprintf(dp, sizeof(dp), "%s/%s", out_dir, out_res->directions[di].depth_sheet);
            if (ff_write_png_rgba(dp, depth_rgba, sheet_w, sheet_h) != 0) output_error(dp);
            free(depth_sheets[di]);
            free(alpha_sheets[di]);
        }
        free(depth_rgba);
        free(tmp_alpha_rgba);
    }

    ff_set_render_fx(0.0f, 0.0f);
    ff_set_volumetric_aura(NULL);
    free(tmp_hd);
    free(tmp_pix);
    free(tmp_depth);
    free(tmp_mat);
    free(tmp_normal);
    free(tmp_albedo);
    free(tmp_emissive);
    free(tmp_enc);

    char sheet_path[1024], pix_path[1024], vox_json_path[1024], vox_png_path[1024];
    snprintf(sheet_path, sizeof(sheet_path), "%s/%s_sheet.png", out_dir, mob_id);
    snprintf(pix_path, sizeof(pix_path), "%s/%s_pixel_sheet.png", out_dir, mob_id);
    if (nd > 1) {
        char src_s[1024], src_p[1024], tb_path[1024];
        snprintf(src_s, sizeof(src_s), "%s/%s", out_dir, out_res->directions[0].sheet);
        snprintf(src_p, sizeof(src_p), "%s/%s", out_dir, out_res->directions[0].pixel_sheet);
        copy_file(src_s, sheet_path);
        copy_file(src_p, pix_path);
        if (channels & FF_CH_NORMAL) {
            char src_c[1024], dst_c[1024];
            snprintf(src_c, sizeof(src_c), "%s/%s", out_dir, out_res->directions[0].normal_sheet);
            snprintf(dst_c, sizeof(dst_c), "%s/%s_normal_sheet.png", out_dir, mob_id);
            copy_file(src_c, dst_c);
        }
        if (channels & FF_CH_DEPTH) {
            char src_c[1024], dst_c[1024];
            snprintf(src_c, sizeof(src_c), "%s/%s", out_dir, out_res->directions[0].depth_sheet);
            snprintf(dst_c, sizeof(dst_c), "%s/%s_depth_sheet.png", out_dir, mob_id);
            copy_file(src_c, dst_c);
        }
        if (channels & FF_CH_MASK) {
            char src_c[1024], dst_c[1024];
            snprintf(src_c, sizeof(src_c), "%s/%s", out_dir, out_res->directions[0].mask_sheet);
            snprintf(dst_c, sizeof(dst_c), "%s/%s_mask_sheet.png", out_dir, mob_id);
            copy_file(src_c, dst_c);
        }
        if (channels & FF_CH_ID) {
            char src_c[1024], dst_c[1024];
            snprintf(src_c, sizeof(src_c), "%s/%s", out_dir, out_res->directions[0].id_sheet);
            snprintf(dst_c, sizeof(dst_c), "%s/%s_id_sheet.png", out_dir, mob_id);
            copy_file(src_c, dst_c);
        }
        if (channels & FF_CH_ALBEDO) {
            char src_c[1024], dst_c[1024];
            snprintf(src_c, sizeof(src_c), "%s/%s", out_dir, out_res->directions[0].albedo_sheet);
            snprintf(dst_c, sizeof(dst_c), "%s/%s_albedo_sheet.png", out_dir, mob_id);
            copy_file(src_c, dst_c);
        }
        if (channels & FF_CH_EMISSIVE) {
            char src_c[1024], dst_c[1024];
            snprintf(src_c, sizeof(src_c), "%s/%s", out_dir, out_res->directions[0].emissive_sheet);
            snprintf(dst_c, sizeof(dst_c), "%s/%s_emissive_sheet.png", out_dir, mob_id);
            copy_file(src_c, dst_c);
        }
        snprintf(tb_path, sizeof(tb_path), "%s/%s_turntable.png", out_dir, mob_id);
        if (ff_write_png_rgba(tb_path, turn_board, tb_w, tb_h) != 0) output_error(tb_path);
        free(turn_board);
    }

    snprintf(vox_json_path, sizeof(vox_json_path), "%s/%s_voxel.json", out_dir, mob_id);
    snprintf(vox_png_path, sizeof(vox_png_path), "%s/%s_voxel_preview.png", out_dir, mob_id);
    int voxel_rc = ff_export_voxel(ops0.data, ops0.count, idle_min, idle_max, vox_json_path,
                                   vox_png_path, &out_res->voxel_count);
    ff_opbuf_free(&ops0);
    if (voxel_rc != 0) return -1;

    if (keep_board_frames) {
        int vw = 0, vh = 0;
        out_res->vox_rgba = ff_read_png_rgba(vox_png_path, &vw, &vh);
    }

    if (out_res->edge_frames || out_res->empty_frames) {
        strcpy(out_res->critic.verdict, "WARN");
        out_res->critic.quality_score = fminf(out_res->critic.quality_score, 60.0f);
    }
    return 0;
}

static void write_records(FILE* ms, const MobBuildResult* m, const AnimInfo* ai, int di) {
    for (int fi = 0; fi < ai->frames; ++fi) {
        const FrameRec* r = &ai->recs[di][fi];
        fprintf(ms, "%s{\"index\": %d, \"hurtbox_px\": [%.2f, %.2f, %.2f, %.2f], \"weapon_hitbox_px\": ",
                fi ? ", " : "", r->index, r->hurtbox_px[0], r->hurtbox_px[1], r->hurtbox_px[2], r->hurtbox_px[3]);
        if (r->has_weapon_hb) {
            fprintf(ms, "[%.2f, %.2f, %.2f, %.2f]",
                    r->weapon_hb_px[0], r->weapon_hb_px[1], r->weapon_hb_px[2], r->weapon_hb_px[3]);
        } else {
            fprintf(ms, "null");
        }
        if (r->has_trim) {
            fprintf(ms, ", \"trim_px\": [%d, %d, %d, %d]",
                    r->trim_rect[0], r->trim_rect[1], r->trim_rect[2], r->trim_rect[3]);
        }
        if (m->n_sockets > 0 && r->sockets_px) {
            fprintf(ms, ", \"sockets_px\": {");
            for (int si = 0; si < m->n_sockets; ++si) {
                fprintf(ms, "%s", si ? ", " : "");
                write_json_escaped(ms, m->sockets[si].name);
                if (r->socket_valid & (1u << si)) {
                    fprintf(ms, ": [%.2f, %.2f]", r->sockets_px[si * 2], r->sockets_px[si * 2 + 1]);
                } else {
                    fprintf(ms, ": null");
                }
            }
            fprintf(ms, "}");
        }
        fprintf(ms, "}");
    }
}

static void write_channels_json(FILE* ms, uint32_t channels, const char* normal_s, const char* depth_s,
                                const char* mask_s, const char* id_s, const char* albedo_s, const char* em_s) {
    int first = 1;
    fprintf(ms, "{");
    if (channels & FF_CH_NORMAL)   { fprintf(ms, "%s\"normal\": ",   first ? "" : ", "); write_json_escaped(ms, normal_s); first = 0; }
    if (channels & FF_CH_DEPTH)    { fprintf(ms, "%s\"depth\": ",    first ? "" : ", "); write_json_escaped(ms, depth_s);  first = 0; }
    if (channels & FF_CH_MASK)     { fprintf(ms, "%s\"mask\": ",     first ? "" : ", "); write_json_escaped(ms, mask_s);   first = 0; }
    if (channels & FF_CH_ID)       { fprintf(ms, "%s\"id\": ",       first ? "" : ", "); write_json_escaped(ms, id_s);     first = 0; }
    if (channels & FF_CH_ALBEDO)   { fprintf(ms, "%s\"albedo\": ",   first ? "" : ", "); write_json_escaped(ms, albedo_s); first = 0; }
    if (channels & FF_CH_EMISSIVE) { fprintf(ms, "%s\"emissive\": ", first ? "" : ", "); write_json_escaped(ms, em_s);     first = 0; }
    fprintf(ms, "}");
}

static char* build_meta_json_str(const MobBuildResult* mobs, int n_mobs,
                                 double compile_sec, int total_frames,
                                 const uint8_t arena_bg_rgb[3]) {
    char* buf = NULL;
#ifdef _WIN32
    FILE* ms = ff_temp_stream();
#else
    size_t cap = 0;
    FILE* ms = open_memstream(&buf, &cap);
#endif
    if (!ms) output_error("metadata");
    fprintf(ms, "{\n  \"compile_sec\": %.2f,\n  \"total_frames\": %d,\n  \"arena_floor_rgb\": [%u, %u, %u],\n  \"mobs\": [\n",
            compile_sec, total_frames, arena_bg_rgb[0], arena_bg_rgb[1], arena_bg_rgb[2]);

    for (int i = 0; i < n_mobs; ++i) {
        const MobBuildResult* m = &mobs[i];
        int hs = m->hd_size > 0 ? m->hd_size : 128;
        fprintf(ms, "    {\n");
        fprintf(ms, "      \"id\": "); write_json_escaped(ms, m->id); fprintf(ms, ",\n");
        fprintf(ms, "      \"display_zh\": "); write_json_escaped(ms, m->display_zh); fprintf(ms, ",\n");
        fprintf(ms, "      \"role_zh\": "); write_json_escaped(ms, m->role_zh); fprintf(ms, ",\n");
        fprintf(ms, "      \"grounded\": %s,\n", m->grounded ? "true" : "false");
        fprintf(ms, "      \"sheet\": \"%s_sheet.png\",\n", m->id);
        fprintf(ms, "      \"pixel_sheet\": \"%s_pixel_sheet.png\",\n", m->id);
        fprintf(ms, "      \"voxel_preview\": \"%s_voxel_preview.png\",\n", m->id);
        fprintf(ms, "      \"voxel_count\": %d,\n", m->voxel_count);
        fprintf(ms, "      \"frame_size\": [%d, %d],\n", hs, hs);
        fprintf(ms, "      \"pixel_size\": [%d, %d],\n", m->pixel_size, m->pixel_size);
        fprintf(ms, "      \"foot_anchor_px\": [%.2f, %.2f],\n", m->foot_anchor_px[0], m->foot_anchor_px[1]);
        fprintf(ms, "      \"pixel_foot_anchor_px\": [%.2f, %.2f],\n", m->pixel_foot_anchor_px[0], m->pixel_foot_anchor_px[1]);
        if (m->has_ppu) {
            fprintf(ms, "      \"scale\": {\"ortho_world\": [%.3f, %.3f], \"hd_ppu\": %.2f, \"pixel_ppu\": %.2f, \"target_ppu\": %.2f, \"ratio\": %.3f},\n",
                    m->ortho_world[0], m->ortho_world[1], m->hd_ppu, m->pixel_ppu, m->target_ppu, m->ppu_ratio);
        }
        if (m->has_trim) {
            fprintf(ms, "      \"trim_summary\": {\"union_px\": [%d, %d, %d, %d], \"saved_pct\": %.1f},\n",
                    m->trim_union[0], m->trim_union[1], m->trim_union[2], m->trim_union[3], m->trim_saved_pct);
        }
        if (m->n_sockets > 0) {
            fprintf(ms, "      \"sockets\": [");
            for (int si = 0; si < m->n_sockets; ++si) {
                fprintf(ms, "%s", si ? ", " : "");
                write_json_escaped(ms, m->sockets[si].name);
            }
            fprintf(ms, "],\n");
        }
        if (m->channels) {
            char ns[96], ds[96], ks[96], is[96], as[96], es[96];
            snprintf(ns, sizeof(ns), "%s_normal_sheet.png", m->id);
            snprintf(ds, sizeof(ds), "%s_depth_sheet.png", m->id);
            snprintf(ks, sizeof(ks), "%s_mask_sheet.png", m->id);
            snprintf(is, sizeof(is), "%s_id_sheet.png", m->id);
            snprintf(as, sizeof(as), "%s_albedo_sheet.png", m->id);
            snprintf(es, sizeof(es), "%s_emissive_sheet.png", m->id);
            fprintf(ms, "      \"channels\": ");
            write_channels_json(ms, m->channels, ns, ds, ks, is, as, es);
            fprintf(ms, ",\n");
            if (m->channels & FF_CH_DEPTH) {
                fprintf(ms, "      \"depth_range\": [%.4f, %.4f],\n", m->depth_range[0], m->depth_range[1]);
            }
        }
        fprintf(ms, "      \"directions\": [");
        for (int di = 0; di < m->n_dirs; ++di) {
            const DirEntry* d = &m->directions[di];
            fprintf(ms, "%s{\"name\": \"%s\", \"az\": %.1f, \"sheet\": \"%s\", \"pixel_sheet\": \"%s\"",
                    di ? ", " : "", d->name, d->az, d->sheet, d->pixel_sheet);
            if (m->channels) {
                fprintf(ms, ", \"channels\": ");
                write_channels_json(ms, m->channels, d->normal_sheet, d->depth_sheet,
                                    d->mask_sheet, d->id_sheet, d->albedo_sheet, d->emissive_sheet);
            }
            fprintf(ms, "}");
        }
        fprintf(ms, "],\n");
        fprintf(ms, "      \"animations\": {\n");
        for (int a = 0; a < m->n_anims; ++a) {
            const AnimInfo* ai = &m->anims[a];
            fprintf(ms, "        \"%s\": {\"row\": %d, \"frames\": %d, \"fps\": %d, \"records\": [",
                    ai->name, ai->row, ai->frames, ai->fps);
            write_records(ms, m, ai, 0);
            fprintf(ms, "]");
            if (m->n_dirs > 1) {
                fprintf(ms, ", \"records_by_direction\": {");
                for (int di = 0; di < m->n_dirs; ++di) {
                    fprintf(ms, "%s\"%s\": [", di ? ", " : "", m->directions[di].name);
                    write_records(ms, m, ai, di);
                    fprintf(ms, "]");
                }
                fprintf(ms, "}");
            }
            fprintf(ms, "}%s\n", (a + 1 < m->n_anims) ? "," : "");
        }
        fprintf(ms, "      },\n");
        fprintf(ms, "      \"critic\": {\"asset\": \"%s\", \"resolution\": \"%s\", \"file_size_kb\": %.1f, "
                    "\"ground_err_px\": %.2f, \"fill_48px\": %.3f, \"contrast_p75\": %.2f, "
                    "\"checked_frames\": %d, \"edge_frames\": %d, \"empty_frames\": %d, "
                    "\"jitter_px\": %.2f, \"quality_score\": %.1f, \"verdict\": \"%s\"}\n",
                m->critic.asset, m->critic.resolution, m->critic.file_size_kb,
                m->critic.ground_err_px, m->critic.fill_48px, m->critic.contrast_p75,
                m->checked_frames, m->edge_frames, m->empty_frames,
                m->critic.jitter_px, m->critic.quality_score, m->critic.verdict);
        fprintf(ms, "    }%s\n", (i + 1 < n_mobs) ? "," : "");
    }
    fprintf(ms, "  ]\n}\n");
#ifdef _WIN32
    if (fflush(ms) != 0) output_error("metadata");
    long length = ftell(ms);
    if (length < 0 || fseek(ms,0,SEEK_SET) != 0) output_error("metadata");
    buf = malloc((size_t)length+1);
    if (!buf || fread(buf,1,(size_t)length,ms) != (size_t)length) output_error("metadata");
    buf[length] = 0;
#endif
    finish_output(ms, "metadata");
    return buf;
}

static void write_lua_mob_block(FILE* f, const MobBuildResult* m, const char* indent) {
    fprintf(f, "%s{\n", indent);
    fprintf(f, "%s  id = \"%s\",\n", indent, m->id);
    fprintf(f, "%s  display_zh = \"%s\",\n", indent, m->display_zh);
    fprintf(f, "%s  sheet = \"image/%s_sheet.png\",\n", indent, m->id);
    fprintf(f, "%s  pixel_sheet = \"image/%s_pixel_sheet.png\",\n", indent, m->id);
    int hs = m->hd_size > 0 ? m->hd_size : 128;
    fprintf(f, "%s  voxel = \"voxels/%s_voxel.json\",\n", indent, m->id);
    fprintf(f, "%s  frame_size = { %d, %d },\n", indent, hs, hs);
    fprintf(f, "%s  pixel_size = { %d, %d },\n", indent, m->pixel_size, m->pixel_size);
    fprintf(f, "%s  foot_anchor_px = { %.2f, %.2f },\n", indent, m->foot_anchor_px[0], m->foot_anchor_px[1]);
    fprintf(f, "%s  pixel_foot_anchor_px = { %.2f, %.2f },\n", indent, m->pixel_foot_anchor_px[0], m->pixel_foot_anchor_px[1]);
    if (m->channels) {
        fprintf(f, "%s  channels = {\n", indent);
        if (m->channels & FF_CH_NORMAL) fprintf(f, "%s    normal = \"image/%s_normal_sheet.png\",\n", indent, m->id);
        if (m->channels & FF_CH_DEPTH)  fprintf(f, "%s    depth  = \"image/%s_depth_sheet.png\",\n", indent, m->id);
        if (m->channels & FF_CH_MASK)   fprintf(f, "%s    mask   = \"image/%s_mask_sheet.png\",\n", indent, m->id);
        if (m->channels & FF_CH_ID)     fprintf(f, "%s    id     = \"image/%s_id_sheet.png\",\n", indent, m->id);
        if (m->channels & FF_CH_ALBEDO) fprintf(f, "%s    albedo = \"image/%s_albedo_sheet.png\",\n", indent, m->id);
        if (m->channels & FF_CH_EMISSIVE) fprintf(f, "%s    emissive = \"image/%s_emissive_sheet.png\",\n", indent, m->id);
        fprintf(f, "%s  },\n", indent);
    }
    if (m->n_dirs > 1) {
        fprintf(f, "%s  directions = {\n", indent);
        for (int di = 0; di < m->n_dirs; ++di) {
            const DirEntry* d = &m->directions[di];
            fprintf(f, "%s    %s = { sheet = \"image/%s\", pixel_sheet = \"image/%s\" },\n",
                    indent, d->name, d->sheet, d->pixel_sheet);
        }
        fprintf(f, "%s  },\n", indent);
    }
    fprintf(f, "%s  animations = {\n", indent);
    for (int a = 0; a < m->n_anims; ++a) {
        const AnimInfo* ai = &m->anims[a];
        if (is_base_animation(ai->name))
            fprintf(f, "%s    %s", indent, ai->name);
        else
            fprintf(f, "%s    [\"%s\"]", indent, ai->name);
        fprintf(f, " = { row = %d, frames = %d, fps = %d", ai->row, ai->frames, ai->fps);
        int any_hb = 0;
        for (int fi = 0; fi < ai->frames; ++fi) if (ai->recs[0][fi].has_weapon_hb) { any_hb = 1; break; }
        if (any_hb) {
            fprintf(f, ", hitbox_frames = { ");
            int first = 1;
            for (int fi = 0; fi < ai->frames; ++fi) {
                if (ai->recs[0][fi].has_weapon_hb) {
                    fprintf(f, "%s%d", first ? "" : ", ", fi + 1); // Lua 1-based frame index
                    first = 0;
                }
            }
            fprintf(f, " }");
        }
        fprintf(f, " },\n");
    }
    fprintf(f, "%s  },\n", indent);
    fprintf(f, "%s}", indent);
}

static void write_lua_manifest(const char* path, const MobBuildResult* mobs, int n_mobs) {
    FILE* f = open_output(path);
    fprintf(f, "-- Auto-compiled by FF-Engine Native C CLI\nreturn {\n");
    fprintf(f, "  version = \"2.1\",\n");
    fprintf(f, "  generator = \"FF-Engine Native C Mob Pack\",\n");
    fprintf(f, "  mobs = {\n");
    for (int i = 0; i < n_mobs; ++i) {
        write_lua_mob_block(f, &mobs[i], "    ");
        fprintf(f, ",\n");
    }
    fprintf(f, "  },\n}\n");
    finish_output(f, path);
}

static void write_single_lua_manifest(const char* path, const MobBuildResult* m) {
    FILE* f = open_output(path);
    fprintf(f, "-- Auto-compiled by FF-Engine Native C CLI (Single Asset)\nreturn ");
    write_lua_mob_block(f, m, "");
    fprintf(f, "\n");
    finish_output(f, path);
}

static void build_visual_board(const char* out_path, const MobBuildResult* mobs, int n_mobs,
                               const uint8_t* arena_rgb, const uint8_t* heaven_rgba, int hw, int hh,
                               double compile_sec, int total_frames) {
    const int BW = 1440, BH = 980;
    uint8_t* board = (uint8_t*)malloc((size_t)BW * (size_t)BH * 4);
    const uint8_t bg_c[4]    = {13, 15, 23, 255};
    const uint8_t hdr_c[4]   = {22, 26, 38, 255};
    const uint8_t card_c[4]  = {19, 22, 33, 255};
    const uint8_t brd_c[4]   = {46, 54, 78, 255};
    const uint8_t gold_c[4]  = {255, 218, 112, 255};
    const uint8_t cyan_c[4]  = {96, 218, 255, 255};
    const uint8_t pass_c[4]  = {110, 245, 145, 255};
    const uint8_t warn_c[4]  = {255, 195, 75, 255};
    const uint8_t text_c[4]  = {210, 225, 245, 255};
    const uint8_t lbl_bg[4]  = {16, 18, 28, 220};

    ff_fill_rect(board, BW, BH, 0, 0, BW, BH, bg_c, 0);
    ff_fill_rect(board, BW, BH, 0, 0, BW, 46, hdr_c, 0);

    char title[192];
    snprintf(title, sizeof(title),
             "FF-ENGINE NATIVE C // 6 MOB ARCHETYPES (%d FRAMES + 6 VOXELS IN %.2fS)",
             total_frames, compile_sec);
    ff_draw_label(board, BW, BH, 16, 18, title, gold_c, hdr_c);

    for (int i = 0; i < n_mobs; ++i) {
        const MobBuildResult* m = &mobs[i];
        int y0 = 60 + i * 150;
        ff_fill_rect(board, BW, BH, 16, y0, 896, y0 + 142, card_c, 0);
        ff_stroke_rect(board, BW, BH, 16, y0, 896, y0 + 142, 1, brd_c);

        char row_hdr[160];
        snprintf(row_hdr, sizeof(row_hdr), "%d. %s (%.1fKB | err=%.2fpx | c=%.2f | %s)",
                 i + 1, m->id, m->critic.file_size_kb, m->critic.ground_err_px, m->critic.contrast_p75, m->critic.verdict);
        ff_draw_label(board, BW, BH, 26, y0 + 8, row_hdr, cyan_c, card_c);

        if (m->idle0_rgba) {
            uint8_t* r = ff_resize_rgba_bilinear(m->idle0_rgba, 128, 128, 112, 112);
            ff_blit_rgba(board, BW, BH, r, 112, 112, 28, y0 + 28, 1);
            free(r);
        }
        if (m->walk2_rgba) {
            uint8_t* r = ff_resize_rgba_bilinear(m->walk2_rgba, 128, 128, 112, 112);
            ff_blit_rgba(board, BW, BH, r, 112, 112, 154, y0 + 28, 1);
            free(r);
        }
        if (m->atk3_rgba) {
            uint8_t* r = ff_resize_rgba_bilinear(m->atk3_rgba, 128, 128, 112, 112);
            ff_blit_rgba(board, BW, BH, r, 112, 112, 280, y0 + 28, 1);
            free(r);
        }
        if (m->pix0_rgba) {
            uint8_t* r = ff_resize_rgba_nearest(m->pix0_rgba, 48, 48, 96, 96);
            ff_blit_rgba(board, BW, BH, r, 96, 96, 416, y0 + 36, 1);
            free(r);
        }
        if (m->vox_rgba) {
            uint8_t* r = ff_resize_rgba_bilinear(m->vox_rgba, 160, 160, 112, 112);
            ff_blit_rgba(board, BW, BH, r, 112, 112, 534, y0 + 28, 1);
            free(r);
        }
        if (i == 0) {
            const struct { int lx; const char* lt; } cols[5] = {
                {58, "IDLE"}, {188, "WALK"}, {308, "ATTACK"}, {434, "48PX"}, {566, "VOXEL"}
            };
            for (int k = 0; k < 5; ++k) ff_draw_label(board, BW, BH, cols[k].lx, y0 + 124, cols[k].lt, text_c, lbl_bg);
        }

        char s1[64], s2[64], s3[64];
        snprintf(s1, sizeof(s1), "SCORE: %.1f", m->critic.quality_score);
        snprintf(s2, sizeof(s2), "48PX FILL: %.3f", m->critic.fill_48px);
        snprintf(s3, sizeof(s3), "STATUS: [%s]", m->critic.verdict);
        ff_draw_label(board, BW, BH, 668, y0 + 50, s1, pass_c, lbl_bg);
        ff_draw_label(board, BW, BH, 668, y0 + 76, s2, text_c, lbl_bg);
        ff_draw_label(board, BW, BH, 668, y0 + 102, s3, strcmp(m->critic.verdict, "PASS") == 0 ? pass_c : warn_c, lbl_bg);
    }

    if (heaven_rgba && hw > 0 && hh > 0) {
        uint8_t* hv = ff_resize_rgba_bilinear(heaven_rgba, hw, hh, 512, 288);
        if (n_mobs > 3) {
            if (mobs[0].walk2_rgba) ff_blit_rgba(hv, 512, 288, mobs[0].walk2_rgba, 128, 128, 110, 72, 1);
            if (mobs[1].atk3_rgba)  ff_blit_rgba(hv, 512, 288, mobs[1].atk3_rgba,  128, 128, 240, 108, 1);
            if (mobs[3].walk2_rgba) ff_blit_rgba(hv, 512, 288, mobs[3].walk2_rgba, 128, 128, 350, 128, 1);
        }
        ff_blit_rgba(board, BW, BH, hv, 512, 288, 912, 62, 1);
        free(hv);
        ff_draw_label(board, BW, BH, 922, 356, "HEAVEN SWARM: CHERUB + SANCTUM WARDEN + ABYSS SLIME", text_c, lbl_bg);
    }

    if (arena_rgb) {
        uint8_t* ar_src = (uint8_t*)malloc(1120 * 560 * 4);
        for (int p = 0; p < 1120 * 560; ++p) {
            ar_src[p*4+0] = arena_rgb[p*3+0];
            ar_src[p*4+1] = arena_rgb[p*3+1];
            ar_src[p*4+2] = arena_rgb[p*3+2];
            ar_src[p*4+3] = 255;
        }
        uint8_t* ar = ff_resize_rgba_bilinear(ar_src, 1120, 560, 512, 256);
        free(ar_src);
        if (n_mobs >= 6) {
            if (mobs[2].atk3_rgba)  ff_blit_rgba(ar, 512, 256, mobs[2].atk3_rgba,  128, 128, 60, 74, 1);
            if (mobs[4].walk2_rgba) ff_blit_rgba(ar, 512, 256, mobs[4].walk2_rgba, 128, 128, 200, 102, 1);
            if (mobs[5].atk3_rgba)  ff_blit_rgba(ar, 512, 256, mobs[5].atk3_rgba,  128, 128, 340, 82, 1);
        }
        ff_blit_rgba(board, BW, BH, ar, 512, 256, 912, 392, 1);
        free(ar);
        ff_draw_label(board, BW, BH, 922, 654, "DUNGEON SWARM: BONE SKIRMISHER + VOID CRAWLER + EMBER IMP", text_c, lbl_bg);
    }

    ff_fill_rect(board, BW, BH, 912, 690, 1424, 954, card_c, 0);
    ff_stroke_rect(board, BW, BH, 912, 690, 1424, 954, 2, brd_c);
    ff_draw_label(board, BW, BH, 924, 704, "BIOMECHANICS & PURE-C ENGINE SUMMARY:", gold_c, card_c);

    char tot_line[128];
    snprintf(tot_line, sizeof(tot_line), "TOTAL: %d FRAMES (5 STATES 2.5D+48PX) + 6 VOXELS IN %.2FS", total_frames, compile_sec);
    const char* notes[7] = {
        "1. HEAVEN_CHERUB  : WINGED HOVER + ORBIT SHARDS + BEAM",
        "2. SANCTUM_WARDEN : MARBLE SHIELD + HALBERD THRUST",
        "3. BONE_SKIRMISHER: HUNCHED RIBCAGE + BUCKLER + SCIMITAR",
        "4. ABYSS_SLIME    : SQUASH & STRETCH HOP + CRYSTAL",
        "5. VOID_CRAWLER   : 6-LEG ALTERNATING TRIPOD GAIT",
        "6. EMBER_IMP      : WINGED HOODED PYRO-IMP + BRAZIER",
        tot_line
    };
    for (int ni = 0; ni < 7; ++ni) {
        ff_draw_label(board, BW, BH, 924, 736 + ni * 30, notes[ni], text_c, card_c);
    }

    if (ff_write_png_rgba(out_path, board, BW, BH) != 0) output_error(out_path);
    free(board);
}

static int cmd_build_mobs(const char* bp_dir, const char* out_dir, int include_combat) {
    double t_total = now_sec();
    mkdir_p(out_dir);
    char exp_dir[1024];
    snprintf(exp_dir, sizeof(exp_dir), "%s/exports", out_dir);
    mkdir_p(exp_dir);

    uint8_t* arena_rgb = (uint8_t*)malloc(1120 * 560 * 3);
    ff_render_arena(1120, 560, arena_rgb);
    char arena_path[1024];
    snprintf(arena_path, sizeof(arena_path), "%s/bg_arena.png", out_dir);
    if (ff_write_png_rgb(arena_path, arena_rgb, 1120, 560) != 0) output_error(arena_path);

    uint8_t arena_bg_rgb[3];
    compute_arena_median_rgb(arena_rgb, 1120, 560, arena_bg_rgb);

    char heaven_out[1024], heaven_exe[FF_EXE_CAP + 64];
    snprintf(heaven_out, sizeof(heaven_out), "%s/bg_heaven_v4.png", out_dir);
    snprintf(heaven_exe, sizeof(heaven_exe), "%s/dist_mobs/bg_heaven_v4.png", g_exe_dir);
    if (ff_file_size(heaven_out) < 0 && ff_file_size(heaven_exe) >= 0)
        copy_file(heaven_exe, heaven_out);

    MobBuildResult mobs[6];
    int total_frames = 0;
    for (int i = 0; i < 6; ++i) {
        double t0 = now_sec();
        char bp_path[FF_EXE_CAP + 128];
        snprintf(bp_path, sizeof(bp_path), "%s/%s.ff.json", bp_dir, MOB_ORDER[i]);
        JVal* bp = j_parse_file(bp_path);
        if (!bp) {
            fprintf(stderr, "ERROR: Failed to parse %s\n", bp_path);
            free(arena_rgb);
            return 1;
        }
        if (compile_one_mob(bp, NULL, MOB_ORDER[i], out_dir, arena_bg_rgb, 1, 1, include_combat, 0, 0, 0, 1, NULL, 0, 0.0f, -1, &mobs[i]) != 0) {
            j_free(bp);
            free(arena_rgb);
            return 1;
        }
        j_free(bp);
        double dt = now_sec() - t0;
        int mob_frames = 0;
        for (int a = 0; a < mobs[i].n_anims; ++a) mob_frames += mobs[i].anims[a].frames * 2;
        total_frames += mob_frames;
        printf("[%d/6] %-16s (%s) | %d frames + voxel (%d) in %.2fs | err=%.2fpx contrast=%.2f [%s]\n",
               i + 1, mobs[i].id, mobs[i].display_zh, mob_frames, mobs[i].voxel_count, dt,
               mobs[i].critic.ground_err_px, mobs[i].critic.contrast_p75, mobs[i].critic.verdict);
    }

    double compile_sec = now_sec() - t_total;
    char* meta_json = build_meta_json_str(mobs, 6, compile_sec, total_frames, arena_bg_rgb);
    char meta_path[1024];
    snprintf(meta_path, sizeof(meta_path), "%s/mobs_meta.json", out_dir);
    write_data(meta_path, meta_json, strlen(meta_json));

    char lua_path[1024];
    snprintf(lua_path, sizeof(lua_path), "%s/mobs_manifest.lua", exp_dir);
    write_lua_manifest(lua_path, mobs, 6);

    int hw = 0, hh = 0;
    uint8_t* heaven_rgba = ff_read_png_rgba(heaven_out, &hw, &hh);
    char board_path[1024];
    snprintf(board_path, sizeof(board_path), "%s/mobs_board.png", out_dir);
    build_visual_board(board_path, mobs, 6, arena_rgb, heaven_rgba, hw, hh, compile_sec, total_frames);
    free(heaven_rgba);
    free(arena_rgb);

    char exe_tmpl[FF_EXE_CAP + 64], html_path[1024];
    snprintf(exe_tmpl, sizeof(exe_tmpl), "%s/native_cli/showcase_template.html", g_exe_dir);
    char* tmpl = read_text_file(exe_tmpl, NULL);
    const char* marker = "__MOBS_META_JSON__";
    char* pos = tmpl ? strstr(tmpl, marker) : NULL;
    if (!pos) {
        fprintf(stderr, "ERROR: missing or invalid template %s\n", exe_tmpl);
        return 1;
    }
    snprintf(html_path, sizeof(html_path), "%s/mobs_showcase.html", out_dir);
    FILE* hf = open_output(html_path);
    *pos = '\0';
    fputs(tmpl, hf);
    fputs(meta_json, hf);
    fputs(pos + strlen(marker), hf);
    finish_output(hf, html_path);
    free(tmpl);

    free(meta_json);
    for (int i = 0; i < 6; ++i) {
        free(mobs[i].idle0_rgba);
        free(mobs[i].walk2_rgba);
        free(mobs[i].atk3_rgba);
        free(mobs[i].pix0_rgba);
        free(mobs[i].vox_rgba);
    }
    printf("\nNative C Mob Pack complete in %.2fs -> %s\n", compile_sec, out_dir);
    return 0;
}

static void write_single_preview_html(const char* path, const char* meta_json) {
    FILE* f = open_output(path);
    fputs(
        "<!DOCTYPE html>\n<html lang=\"zh-CN\">\n<head>\n"
        "<meta charset=\"UTF-8\"/>\n<meta name=\"viewport\" content=\"width=device-width,initial-scale=1.0\"/>\n"
        "<title>Field-Forge · 单资产交互检视台</title>\n"
        "<style>\n"
        ":root{--bg:#0b0e17;--panel:#131826;--card:#192033;--border:#2a3452;--text:#eef2fc;--muted:#939fbc;--gold:#fbbf24;--accent:#38bdf8;--pass:#4ade80;}\n"
        "*{box-sizing:border-box;}body{margin:0;background:var(--bg);color:var(--text);font-family:-apple-system,BlinkMacSystemFont,\"PingFang SC\",sans-serif;padding:18px 22px;}\n"
        "header{display:flex;justify-content:space-between;align-items:center;border-bottom:1px solid var(--border);padding-bottom:12px;margin-bottom:16px;flex-wrap:wrap;gap:10px;}\n"
        "h1{margin:0;font-size:20px;color:var(--gold);}.sub{color:var(--muted);font-size:13px;margin-top:4px;}\n"
        ".pill{background:#172740;border:1px solid #2d5182;color:var(--accent);padding:6px 14px;border-radius:999px;font-size:12px;font-weight:600;}\n"
        ".grid{display:grid;grid-template-columns:1.5fr 1fr;gap:16px;}@media(max-width:980px){.grid{grid-template-columns:1fr;}}\n"
        ".panel{background:var(--panel);border:1px solid var(--border);border-radius:12px;padding:14px;}\n"
        ".panel h2{margin:0 0 10px 0;font-size:15px;color:var(--accent);}\n"
        ".toolbar{display:flex;flex-wrap:wrap;gap:8px;margin-bottom:10px;}\n"
        "button{background:var(--card);color:var(--text);border:1px solid var(--border);border-radius:8px;padding:7px 12px;font-size:12px;cursor:pointer;}\n"
        "button.active{background:#1d3c64;border-color:var(--accent);color:#fff;font-weight:600;}\n"
        "canvas{display:block;width:100%;height:auto;border-radius:10px;border:1px solid var(--border);background:#090c14;}\n"
        ".inspect-row{display:grid;grid-template-columns:1fr 1fr 1fr;gap:10px;margin-top:8px;}\n"
        ".ibox{background:#0e121e;border:1px solid var(--border);border-radius:8px;padding:10px;text-align:center;}\n"
        ".ibox img,.ibox canvas{max-width:128px;margin:0 auto 6px auto;border:none;background:transparent;}\n"
        ".statgrid{display:grid;grid-template-columns:1fr 1fr;gap:8px;margin-top:12px;}\n"
        ".sitem{background:#0e121e;border:1px solid var(--border);border-radius:8px;padding:8px 10px;font-size:12px;}\n"
        "</style>\n</head>\n<body>\n"
        "<header><div><h1 id=\"titleH\">Field-Forge 单资产预览</h1><div class=\"sub\" id=\"subH\"></div></div>"
        "<div class=\"pill\" id=\"topPill\"></div></header>\n"
        "<div class=\"grid\">\n"
        "  <div class=\"panel\">\n"
        "    <h2>一、实时动作舞台</h2>\n"
        "    <div class=\"toolbar\">\n"
        "      <button id=\"btnIdle\" onclick=\"setMode('idle')\">待机动作</button>\n"
        "      <button id=\"btnWalk\" class=\"active\" onclick=\"setMode('walk')\">巡逻移动</button>\n"
        "      <button id=\"btnAtk\" onclick=\"setMode('attack')\">攻击动作</button>\n"
        "      <button id=\"btnHit\" onclick=\"setMode('hit')\">受击反馈</button>\n"
        "      <button id=\"btnDeath\" onclick=\"setMode('death')\">倒地消散</button>\n"
        "      <button id=\"btnStyle\" onclick=\"toggleStyle()\">画风：2.5D 高清软阴影</button>\n"
        "      <button id=\"btnBox\" onclick=\"toggleBox()\">调试：锚点与判定框</button>\n"
        "    </div>\n"
        "    <div class=\"toolbar\" id=\"clipBar\" style=\"display:none;\"></div>\n"
        "    <div class=\"toolbar\" id=\"dirBar\" style=\"display:none;\"></div>\n"
        "    <div class=\"toolbar\" id=\"chBar\" style=\"display:none;\"></div>\n"
        "    <canvas id=\"stage\" width=\"960\" height=\"480\"></canvas>\n"
        "  </div>\n"
        "  <div class=\"panel\">\n"
        "    <h2>二、三形态特写与质检报告</h2>\n"
        "    <div class=\"inspect-row\">\n"
        "      <div class=\"ibox\"><canvas id=\"v25d\" width=\"128\" height=\"128\" style=\"max-width:168px;\"></canvas><div class=\"sub\" id=\"hdLbl\">2.5D 动作特写</div></div>\n"
        "      <div class=\"ibox\"><canvas id=\"vpix\" width=\"48\" height=\"48\" style=\"width:96px;image-rendering:pixelated;\"></canvas><div class=\"sub\" id=\"pixLbl\">48px 像素镜头</div></div>\n"
        "      <div class=\"ibox\"><img id=\"vvox\" width=\"128\" height=\"128\"/><div class=\"sub\" id=\"voxLbl\">3D 体素</div></div>\n"
        "    </div>\n"
        "    <div class=\"statgrid\" id=\"statGrid\"></div>\n"
        "  </div>\n"
        "</div>\n"
        "<script>\n"
        "const DATA = ", f);
    fputs(meta_json, f);
    fputs(
        ";\nconst M = DATA.mobs[0];\n"
        "const HS = (M.frame_size && M.frame_size[0]) ? M.frame_size[0] : 128;\n"
        "const PS = (M.pixel_size && M.pixel_size[0]) ? M.pixel_size[0] : 48;\n"
        "const PAX = M.pixel_foot_anchor_px || [M.foot_anchor_px[0]*PS/HS, M.foot_anchor_px[1]*PS/HS];\n"
        "const v25El = document.getElementById('v25d'); v25El.width = HS; v25El.height = HS;\n"
        "const vpixEl = document.getElementById('vpix'); vpixEl.width = PS; vpixEl.height = PS;\n"
        "document.getElementById('hdLbl').textContent = `${HS}px 2.5D 特写`;\n"
        "document.getElementById('pixLbl').textContent = `${PS}px 像素镜头`;\n"
        "document.getElementById('titleH').textContent = `${M.display_zh} (${M.id})`;\n"
        "document.getElementById('subH').textContent = `${M.role_zh} · ${M.directions.length} 方向 · ${HS}px · ${Object.keys(M.animations).length} 套动作`;\n"
        "document.getElementById('topPill').textContent = `总耗时 ${DATA.compile_sec}s · ${DATA.total_frames} 帧 · ${HS}px · 体素 ${M.voxel_count} · 质检 [${M.critic.verdict}]`;\n"
        "document.getElementById('vvox').src = M.voxel_preview;\n"
        "document.getElementById('voxLbl').textContent = `3D 体素 (${M.voxel_count})`;\n"
        "document.getElementById('statGrid').innerHTML = [\n"
        "  `高清单帧尺寸：${HS}×${HS}`,\n"
        "  `最大单张高清图集：${M.critic.file_size_kb} KB`,\n"
        "  M.grounded ? `接地误差：${M.critic.ground_err_px} px` : '接地检查：关闭',\n"
        "  `对比度 p75：${M.critic.contrast_p75}:1`,\n"
        "  `${PS}px 填充：${M.critic.fill_48px}`,\n"
        "  `逐帧检查：${M.critic.checked_frames} 帧`,\n"
        "  `触边 / 异常空帧：${M.critic.edge_frames} / ${M.critic.empty_frames}`,\n"
        "  `质检评分：${M.critic.quality_score} [${M.critic.verdict}]`\n"
        "].map(s => `<div class='sitem'>${s}</div>`).join('');\n"
        "let mode = M.animations.walk ? 'walk' : Object.keys(M.animations)[0];\n"
        "let pixelStyle = false, showBox = false, dirIdx = 0, autoTurn = false, manualDir = false, viewMode = 'rgb';\n"
        "let mouseLight = null;\n"
        "const baseModes=['idle','walk','attack','hit','death'];\n"
        "const clipBar=document.getElementById('clipBar');\n"
        "const customModes=Object.keys(M.animations).filter(name=>!baseModes.includes(name));\n"
        "if(customModes.length) clipBar.style.display='flex';\n"
        "const clipButtons=customModes.map(name=>{\n"
        "  const b=document.createElement('button'); b.dataset.clip=name; b.textContent=name;\n"
        "  b.onclick=()=>setMode(name); clipBar.appendChild(b); return b;\n"
        "});\n"
        "function setMode(m){ if(!M.animations[m])return; mode=m; if(m==='walk') manualDir=false;\n"
        "  baseModes.forEach((k,i)=>{\n"
        "    const ids=['btnIdle','btnWalk','btnAtk','btnHit','btnDeath'];\n"
        "    const el=document.getElementById(ids[i]); el.hidden=!M.animations[k]; el.classList.toggle('active',m===k);\n"
        "  });\n"
        "  clipButtons.forEach(b=>b.classList.toggle('active', b.dataset.clip===m));\n"
        "}\n"
        "setMode(mode);\n"
        "function toggleStyle(){ pixelStyle=!pixelStyle; const b=document.getElementById('btnStyle');\n"
        "  b.classList.toggle('active',pixelStyle); b.textContent=`画风：${pixelStyle?(PS+'px 像素'):'2.5D 高清软阴影'}`; }\n"
        "function toggleBox(){ showBox=!showBox; document.getElementById('btnBox').classList.toggle('active',showBox); }\n"
        "const dirBar = document.getElementById('dirBar');\n"
        "if (M.directions && M.directions.length > 1) {\n"
        "  dirBar.style.display = 'flex';\n"
        "  M.directions.forEach((d, i) => {\n"
        "    const b = document.createElement('button');\n"
        "    b.textContent = d.name.toUpperCase();\n"
        "    if (i === dirIdx) b.className = 'active';\n"
        "    b.onclick = () => { autoTurn = false; manualDir = true; dirIdx = i; refreshDirBtns(); };\n"
        "    dirBar.appendChild(b);\n"
        "  });\n"
        "  const ab = document.createElement('button');\n"
        "  ab.textContent = '自动转盘';\n"
        "  ab.onclick = () => { autoTurn = !autoTurn; refreshDirBtns(); };\n"
        "  dirBar.appendChild(ab);\n"
        "}\n"
        "function refreshDirBtns(){\n"
        "  const bs = dirBar.querySelectorAll('button');\n"
        "  M.directions.forEach((_, i) => bs[i].classList.toggle('active', !autoTurn && dirIdx === i));\n"
        "  if (bs[M.directions.length]) bs[M.directions.length].classList.toggle('active', autoTurn);\n"
        "}\n"
        "const chKeys = M.channels ? Object.keys(M.channels) : [];\n"
        "const chLabels = {rgb:'RGB 成品', normal:'Normal 法线', depth:'Depth 深度', mask:'Mask 蒙版', id:'ID 部件', albedo:'Albedo 固有色', emissive:'Emissive 自发光', relight:'2.5D 实时打光'};\n"
        "const chBar = document.getElementById('chBar');\n"
        "function setViewMode(vm){ viewMode = vm; chBar.querySelectorAll('button').forEach(b=>b.classList.toggle('active', b.dataset.vm===vm)); }\n"
        "if (chKeys.length > 0) {\n"
        "  chBar.style.display = 'flex';\n"
        "  const vmList = ['rgb', ...chKeys];\n"
        "  if (M.channels.normal) vmList.push('relight');\n"
        "  vmList.forEach(vm => {\n"
        "    const b = document.createElement('button');\n"
        "    b.dataset.vm = vm;\n"
        "    b.textContent = chLabels[vm] || vm;\n"
        "    if (vm === viewMode) b.className = 'active';\n"
        "    b.onclick = () => setViewMode(vm);\n"
        "    chBar.appendChild(b);\n"
        "  });\n"
        "}\n"
        "const imgs = { arena: new Image(), s: [], p: [], ch: {} };\n"
        "chKeys.forEach(k => { imgs.ch[k] = []; });\n"
        "let needed = 1 + M.directions.length * (2 + chKeys.length), ld = 0;\n"
        "function onLoad(){ if(++ld === needed) requestAnimationFrame(loop); }\n"
        "imgs.arena.onload = imgs.arena.onerror = onLoad; imgs.arena.src = 'bg_arena.png';\n"
        "M.directions.forEach((d, i) => {\n"
        "  const si = new Image(); si.onload = si.onerror = onLoad; si.src = d.sheet; imgs.s[i] = si;\n"
        "  const pi = new Image(); pi.onload = pi.onerror = onLoad; pi.src = d.pixel_sheet; imgs.p[i] = pi;\n"
        "  chKeys.forEach(k => {\n"
        "    const ci = new Image(); ci.onload = ci.onerror = onLoad;\n"
        "    ci.src = (d.channels && d.channels[k]) ? d.channels[k] : M.channels[k];\n"
        "    imgs.ch[k][i] = ci;\n"
        "  });\n"
        "});\n"
        "const stageEl = document.getElementById('stage');\n"
        "stageEl.addEventListener('mousemove', e => {\n"
        "  const r = stageEl.getBoundingClientRect();\n"
        "  mouseLight = { x: (e.clientX - r.left) * (960 / r.width), y: (e.clientY - r.top) * (480 / r.height) };\n"
        "});\n"
        "stageEl.addEventListener('mouseleave', () => { mouseLight = null; });\n"
        "const relNrmCan = document.createElement('canvas'); relNrmCan.width = HS; relNrmCan.height = HS;\n"
        "const relAlbCan = document.createElement('canvas'); relAlbCan.width = HS; relAlbCan.height = HS;\n"
        "const relOutCan = document.createElement('canvas'); relOutCan.width = HS; relOutCan.height = HS;\n"
        "const relNrmCtx = relNrmCan.getContext('2d', {willReadFrequently:true});\n"
        "const relAlbCtx = relAlbCan.getContext('2d', {willReadFrequently:true});\n"
        "const relOutCtx = relOutCan.getContext('2d');\n"
        "function renderRelit(activeDi, fi, sp, px, py, sz, activeFlip, lxStage, lyStage){\n"
        "  const nImg = imgs.ch.normal?.[activeDi];\n"
        "  const aImg = (imgs.ch.albedo?.[activeDi]) || imgs.s[activeDi] || imgs.s[0];\n"
        "  if(!nImg || !nImg.complete || !aImg || !aImg.complete) return aImg;\n"
        "  const sx = fi * HS, sy = sp.row * HS;\n"
        "  relNrmCtx.clearRect(0,0,HS,HS); relNrmCtx.drawImage(nImg, sx, sy, HS, HS, 0, 0, HS, HS);\n"
        "  relAlbCtx.clearRect(0,0,HS,HS); relAlbCtx.drawImage(aImg, sx, sy, HS, HS, 0, 0, HS, HS);\n"
        "  const nd = relNrmCtx.getImageData(0,0,HS,HS).data;\n"
        "  const ad = relAlbCtx.getImageData(0,0,HS,HS).data;\n"
        "  const od = relOutCtx.createImageData(HS,HS);\n"
        "  const d = od.data;\n"
        "  let ldx = ((lxStage - px) / (sz * 0.65)) * activeFlip;\n"
        "  let ldy = -(lyStage - (py - sz * 0.45)) / (sz * 0.65);\n"
        "  let ldz = 0.85;\n"
        "  const ll = Math.hypot(ldx, ldy, ldz) || 1;\n"
        "  ldx /= ll; ldy /= ll; ldz /= ll;\n"
        "  const hx = ldx, hy = ldy, hz = ldz + 1.0, hl = Math.hypot(hx, hy, hz) || 1;\n"
        "  const hnx = hx / hl, hny = hy / hl, hnz = hz / hl;\n"
        "  for(let i=0;i<HS*HS*4;i+=4){\n"
        "    const a = ad[i+3]; if(!a){ d[i+3]=0; continue; }\n"
        "    const na = nd[i+3];\n"
        "    if(na < 20){ d[i]=ad[i]; d[i+1]=ad[i+1]; d[i+2]=ad[i+2]; d[i+3]=a; continue; }\n"
        "    const nx = nd[i]/127.5 - 1.0, ny = nd[i+1]/127.5 - 1.0, nz = nd[i+2]/127.5 - 1.0;\n"
        "    const diff = Math.max(0, nx*ldx + ny*ldy + nz*ldz);\n"
        "    const rim = Math.pow(Math.max(0, 1.0 - Math.max(0, nz)), 2.2) * 0.32;\n"
        "    const spec = Math.pow(Math.max(0, nx*hnx + ny*hny + nz*hnz), 20.0) * 0.48;\n"
        "    const amb = 0.24 + Math.max(0, ny) * 0.14;\n"
        "    const k = amb + diff * 1.15;\n"
        "    d[i]   = Math.min(255, ad[i]   * (k * 1.04) + spec * 255 + rim * 96);\n"
        "    d[i+1] = Math.min(255, ad[i+1] * (k * 0.98) + spec * 225 + rim * 165);\n"
        "    d[i+2] = Math.min(255, ad[i+2] * (k * 0.90 + 0.12) + spec * 165 + rim * 255);\n"
        "    d[i+3] = a;\n"
        "  }\n"
        "  relOutCtx.putImageData(od, 0, 0);\n"
        "  return relOutCan;\n"
        "}\n"
        "let px=480, py=290, vx=88, vy=22, lastTs=performance.now();\n"
        "const scx=stageEl.getContext('2d'), c25=v25El.getContext('2d'), cpx=vpixEl.getContext('2d');\n"
        "function findDirIdx(name){ return M.directions.findIndex(d => d.name === name); }\n"
        "function loop(ts){\n"
        "  const dt=Math.min(0.05,(ts-lastTs)*0.001); lastTs=ts; const t=ts*0.001;\n"
        "  let activeDi = dirIdx;\n"
        "  let activeFlip = 1;\n"
        "  if (autoTurn && M.directions.length > 1) {\n"
        "    activeDi = Math.floor(t * 2.0) % M.directions.length;\n"
        "  } else if (mode === 'walk' && !manualDir) {\n"
        "    px += vx * dt; py += vy * dt;\n"
        "    if (px < 180 || px > 780) { vx *= -1; px = Math.max(180, Math.min(780, px)); }\n"
        "    if (py < 200 || py > 410) { vy *= -1; py = Math.max(200, Math.min(410, py)); }\n"
        "    if (M.directions.length > 1) {\n"
        "      const ei = findDirIdx('e'), wi = findDirIdx('w');\n"
        "      if (ei >= 0 && wi >= 0) { activeDi = (vx >= 0) ? ei : wi; if(dirIdx!==activeDi){dirIdx=activeDi; refreshDirBtns();} }\n"
        "    } else {\n"
        "      activeFlip = (vx >= 0) ? -1 : 1;\n"
        "    }\n"
        "  }\n"
        "  scx.clearRect(0,0,960,480); if(imgs.arena.complete) scx.drawImage(imgs.arena,0,0,960,480);\n"
        "  const sp=M.animations[mode]; const fi=Math.floor(t*sp.fps)%sp.frames;\n"
        "  const dispSize = Math.min(240, Math.max(172, HS * 0.92));\n"
        "  const sc = dispSize / HS, sz = dispSize, ax = M.foot_anchor_px[0] * sc, ay = M.foot_anchor_px[1] * sc;\n"
        "  scx.fillStyle='rgba(10,14,24,0.38)'; scx.beginPath(); scx.ellipse(px,py,34,11,0,0,Math.PI*2); scx.fill();\n"
        "  const lxStage = mouseLight ? mouseLight.x : (px + Math.cos(t * 1.4) * 180);\n"
        "  const lyStage = mouseLight ? mouseLight.y : (py - sz * 0.55 + Math.sin(t * 1.9) * 110);\n"
        "  const baseSim = imgs.s[activeDi] || imgs.s[0], pim = imgs.p[activeDi] || imgs.p[0];\n"
        "  let drawSim = (viewMode !== 'rgb' && viewMode !== 'relight' && imgs.ch[viewMode]) ? (imgs.ch[viewMode][activeDi] || baseSim) : baseSim;\n"
        "  let relitCanvas = (viewMode === 'relight') ? renderRelit(activeDi, fi, sp, px, py, sz, activeFlip, lxStage, lyStage) : null;\n"
        "  scx.save(); scx.translate(px,py); scx.scale(activeFlip,1);\n"
        "  if(pixelStyle){ const psc=sz/PS; scx.imageSmoothingEnabled=false; scx.drawImage(pim,fi*PS,sp.row*PS,PS,PS,-PAX[0]*psc,-PAX[1]*psc,sz,sz); }\n"
        "  else if(relitCanvas === relOutCan){ scx.imageSmoothingEnabled=true; scx.drawImage(relOutCan,0,0,HS,HS,-ax,-ay,sz,sz); }\n"
        "  else{ scx.imageSmoothingEnabled=(viewMode!=='id'); scx.drawImage(drawSim,fi*HS,sp.row*HS,HS,HS,-ax,-ay,sz,sz); }\n"
        "  if(showBox){ const r=(sp.records_by_direction?.[M.directions[activeDi].name] || sp.records)[fi], h=r.hurtbox_px;\n"
        "    scx.strokeStyle='#38bdf8'; scx.lineWidth=1.5; scx.strokeRect(h[0]*sc-ax,h[1]*sc-ay,h[2]*sc,h[3]*sc);\n"
        "    if(r.weapon_hitbox_px){ const w=r.weapon_hitbox_px; scx.strokeStyle='#f87171'; scx.lineWidth=2; scx.strokeRect(w[0]*sc-ax,w[1]*sc-ay,w[2]*sc,w[3]*sc); }\n"
        "    scx.fillStyle='#4ade80'; scx.beginPath(); scx.arc(0,0,4,0,Math.PI*2); scx.fill();\n"
        "  }\n"
        "  scx.restore();\n"
        "  if(viewMode === 'relight'){\n"
        "    const g = scx.createRadialGradient(lxStage,lyStage,2,lxStage,lyStage,26);\n"
        "    g.addColorStop(0,'rgba(255,244,180,0.95)'); g.addColorStop(1,'rgba(255,190,60,0)');\n"
        "    scx.fillStyle=g; scx.beginPath(); scx.arc(lxStage,lyStage,26,0,Math.PI*2); scx.fill();\n"
        "  }\n"
        "  c25.clearRect(0,0,HS,HS);\n"
        "  if(relitCanvas === relOutCan) c25.drawImage(relOutCan,0,0,HS,HS);\n"
        "  else c25.drawImage(drawSim,fi*HS,sp.row*HS,HS,HS,0,0,HS,HS);\n"
        "  cpx.imageSmoothingEnabled=false; cpx.clearRect(0,0,PS,PS); cpx.drawImage(pim,fi*PS,sp.row*PS,PS,PS,0,0,PS,PS);\n"
        "  requestAnimationFrame(loop);\n"
        "}\n"
        "</script>\n</body>\n</html>\n", f);
    finish_output(f, path);
}

static int cmd_build_single(const char* bp_path, const char* out_dir, const char* palette_path,
                            int n_dirs, int include_combat, int pixel_size_cli,
                            int hd_size_cli, uint32_t channels, int use_mem_cache,
                            const char* only_part_id, int enable_trim, float target_ppu,
                            int hd_style_cli,
                            const FFVfxOptions* vfx_opt_in) {
    double t0 = now_sec();
    mkdir_p(out_dir);
    JVal* bp = j_parse_file(bp_path);
    if (!bp) {
        fprintf(stderr, "ERROR: Cannot read blueprint %s\n", bp_path);
        return 1;
    }
    if (ff_vfx_is_blueprint(bp)) {
        FFVfxOptions vopt = vfx_opt_in ? *vfx_opt_in : (FFVfxOptions){0, 0, 0, 0, FF_VFX_STYLE_AUTO, -1, FF_VFX_BLEND_AUTO, 1, 1, out_dir, NULL, NULL, NULL, 0, 0.0f, 0};
        vopt.out_dir = out_dir;
        vopt.write_preview_html = 1;
        vopt.single_preview = 1;
        if (vopt.cell <= 0 && pixel_size_cli > 0) vopt.cell = pixel_size_cli;
        if (vopt.cell <= 0 && hd_size_cli > 0) vopt.cell = hd_size_cli;
        int rc = ff_vfx_build_blueprint(bp, &vopt);
        j_free(bp);
        return rc;
    }
    JVal* skin = NULL;
    if (palette_path) {
        skin = j_parse_file(palette_path);
        if (!skin) {
            fprintf(stderr, "ERROR: Cannot read palette %s\n", palette_path);
            j_free(bp);
            return 1;
        }
    }

    const char* base_id = j_str(j_obj_get(bp, "name"), "asset");
    char mob_id_buf[64];
    if (only_part_id && only_part_id[0]) {
        snprintf(mob_id_buf, sizeof(mob_id_buf), "%s_%s", base_id, only_part_id);
    } else {
        snprintf(mob_id_buf, sizeof(mob_id_buf), "%s", base_id);
    }
    const char* mob_id = mob_id_buf;
    uint8_t* arena_rgb = (uint8_t*)malloc(960 * 480 * 3);
    ff_render_arena(960, 480, arena_rgb);
    char arena_path[1024];
    snprintf(arena_path, sizeof(arena_path), "%s/bg_arena.png", out_dir);
    if (ff_write_png_rgb(arena_path, arena_rgb, 960, 480) != 0) output_error(arena_path);

    uint8_t bg[3];
    compute_arena_median_rgb(arena_rgb, 960, 480, bg);
    free(arena_rgb);

    MobBuildResult res;
    if (compile_one_mob(bp, skin, mob_id, out_dir, bg, 0, n_dirs, include_combat,
                        pixel_size_cli, hd_size_cli, channels, use_mem_cache,
                        only_part_id, enable_trim, target_ppu, hd_style_cli, &res) != 0) {
        j_free(skin);
        j_free(bp);
        return 1;
    }
    j_free(skin);
    j_free(bp);

    double dt = now_sec() - t0;
    int total_frames = 0;
    for (int a = 0; a < res.n_anims; ++a) total_frames += res.anims[a].frames * 2;
    total_frames *= res.n_dirs;
    char* meta_json = build_meta_json_str(&res, 1, dt, total_frames, bg);

    char meta_path[1024], lua_path[1024], prev_path[1024];
    snprintf(meta_path, sizeof(meta_path), "%s/%s_meta.json", out_dir, res.id);
    write_data(meta_path, meta_json, strlen(meta_json));

    snprintf(lua_path, sizeof(lua_path), "%s/%s_manifest.lua", out_dir, res.id);
    write_single_lua_manifest(lua_path, &res);

    snprintf(prev_path, sizeof(prev_path), "%s/preview.html", out_dir);
    write_single_preview_html(prev_path, meta_json);
    free(meta_json);
    free_mob_sockets(&res);

    printf("[SINGLE] %s (%s) | %d dirs | hd=%d px=%d anchor=[%.1f,%.1f] | %d frames + voxel (%d) in %.2fs | size=%.1fKB err=%.2fpx contrast=%.2f score=%.1f [%s] -> %s\n",
           res.id, res.display_zh, res.n_dirs, res.hd_size, res.pixel_size,
           res.pixel_foot_anchor_px[0], res.pixel_foot_anchor_px[1],
           total_frames, res.voxel_count, dt,
           res.critic.file_size_kb, res.critic.ground_err_px, res.critic.contrast_p75, res.critic.quality_score,
           res.critic.verdict, out_dir);
    return 0;
}

static int cmd_build_tiles(const char* theme, const char* out_dir, int tile_size) {
    if (tile_size < 64) tile_size = 64;
    if (tile_size > 256) tile_size = 256;
    mkdir_p(out_dir);
    static const char* THEMES[5] = {"crypt", "forest", "blood", "sanctum", "heaven"};
    int all = (strcmp(theme, "all") == 0);
    int prop_cell = 48;
    int prop_frames = 6;
    uint8_t* tile_rgb = (uint8_t*)malloc((size_t)tile_size * (size_t)tile_size * 3);
    uint8_t* props_rgba = (uint8_t*)malloc((size_t)(prop_cell * 4) * (size_t)(prop_cell * prop_frames) * 4);
    int built = 0;
    for (int i = 0; i < 5; ++i) {
        if (!all && strcmp(theme, THEMES[i]) != 0) continue;
        ff_render_pixel_tile(i, tile_size, tile_size, tile_rgb);
        ff_render_pixel_props(i, prop_cell, prop_frames, props_rgba);
        char tp[1024], pp[1024];
        snprintf(tp, sizeof(tp), "%s/tile_%s.png", out_dir, THEMES[i]);
        snprintf(pp, sizeof(pp), "%s/props_%s.png", out_dir, THEMES[i]);
        if (ff_write_png_rgb(tp, tile_rgb, tile_size, tile_size) != 0) output_error(tp);
        if (ff_write_png_rgba(pp, props_rgba, prop_cell * 4, prop_cell * prop_frames) != 0) output_error(pp);
        printf("[TILES] theme=%s -> tile_%s.png (%dx%d) + props_%s.png (%dx%d, %df)\n",
               THEMES[i], THEMES[i], tile_size, tile_size, THEMES[i], prop_cell * 4, prop_cell * prop_frames, prop_frames);
        built++;
    }
    free(tile_rgb);
    free(props_rgba);
    if (built == 0) {
        fprintf(stderr, "ERROR: Unknown theme '%s' (expected crypt|forest|blood|sanctum|heaven|all)\n", theme);
        return 1;
    }
    return 0;
}

static int parse_hex_color(const char* s, float out[3]) {
    if (!s) return -1;
    if (s[0] == '#') s++;
    if (strlen(s) != 6) return -1;
    unsigned int r = 0, g = 0, b = 0;
    if (sscanf(s, "%02x%02x%02x", &r, &g, &b) != 3) return -1;
    out[0] = (float)r / 255.0f;
    out[1] = (float)g / 255.0f;
    out[2] = (float)b / 255.0f;
    return 0;
}

static int cmd_build_fx(const char* kind_str, const char* hex_color, int cell, int n_frames, const char* out_dir, const char* name) {
    struct { const char* k; int id; float def[3]; int loop; } KINDS[7] = {
        {"flame",     0, {1.00f, 0.56f, 0.14f}, 1},
        {"burn",      1, {1.00f, 0.42f, 0.16f}, 1},
        {"vortex",    2, {0.48f, 0.95f, 0.74f}, 1},
        {"poison",    3, {0.54f, 0.90f, 0.32f}, 1},
        {"rune_ring", 4, {0.84f, 0.52f, 1.00f}, 1},
        {"slash",     5, {0.48f, 0.95f, 0.74f}, 0},
        {"bolt",      6, {0.72f, 0.58f, 1.00f}, 1}
    };
    int kid = -1, is_loop = 1;
    float tint[3] = {1.0f, 0.5f, 0.2f};
    for (int i = 0; i < 7; ++i) {
        if (strcmp(kind_str, KINDS[i].k) == 0) {
            kid = KINDS[i].id;
            is_loop = KINDS[i].loop;
            memcpy(tint, KINDS[i].def, sizeof(tint));
            break;
        }
    }
    if (kid < 0) {
        fprintf(stderr, "ERROR: Unknown fx kind '%s' (expected flame|burn|vortex|poison|rune_ring|slash|bolt)\n", kind_str);
        return 1;
    }
    if (hex_color) parse_hex_color(hex_color, tint);
    if (cell < 16) cell = 16;
    if (cell > 128) cell = 128;
    if (n_frames < 1) n_frames = 1;
    if (n_frames > 24) n_frames = 24;

    mkdir_p(out_dir);
    int w = cell * n_frames, h = cell;
    uint8_t* rgba = (uint8_t*)malloc((size_t)w * (size_t)h * 4);
    ff_render_pixel_fx_sheet(kid, cell, n_frames, tint, rgba);

    char base[128];
    if (name && name[0]) snprintf(base, sizeof(base), "%s", name);
    else snprintf(base, sizeof(base), "fx_%s", kind_str);

    char img_path[1024], json_path[1024];
    snprintf(img_path, sizeof(img_path), "%s/%s.png", out_dir, base);
    snprintf(json_path, sizeof(json_path), "%s/%s_fx.json", out_dir, base);
    if (ff_write_png_rgba(img_path, rgba, w, h) != 0) output_error(img_path);
    free(rgba);

    int fps = (kid == 5) ? 16 : 12;
    FILE* jf = open_output(json_path);
    fprintf(jf, "{\n  \"id\": \"%s\",\n  \"kind\": \"%s\",\n  \"cell\": %d,\n  \"frames\": %d,\n  \"fps\": %d,\n  \"loop\": %s,\n  \"pivot\": [%d, %d]\n}\n",
                base, kind_str, cell, n_frames, fps, is_loop ? "true" : "false", cell / 2, (kid <= 2) ? (int)(cell * 0.78f) : (cell / 2));
    finish_output(jf, json_path);
    printf("[FX] %s (%s) -> %s.png (%dx%d, %df, loop=%s)\n", base, kind_str, base, w, h, n_frames, is_loop ? "true" : "false");
    return 0;
}

static int cmd_build_vfx(const char* out_dir) {
    mkdir_p(out_dir);
    const int cp = 24, ck = 24;
    uint8_t* proj = (uint8_t*)malloc((size_t)(cp * 4) * (size_t)(cp * 7) * 4);
    uint8_t* pick = (uint8_t*)malloc((size_t)(ck * 4) * (size_t)(ck * 4) * 4);
    ff_render_pixel_vfx_pack(cp, proj, ck, pick);
    char p1[1024], p2[1024];
    snprintf(p1, sizeof(p1), "%s/vfx_projectiles.png", out_dir);
    snprintf(p2, sizeof(p2), "%s/vfx_pickups.png", out_dir);
    if (ff_write_png_rgba(p1, proj, cp * 4, cp * 7) != 0) output_error(p1);
    if (ff_write_png_rgba(p2, pick, ck * 4, ck * 4) != 0) output_error(p2);
    free(proj);
    free(pick);
    printf("[VFX] vfx_projectiles.png (%dx%d) + vfx_pickups.png (%dx%d) -> %s\n", cp * 4, cp * 7, ck * 4, ck * 4, out_dir);
    return 0;
}

static void print_help(void) {
    printf("FF-Engine Pure-C Native CLI (Zero Python, Zero CWD Dependency)\n"
           "Usage:\n"
           "  ./ff creature <file> --out asset.png [--surface map.png] [--wear damage.png] [--size width] [--anim name [--motion file] [--frame n]] [--pixel] [--reference]\n"
           "  ./ff sprite <file|-> --out sprite.png\n"
           "  ./ff describe\n"
           "  ./ff inspect <file|-> [--out check.png] [--size 256] [--anim walk] [--pixel] [--part id] [--phase 0] [--gpu|--no-gpu]\n"
           "  ./ff render <file|-> --out asset.png [--size 512x512] [--az 26] [--el 22] [--part id] [--anim idle] [--phase 0] [--draft] [--pixel] [--channels normal,depth,mask,id,albedo,emissive|all] [--mem-cache] [--gpu|--no-gpu]\n"
           "  ./ff build-mobs [--blueprints blueprints/mobs] [--out dist_mobs] [--no-combat] [--gpu|--no-gpu]\n"
           "  ./ff build <blueprint.ff.json> [--out dist_single] [--palette skin.json] [--dirs 1|4|8] [--hd-size 128..512] [--pixel-size 48] [--channels normal,depth,mask,id,albedo,emissive|all] [--part id] [--trim] [--ppu n] [--grid WxH] [--style smooth|pixel|cel|sakuga] [--mask mask.png] [--seed n] [--angle deg] [--blend add|alpha] [--outline|--no-outline] [--no-mem-cache] [--gpu|--no-gpu] [--no-combat]\n"
           "  ./ff build-tiles [--theme crypt|forest|blood|sanctum|heaven|all] [--out dist_tiles] [--size 128]\n"
           "  ./ff build-fx <preset|blueprint.ff.json> [--color #RRGGBB] [--size 64] [--frames 12] [--grid 6x3] [--style smooth|pixel|cel|sakuga] [--mask mask.png] [--seed n] [--angle deg] [--blend add|alpha] [--outline|--no-outline] [--legacy] [--out dist_fx] [--name fx_name]\n"
           "  ./ff build-vfx [--out dist_vfx]\n"
           "  ./ff serve <dir> [port]\n"
           "  ./ff help\n");
}

#ifdef _WIN32
int ff_main(int argc, char** argv) {
#else
int main(int argc, char** argv) {
#endif
    if (ff_exe_dir(g_exe_dir,sizeof(g_exe_dir)) != 0) strcpy(g_exe_dir,".");
    if (argc < 2 || strcmp(argv[1], "help") == 0 || strcmp(argv[1], "--help") == 0) {
        print_help();
        return 0;
    }
    if (!strcmp(argv[1],"describe")) {
        char path[FF_EXE_CAP+48];
        snprintf(path,sizeof(path),"%s/native_cli/scene_api.json",g_exe_dir);
        char* api=read_text_file(path,NULL);
        if (!api) { puts("{\"ok\":false,\"error\":\"missing native_cli/scene_api.json\"}"); return 1; }
        fputs(api,stdout);
        free(api);
        return 0;
    }
    if (!strcmp(argv[1],"creature")) return ff_creature_command(argc,argv);
    if (!strcmp(argv[1],"sprite")) return ff_scene_command(argc,argv);
    if (!strcmp(argv[1],"inspect") || !strcmp(argv[1],"render")) {
        for (int i = 3; i < argc; ++i) {
            if (!strcmp(argv[i], "--gpu")) ff_set_gpu_enabled(1);
            else if (!strcmp(argv[i], "--no-gpu") || !strcmp(argv[i], "--cpu")) ff_set_gpu_enabled(0);
        }
        if (ff_gpu_requested() && ff_gpu_init(g_exe_dir) != 0)
            fprintf(stderr, "FF: GPU unavailable, using CPU.\n");
        int rc = ff_scene_command(argc,argv);
        ff_gpu_shutdown();
        return rc;
    }
    if (strcmp(argv[1], "build-mobs") == 0) {
        char default_bp[FF_EXE_CAP + 32];
        snprintf(default_bp, sizeof(default_bp), "%s/blueprints/mobs", g_exe_dir);
        const char* bp_dir = default_bp;
        const char* out_dir = "dist_mobs";
        int include_combat = 1;
        for (int i = 2; i < argc; ++i) {
            if (strcmp(argv[i], "--blueprints") == 0 && i + 1 < argc) bp_dir = argv[++i];
            else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_dir = argv[++i];
            else if (strcmp(argv[i], "--no-combat") == 0) include_combat = 0;
            else if (strcmp(argv[i], "--no-gpu") == 0 || strcmp(argv[i], "--cpu") == 0) ff_set_gpu_enabled(0);
            else if (strcmp(argv[i], "--gpu") == 0) ff_set_gpu_enabled(1);
        }
        if (ff_gpu_requested() && ff_gpu_init(g_exe_dir) != 0)
            fprintf(stderr, "FF: GPU unavailable, using CPU.\n");
        int rc = cmd_build_mobs(bp_dir, out_dir, include_combat);
        ff_gpu_shutdown();
        return rc;
    }
    if (strcmp(argv[1], "build") == 0) {
        if (argc < 3) { print_help(); return 1; }
        const char* bp_path = argv[2];
        const char* out_dir = "dist_single";
        const char* palette_path = NULL;
        int n_dirs = 1;
        int include_combat = 1;
        int pixel_size_cli = 0;
        int hd_size_cli = 0;
        int hd_style_cli = -1;
        uint32_t channels = 0;
        int use_mem_cache = 1;
        const char* only_part_id = NULL;
        int enable_trim = 0;
        float target_ppu = 0.0f;
        FFVfxOptions vopt = {0, 0, 0, 0, FF_VFX_STYLE_AUTO, -1, FF_VFX_BLEND_AUTO, 1, 1, NULL, NULL, NULL, NULL, 0, 0.0f, 0};
        for (int i = 3; i < argc; ++i) {
            if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_dir = argv[++i];
            else if (strcmp(argv[i], "--palette") == 0 && i + 1 < argc) palette_path = argv[++i];
            else if (strcmp(argv[i], "--dirs") == 0 && i + 1 < argc) n_dirs = atoi(argv[++i]);
            else if (strcmp(argv[i], "--pixel-size") == 0 && i + 1 < argc) pixel_size_cli = atoi(argv[++i]);
            else if (strcmp(argv[i], "--hd-size") == 0 && i + 1 < argc) hd_size_cli = atoi(argv[++i]);
            else if (strcmp(argv[i], "--size") == 0 && i + 1 < argc) vopt.cell = atoi(argv[++i]);
            else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) vopt.frames = atoi(argv[++i]);
            else if (strcmp(argv[i], "--color") == 0 && i + 1 < argc) vopt.color_override = argv[++i];
            else if (strcmp(argv[i], "--name") == 0 && i + 1 < argc) vopt.name_override = argv[++i];
            else if (strcmp(argv[i], "--mask") == 0 && i + 1 < argc) vopt.mask_path = argv[++i];
            else if (strcmp(argv[i], "--seed") == 0 && i + 1 < argc) vopt.seed = (uint32_t)strtoul(argv[++i], NULL, 10);
            else if (strcmp(argv[i], "--angle") == 0 && i + 1 < argc) { vopt.angle_deg = (float)atof(argv[++i]); vopt.has_angle = 1; }
            else if (strcmp(argv[i], "--grid") == 0 && i + 1 < argc) {
                if (ff_vfx_parse_grid(argv[++i], &vopt.cols, &vopt.rows) != 0) {
                    fprintf(stderr, "ERROR: Invalid --grid value '%s' (expected WxH, e.g. 6x3)\n", argv[i]);
                    return 1;
                }
            }
            else if (strcmp(argv[i], "--style") == 0 && i + 1 < argc) {
                const char* sv = argv[++i];
                if (strcmp(sv, "smooth") == 0) { vopt.style = FF_VFX_STYLE_SMOOTH; hd_style_cli = 0; }
                else if (strcmp(sv, "pixel") == 0) vopt.style = FF_VFX_STYLE_PIXEL;
                else if (strcmp(sv, "cel") == 0) vopt.style = FF_VFX_STYLE_CEL;
                else if (strcmp(sv, "sakuga") == 0) vopt.style = FF_VFX_STYLE_SAKUGA;
                else if (strcmp(sv, "hd2d") == 0) { hd_style_cli = 7; }
                else { fprintf(stderr, "ERROR: Invalid --style '%s' (expected smooth|pixel|cel|sakuga|hd2d)\n", sv); return 1; }
            }
            else if (strcmp(argv[i], "--blend") == 0 && i + 1 < argc) {
                const char* bv = argv[++i];
                if (strcmp(bv, "add") == 0 || strcmp(bv, "additive") == 0) vopt.blend = FF_VFX_BLEND_ADD;
                else if (strcmp(bv, "alpha") == 0) vopt.blend = FF_VFX_BLEND_ALPHA;
                else { fprintf(stderr, "ERROR: Invalid --blend '%s' (expected add|alpha)\n", bv); return 1; }
            }
            else if (strcmp(argv[i], "--outline") == 0) vopt.outline = 1;
            else if (strcmp(argv[i], "--no-outline") == 0) vopt.outline = 0;
            else if (strcmp(argv[i], "--channels") == 0 && i + 1 < argc) {
                if (!ff_parse_channels(argv[++i], &channels)) {
                    fprintf(stderr, "ERROR: Invalid --channels value '%s' (expected normal,depth,mask,id,albedo,emissive|all)\n", argv[i]);
                    return 1;
                }
            }
            else if (strcmp(argv[i], "--no-mem-cache") == 0) use_mem_cache = 0;
            else if (strcmp(argv[i], "--mem-cache") == 0) use_mem_cache = 1;
            else if (strcmp(argv[i], "--no-gpu") == 0 || strcmp(argv[i], "--cpu") == 0) ff_set_gpu_enabled(0);
            else if (strcmp(argv[i], "--gpu") == 0) ff_set_gpu_enabled(1);
            else if (strcmp(argv[i], "--part") == 0 && i + 1 < argc) only_part_id = argv[++i];
            else if (strcmp(argv[i], "--trim") == 0) enable_trim = 1;
            else if (strcmp(argv[i], "--ppu") == 0 && i + 1 < argc) target_ppu = (float)atof(argv[++i]);
            else if (strcmp(argv[i], "--no-combat") == 0) include_combat = 0;
        }
        if (ff_gpu_requested() && ff_gpu_init(g_exe_dir) != 0)
            fprintf(stderr, "FF: GPU unavailable, using CPU.\n");
        int rc = cmd_build_single(bp_path, out_dir, palette_path, n_dirs, include_combat, pixel_size_cli, hd_size_cli, channels, use_mem_cache, only_part_id, enable_trim, target_ppu, hd_style_cli, &vopt);
        ff_gpu_shutdown();
        return rc;
    }
    if (strcmp(argv[1], "build-tiles") == 0) {
        const char* theme = "all";
        const char* out_dir = "dist_tiles";
        int sz = 128;
        for (int i = 2; i < argc; ++i) {
            if (strcmp(argv[i], "--theme") == 0 && i + 1 < argc) theme = argv[++i];
            else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_dir = argv[++i];
            else if (strcmp(argv[i], "--size") == 0 && i + 1 < argc) sz = atoi(argv[++i]);
        }
        return cmd_build_tiles(theme, out_dir, sz);
    }
    if (strcmp(argv[1], "build-fx") == 0) {
        if (argc < 3) { print_help(); return 1; }
        const char* kind_str = argv[2];
        const char* bp_path = NULL;
        const char* hex_color = NULL;
        const char* out_dir = "dist_fx";
        const char* name = NULL;
        int cell = 0, n_frames = 0, legacy = 0;
        FFVfxOptions vopt = {0, 0, 0, 0, FF_VFX_STYLE_AUTO, -1, FF_VFX_BLEND_AUTO, 1, 0, NULL, NULL, NULL, NULL, 0, 0.0f, 0};
        int start_i = 3;
        if (strcmp(kind_str, "--blueprint") == 0 && argc >= 4) {
            bp_path = argv[3];
            kind_str = NULL;
            start_i = 4;
        } else if (strstr(kind_str, ".json") != NULL) {
            bp_path = kind_str;
            kind_str = NULL;
        }
        for (int i = start_i; i < argc; ++i) {
            if (strcmp(argv[i], "--blueprint") == 0 && i + 1 < argc) bp_path = argv[++i];
            else if (strcmp(argv[i], "--color") == 0 && i + 1 < argc) hex_color = argv[++i];
            else if (strcmp(argv[i], "--size") == 0 && i + 1 < argc) cell = atoi(argv[++i]);
            else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) n_frames = atoi(argv[++i]);
            else if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_dir = argv[++i];
            else if (strcmp(argv[i], "--name") == 0 && i + 1 < argc) name = argv[++i];
            else if (strcmp(argv[i], "--mask") == 0 && i + 1 < argc) vopt.mask_path = argv[++i];
            else if (strcmp(argv[i], "--seed") == 0 && i + 1 < argc) vopt.seed = (uint32_t)strtoul(argv[++i], NULL, 10);
            else if (strcmp(argv[i], "--angle") == 0 && i + 1 < argc) { vopt.angle_deg = (float)atof(argv[++i]); vopt.has_angle = 1; }
            else if (strcmp(argv[i], "--legacy") == 0) legacy = 1;
            else if (strcmp(argv[i], "--grid") == 0 && i + 1 < argc) {
                if (ff_vfx_parse_grid(argv[++i], &vopt.cols, &vopt.rows) != 0) {
                    fprintf(stderr, "ERROR: Invalid --grid value '%s' (expected WxH, e.g. 6x3)\n", argv[i]);
                    return 1;
                }
            }
            else if (strcmp(argv[i], "--style") == 0 && i + 1 < argc) {
                const char* sv = argv[++i];
                if (strcmp(sv, "smooth") == 0) vopt.style = FF_VFX_STYLE_SMOOTH;
                else if (strcmp(sv, "pixel") == 0) vopt.style = FF_VFX_STYLE_PIXEL;
                else if (strcmp(sv, "cel") == 0) vopt.style = FF_VFX_STYLE_CEL;
                else if (strcmp(sv, "sakuga") == 0) vopt.style = FF_VFX_STYLE_SAKUGA;
                else { fprintf(stderr, "ERROR: Invalid --style '%s' (expected smooth|pixel|cel|sakuga)\n", sv); return 1; }
            }
            else if (strcmp(argv[i], "--blend") == 0 && i + 1 < argc) {
                const char* bv = argv[++i];
                if (strcmp(bv, "add") == 0 || strcmp(bv, "additive") == 0) vopt.blend = FF_VFX_BLEND_ADD;
                else if (strcmp(bv, "alpha") == 0) vopt.blend = FF_VFX_BLEND_ALPHA;
                else { fprintf(stderr, "ERROR: Invalid --blend '%s' (expected add|alpha)\n", bv); return 1; }
            }
            else if (strcmp(argv[i], "--outline") == 0) vopt.outline = 1;
            else if (strcmp(argv[i], "--no-outline") == 0) vopt.outline = 0;
        }
        if (legacy && kind_str) {
            return cmd_build_fx(kind_str, hex_color, cell > 0 ? cell : 48, n_frames > 0 ? n_frames : 8, out_dir, name);
        }
        vopt.cell = cell;
        vopt.frames = n_frames;
        vopt.out_dir = out_dir;
        vopt.name_override = name;
        vopt.color_override = hex_color;
        if (bp_path) {
            JVal* bp = j_parse_file(bp_path);
            if (!bp) { fprintf(stderr, "ERROR: Cannot read VFX blueprint %s\n", bp_path); return 1; }
            int rc = ff_vfx_build_blueprint(bp, &vopt);
            j_free(bp);
            return rc;
        }
        return ff_vfx_build_preset(kind_str, &vopt);
    }
    if (strcmp(argv[1], "build-vfx") == 0) {
        const char* out_dir = "dist_vfx";
        for (int i = 2; i < argc; ++i) {
            if (strcmp(argv[i], "--out") == 0 && i + 1 < argc) out_dir = argv[++i];
        }
        return cmd_build_vfx(out_dir);
    }
    if (strcmp(argv[1], "serve") == 0) {
        if (argc < 3) { print_help(); return 1; }
        const char* dir = argv[2];
        int port = (argc >= 4) ? atoi(argv[3]) : 18769;
        if (port <= 0) port = 18769;
        return ff_serve_dir(dir, port);
    }
    print_help();
    return 1;
}

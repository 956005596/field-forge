#ifdef __APPLE__
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include "ff_accel.h"
#include "ff_types.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    float eye[4];
    float right[4];
    float up[4];
    float fwd[4];
    float bmin[4];
    float bmax[4];
    float ortho_w;
    float ortho_h;
    float contrast_gain;
    float rim_gain;
    float hit_flash;
    float dissolve;
    int32_t W;
    int32_t H;
    int32_t style;
    int32_t n_ops;
    int32_t has_tree;
    int32_t n_custom_mats;
    int32_t want_normal;
    int32_t want_albedo;
} FFMetalUniforms;

typedef struct {
    float eye[4];
    float right[4];
    float up[4];
    float fwd[4];
    float bmin[4];
    float bmax[4];
    float vmin[4];
    float vmax[4];
    float inner_col[4];
    float mid_col[4];
    float outer_col[4];
    float ortho_w;
    float ortho_h;
    float thickness;
    float rise;
    float scale;
    float intensity;
    float front_opacity;
    float phase;
    int32_t W;
    int32_t H;
    int32_t n_ops;
    int32_t has_tree;
} FFMetalVolUniforms;

_Static_assert(sizeof(FFOp) == 64, "FFOp size mismatch with Metal FFOpGPU");
_Static_assert(sizeof(FFDistanceNode) == 44, "FFDistanceNode size mismatch with Metal FFTreeNodeGPU");
_Static_assert(sizeof(FFCustomMat) == 72, "FFCustomMat size mismatch with Metal FFCustomMatGPU");
_Static_assert(sizeof(FFMetalUniforms) == 152, "FFMetalUniforms size mismatch with Metal FFUniforms");
_Static_assert(sizeof(FFMetalVolUniforms) == 224, "FFMetalVolUniforms size mismatch with Metal FFVolAuraUniforms");

static id<MTLDevice> g_dev = nil;
static id<MTLCommandQueue> g_queue = nil;
static id<MTLComputePipelineState> g_pso = nil;
static id<MTLComputePipelineState> g_vol_pso = nil;

static id<MTLBuffer> g_ops_buf = nil;
static size_t g_ops_cap = 0;
static id<MTLBuffer> g_tree_buf = nil;
static size_t g_tree_cap = 0;
static id<MTLBuffer> g_mats_buf = nil;
static size_t g_mats_cap = 0;

static id<MTLBuffer> g_rgba_buf = nil;
static id<MTLBuffer> g_depth_buf = nil;
static id<MTLBuffer> g_mat_buf = nil;
static id<MTLBuffer> g_hit_buf = nil;
static id<MTLBuffer> g_em_buf = nil;
static id<MTLBuffer> g_norm_buf = nil;
static id<MTLBuffer> g_alb_buf = nil;
static size_t g_px_cap = 0;
static size_t g_norm_cap = 0;
static size_t g_alb_cap = 0;

static id<MTLBuffer> ensure_shared_buf(id<MTLBuffer>* slot, size_t* cap, size_t need_bytes) {
    if (need_bytes < 256) need_bytes = 256;
    if (*slot && *cap >= need_bytes) return *slot;
    size_t alloc_bytes = (*cap > 0) ? *cap : 256;
    while (alloc_bytes < need_bytes) alloc_bytes *= 2;
    if (*slot) [*slot release];
    *slot = [g_dev newBufferWithLength:alloc_bytes options:MTLResourceStorageModeShared];
    *cap = *slot ? alloc_bytes : 0;
    return *slot;
}

static int ff_metal_render_cb(const FFGpuRenderDesc* desc) {
    if (!g_pso || !g_queue || !desc || desc->W <= 0 || desc->H <= 0) return -1;
    if (!desc->ops || desc->n_ops <= 0) return -1;

    @autoreleasepool {
        size_t n_px = (size_t)desc->W * (size_t)desc->H;
        size_t ops_bytes = (size_t)desc->n_ops * sizeof(FFOp);
        id<MTLBuffer> opsBuf = ensure_shared_buf(&g_ops_buf, &g_ops_cap, ops_bytes);
        if (!opsBuf) return -1;
        memcpy([opsBuf contents], desc->ops, ops_bytes);

        int has_tree = (desc->tree && desc->n_tree_nodes > 0) ? 1 : 0;
        size_t tree_bytes = has_tree ? (size_t)desc->n_tree_nodes * sizeof(FFDistanceNode) : 64;
        id<MTLBuffer> treeBuf = ensure_shared_buf(&g_tree_buf, &g_tree_cap, tree_bytes);
        if (!treeBuf) return -1;
        if (has_tree) memcpy([treeBuf contents], desc->tree, (size_t)desc->n_tree_nodes * sizeof(FFDistanceNode));

        size_t mats_bytes = (desc->custom_mats && desc->n_custom_mats > 0)
            ? (size_t)desc->n_custom_mats * sizeof(FFCustomMat)
            : 128;
        id<MTLBuffer> matsBuf = ensure_shared_buf(&g_mats_buf, &g_mats_cap, mats_bytes);
        if (!matsBuf) return -1;
        if (desc->custom_mats && desc->n_custom_mats > 0) {
            memcpy([matsBuf contents], desc->custom_mats, (size_t)desc->n_custom_mats * sizeof(FFCustomMat));
        }

        if (n_px > g_px_cap) {
            size_t new_cap = (g_px_cap > 0) ? g_px_cap : 4096;
            while (new_cap < n_px) new_cap *= 2;
            [g_rgba_buf release];  g_rgba_buf  = [g_dev newBufferWithLength:new_cap * 4 options:MTLResourceStorageModeShared];
            [g_depth_buf release]; g_depth_buf = [g_dev newBufferWithLength:new_cap * sizeof(float) options:MTLResourceStorageModeShared];
            [g_mat_buf release];   g_mat_buf   = [g_dev newBufferWithLength:new_cap * sizeof(int32_t) options:MTLResourceStorageModeShared];
            [g_hit_buf release];   g_hit_buf   = [g_dev newBufferWithLength:new_cap options:MTLResourceStorageModeShared];
            [g_em_buf release];    g_em_buf    = [g_dev newBufferWithLength:new_cap * 16 options:MTLResourceStorageModeShared];
            if (!g_rgba_buf || !g_depth_buf || !g_mat_buf || !g_hit_buf || !g_em_buf) return -1;
            g_px_cap = new_cap;
        }

        id<MTLBuffer> normBuf = ensure_shared_buf(&g_norm_buf, &g_norm_cap, desc->normal_hi ? (n_px * 16) : 256);
        id<MTLBuffer> albBuf  = ensure_shared_buf(&g_alb_buf,  &g_alb_cap,  desc->albedo_hi ? (n_px * 4)  : 256);
        if (!normBuf || !albBuf) return -1;

        FFMetalUniforms u;
        memset(&u, 0, sizeof(u));
        u.eye[0] = desc->cam_params[0];   u.eye[1] = desc->cam_params[1];   u.eye[2] = desc->cam_params[2];
        u.right[0] = desc->cam_params[3]; u.right[1] = desc->cam_params[4]; u.right[2] = desc->cam_params[5];
        u.up[0] = desc->cam_params[6];    u.up[1] = desc->cam_params[7];    u.up[2] = desc->cam_params[8];
        u.fwd[0] = desc->cam_params[9];   u.fwd[1] = desc->cam_params[10];  u.fwd[2] = desc->cam_params[11];
        u.ortho_w = desc->cam_params[12];
        u.ortho_h = desc->cam_params[13];
        u.bmin[0] = desc->bmin[0]; u.bmin[1] = desc->bmin[1]; u.bmin[2] = desc->bmin[2];
        u.bmax[0] = desc->bmax[0]; u.bmax[1] = desc->bmax[1]; u.bmax[2] = desc->bmax[2];
        u.contrast_gain = desc->contrast_gain;
        u.rim_gain = desc->rim_gain;
        u.hit_flash = desc->hit_flash;
        u.dissolve = desc->dissolve;
        u.W = desc->W;
        u.H = desc->H;
        u.style = desc->style;
        u.n_ops = desc->n_ops;
        u.has_tree = has_tree;
        u.n_custom_mats = desc->n_custom_mats;
        u.want_normal = desc->normal_hi ? 1 : 0;
        u.want_albedo = desc->albedo_hi ? 1 : 0;

        id<MTLCommandBuffer> cmd = [g_queue commandBuffer];
        if (!cmd) return -1;
        id<MTLComputeCommandEncoder> enc = [cmd computeCommandEncoder];
        if (!enc) return -1;

        [enc setComputePipelineState:g_pso];
        [enc setBytes:&u length:sizeof(u) atIndex:0];
        [enc setBuffer:opsBuf      offset:0 atIndex:1];
        [enc setBuffer:treeBuf     offset:0 atIndex:2];
        [enc setBuffer:matsBuf     offset:0 atIndex:3];
        [enc setBuffer:g_rgba_buf  offset:0 atIndex:4];
        [enc setBuffer:g_depth_buf offset:0 atIndex:5];
        [enc setBuffer:g_mat_buf   offset:0 atIndex:6];
        [enc setBuffer:g_hit_buf   offset:0 atIndex:7];
        [enc setBuffer:g_em_buf    offset:0 atIndex:8];
        [enc setBuffer:normBuf     offset:0 atIndex:9];
        [enc setBuffer:albBuf      offset:0 atIndex:10];

        MTLSize tg = MTLSizeMake(8, 8, 1);
        MTLSize grid = MTLSizeMake((NSUInteger)((desc->W + 7) / 8), (NSUInteger)((desc->H + 7) / 8), 1);
        [enc dispatchThreadgroups:grid threadsPerThreadgroup:tg];
        [enc endEncoding];

        if (desc->vol_aura.enabled) {
            if (!g_vol_pso) return -1;
            id<MTLComputeCommandEncoder> venc = [cmd computeCommandEncoder];
            if (!venc) return -1;
            FFMetalVolUniforms vu;
            memset(&vu, 0, sizeof(vu));
            memcpy(vu.eye,   u.eye,   sizeof(vu.eye));
            memcpy(vu.right, u.right, sizeof(vu.right));
            memcpy(vu.up,    u.up,    sizeof(vu.up));
            memcpy(vu.fwd,   u.fwd,   sizeof(vu.fwd));
            memcpy(vu.bmin,  u.bmin,  sizeof(vu.bmin));
            memcpy(vu.bmax,  u.bmax,  sizeof(vu.bmax));
            float pad_xz = desc->vol_aura.thickness + 0.22f;
            float pad_up = desc->vol_aura.rise + desc->vol_aura.thickness + 0.16f;
            vu.vmin[0] = desc->bmin[0] - pad_xz;
            vu.vmin[1] = desc->bmin[1] - 0.01f;
            vu.vmin[2] = desc->bmin[2] - pad_xz;
            vu.vmax[0] = desc->bmax[0] + pad_xz;
            vu.vmax[1] = desc->bmax[1] + pad_up;
            vu.vmax[2] = desc->bmax[2] + pad_xz;
            vu.inner_col[0] = desc->vol_aura.inner[0]; vu.inner_col[1] = desc->vol_aura.inner[1]; vu.inner_col[2] = desc->vol_aura.inner[2];
            vu.mid_col[0]   = desc->vol_aura.mid[0];   vu.mid_col[1]   = desc->vol_aura.mid[1];   vu.mid_col[2]   = desc->vol_aura.mid[2];
            vu.outer_col[0] = desc->vol_aura.outer[0]; vu.outer_col[1] = desc->vol_aura.outer[1]; vu.outer_col[2] = desc->vol_aura.outer[2];
            vu.ortho_w = u.ortho_w;
            vu.ortho_h = u.ortho_h;
            vu.thickness = desc->vol_aura.thickness;
            vu.rise = desc->vol_aura.rise;
            vu.scale = desc->vol_aura.scale;
            vu.intensity = desc->vol_aura.intensity;
            vu.front_opacity = desc->vol_aura.front_opacity;
            vu.phase = desc->vol_aura.phase;
            vu.W = desc->W;
            vu.H = desc->H;
            vu.n_ops = desc->n_ops;
            vu.has_tree = has_tree;

            [venc setComputePipelineState:g_vol_pso];
            [venc setBytes:&vu length:sizeof(vu) atIndex:0];
            [venc setBuffer:opsBuf      offset:0 atIndex:1];
            [venc setBuffer:treeBuf     offset:0 atIndex:2];
            [venc setBuffer:g_rgba_buf  offset:0 atIndex:3];
            [venc setBuffer:g_depth_buf offset:0 atIndex:4];
            [venc setBuffer:g_hit_buf   offset:0 atIndex:5];
            [venc setBuffer:g_em_buf    offset:0 atIndex:6];
            [venc dispatchThreadgroups:grid threadsPerThreadgroup:tg];
            [venc endEncoding];
        }

        [cmd commit];
        [cmd waitUntilCompleted];
        if ([cmd status] != MTLCommandBufferStatusCompleted) return -1;

        const uint8_t* g_rgba = (const uint8_t*)[g_rgba_buf contents];
        const float*   g_em   = (const float*)[g_em_buf contents];
        memcpy(desc->depth_hi, [g_depth_buf contents], n_px * sizeof(float));
        memcpy(desc->mat_hi,   [g_mat_buf contents],   n_px * sizeof(int32_t));
        memcpy(desc->hit_hi,   [g_hit_buf contents],   n_px);

        uint8_t* dst_rgb = desc->raw_rgb;
        uint8_t* dst_a   = desc->raw_a;
        float*   dst_em  = desc->em_hi;
        for (size_t i = 0; i < n_px; ++i) {
            dst_rgb[i * 3 + 0] = g_rgba[i * 4 + 0];
            dst_rgb[i * 3 + 1] = g_rgba[i * 4 + 1];
            dst_rgb[i * 3 + 2] = g_rgba[i * 4 + 2];
            dst_a[i]           = g_rgba[i * 4 + 3];
            dst_em[i * 3 + 0]  = g_em[i * 4 + 0];
            dst_em[i * 3 + 1]  = g_em[i * 4 + 1];
            dst_em[i * 3 + 2]  = g_em[i * 4 + 2];
        }
        if (desc->normal_hi) {
            const float* g_norm = (const float*)[normBuf contents];
            float* dst_n = desc->normal_hi;
            for (size_t i = 0; i < n_px; ++i) {
                dst_n[i * 3 + 0] = g_norm[i * 4 + 0];
                dst_n[i * 3 + 1] = g_norm[i * 4 + 1];
                dst_n[i * 3 + 2] = g_norm[i * 4 + 2];
            }
        }
        if (desc->albedo_hi) {
            memcpy(desc->albedo_hi, [albBuf contents], n_px * 4);
        }
        return 0;
    }
}

int ff_metal_init(const char* exe_dir) {
    if (g_pso) return 0;
    @autoreleasepool {
        g_dev = MTLCreateSystemDefaultDevice();
        if (!g_dev) {
            if (getenv("FF_METAL_DEBUG")) fprintf(stderr, "[FF_METAL] MTLCreateSystemDefaultDevice() returned nil\n");
            return -1;
        }

        id<MTLLibrary> lib = nil;
        NSError* err = nil;
        if (exe_dir && exe_dir[0]) {
            char lib_path[1024], src_path[1024];
            snprintf(lib_path, sizeof(lib_path), "%s/native_cli/ff_shader.metallib", exe_dir);
            snprintf(src_path, sizeof(src_path), "%s/native_cli/ff_shader.metal", exe_dir);
            NSFileManager* fm = [NSFileManager defaultManager];
            NSString* nsLib = [NSString stringWithUTF8String:lib_path];
            NSString* nsSrc = [NSString stringWithUTF8String:src_path];
            BOOL use_lib = [fm fileExistsAtPath:nsLib];
            if (use_lib && [fm fileExistsAtPath:nsSrc]) {
                NSDictionary* libAttr = [fm attributesOfItemAtPath:nsLib error:nil];
                NSDictionary* srcAttr = [fm attributesOfItemAtPath:nsSrc error:nil];
                NSDate* libDate = libAttr[NSFileModificationDate];
                NSDate* srcDate = srcAttr[NSFileModificationDate];
                if (libDate && srcDate && [srcDate compare:libDate] == NSOrderedDescending) use_lib = NO;
            }
            if (use_lib) {
                NSURL* url = [NSURL fileURLWithPath:nsLib];
                lib = [g_dev newLibraryWithURL:url error:&err];
            }
            if (!lib) {
                err = nil;
                NSString* code = [NSString stringWithContentsOfFile:nsSrc encoding:NSUTF8StringEncoding error:&err];
                if (code) {
                    MTLCompileOptions* opts = [[MTLCompileOptions alloc] init];
                    lib = [g_dev newLibraryWithSource:code options:opts error:&err];
                    [opts release];
                    if (!lib && err) {
                        fprintf(stderr, "[FF_METAL] shader compile failed: %s\n", [[err localizedDescription] UTF8String]);
                    }
                }
            }
        }
        if (!lib) {
            [g_dev release];
            g_dev = nil;
            return -1;
        }
        id<MTLFunction> fn = [lib newFunctionWithName:@"ff_render_kernel"];
        id<MTLFunction> vol_fn = [lib newFunctionWithName:@"ff_volumetric_aura_kernel"];
        [lib release];
        if (!fn) {
            [vol_fn release];
            [g_dev release];
            g_dev = nil;
            return -1;
        }
        g_pso = [g_dev newComputePipelineStateWithFunction:fn error:&err];
        [fn release];
        if (vol_fn) {
            g_vol_pso = [g_dev newComputePipelineStateWithFunction:vol_fn error:&err];
            [vol_fn release];
        }
        if (!g_pso) {
            [g_vol_pso release]; g_vol_pso = nil;
            [g_dev release];
            g_dev = nil;
            return -1;
        }
        g_queue = [g_dev newCommandQueue];
        if (!g_queue) {
            [g_vol_pso release]; g_vol_pso = nil;
            [g_pso release]; g_pso = nil;
            [g_dev release]; g_dev = nil;
            return -1;
        }
        ff_register_gpu_renderer(ff_metal_render_cb);
        return 0;
    }
}

void ff_metal_shutdown(void) {
    ff_register_gpu_renderer(NULL);
    @autoreleasepool {
        [g_ops_buf release];  g_ops_buf = nil;  g_ops_cap = 0;
        [g_tree_buf release]; g_tree_buf = nil; g_tree_cap = 0;
        [g_mats_buf release]; g_mats_buf = nil; g_mats_cap = 0;
        [g_rgba_buf release]; g_rgba_buf = nil;
        [g_depth_buf release]; g_depth_buf = nil;
        [g_mat_buf release];  g_mat_buf = nil;
        [g_hit_buf release];  g_hit_buf = nil;
        [g_em_buf release];   g_em_buf = nil;
        [g_norm_buf release]; g_norm_buf = nil; g_norm_cap = 0;
        [g_alb_buf release];  g_alb_buf = nil;  g_alb_cap = 0;
        g_px_cap = 0;
        [g_vol_pso release]; g_vol_pso = nil;
        [g_pso release];   g_pso = nil;
        [g_queue release]; g_queue = nil;
        [g_dev release];   g_dev = nil;
    }
}
#endif

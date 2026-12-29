#ifdef __APPLE__
#import <Foundation/Foundation.h>
#import <Metal/Metal.h>
#include "ff_accel.h"
#include "ff_types.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "ff_gpu_data.h"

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

        FFUniforms u = ff_uniforms(desc);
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
            FFVolUniforms vu = ff_vol_uniforms(desc, u);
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

        ff_unpack_pixels(desc, [g_rgba_buf contents], [g_em_buf contents], [normBuf contents]);
        memcpy(desc->depth_hi, [g_depth_buf contents], n_px * sizeof(float));
        memcpy(desc->mat_hi, [g_mat_buf contents], n_px * sizeof(int32_t));
        memcpy(desc->hit_hi, [g_hit_buf contents], n_px);
        if (desc->albedo_hi) memcpy(desc->albedo_hi, [albBuf contents], n_px * 4);
        return 0;
    }
}

int ff_gpu_init(const char* exe_dir) {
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

void ff_gpu_shutdown(void) {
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

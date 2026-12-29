#include "ff_gpu_data.h"
#include "ff_platform.h"
#include <array>
#include <stdexcept>
#include <string>
#include <vector>

#ifdef _WIN32
#define CL_TARGET_OPENCL_VERSION 120
#include <windows.h>
#include <CL/cl.h>
#else
#include <OpenCL/opencl.h>
#endif

namespace {
// Load the system ICD only when requested. A missing driver must not prevent CPU use.
#ifdef _WIN32
HMODULE library;
#define FF_CL_FUNCTIONS(X) \
    X(clGetPlatformIDs) X(clGetDeviceIDs) X(clGetDeviceInfo) X(clCreateContext) \
    X(clCreateCommandQueue) X(clCreateProgramWithSource) X(clBuildProgram) \
    X(clGetProgramBuildInfo) X(clCreateKernel) X(clCreateBuffer) X(clSetKernelArg) \
    X(clEnqueueWriteBuffer) X(clEnqueueReadBuffer) X(clEnqueueNDRangeKernel) \
    X(clReleaseMemObject) X(clReleaseKernel) X(clReleaseProgram) \
    X(clReleaseCommandQueue) X(clReleaseContext)
#define DECLARE(name) decltype(&::name) name;
FF_CL_FUNCTIONS(DECLARE)
#undef DECLARE

bool load_driver() {
    library = LoadLibraryExW(L"OpenCL.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!library) return false;
#define LOAD(name) name = reinterpret_cast<decltype(name)>(GetProcAddress(library, #name)); if (!name) return false;
    FF_CL_FUNCTIONS(LOAD)
#undef LOAD
    return true;
}
#endif

cl_context context;
cl_command_queue queue;
cl_program program;
cl_kernel render, aura;
char device_name[256];

void check(cl_int status) {
    if (status != CL_SUCCESS) throw std::runtime_error("OpenCL error " + std::to_string(status));
}

struct Buffer {
    cl_mem handle = nullptr;
    size_t capacity = 0;

    void reserve(size_t bytes) {
        if (bytes <= capacity) return;
        if (handle) clReleaseMemObject(handle);
        capacity = 0;
        cl_int status;
        handle = clCreateBuffer(context, CL_MEM_READ_WRITE, bytes, nullptr, &status);
        check(status);
        capacity = bytes;
    }
    void upload(const void* data, size_t bytes) {
        reserve(bytes ? bytes : 1);
        if (bytes) check(clEnqueueWriteBuffer(queue, handle, CL_TRUE, 0, bytes, data, 0, nullptr, nullptr));
    }
    void download(void* data, size_t bytes) const {
        check(clEnqueueReadBuffer(queue, handle, CL_TRUE, 0, bytes, data, 0, nullptr, nullptr));
    }
    void release() {
        if (handle) clReleaseMemObject(handle);
        handle = nullptr;
        capacity = 0;
    }
};

enum Slot { Params, Ops, Tree, Materials, Rgba, Depth, Id, Hit, Emission, Normal, Albedo, VolParams, Count };
std::array<Buffer, Count> buffers;
std::vector<uint8_t> rgba;
std::vector<float> emission, normals;

void dispatch(cl_kernel kernel, std::initializer_list<Slot> args, const size_t* grid) {
    cl_uint index = 0;
    for (Slot slot : args) {
        check(clSetKernelArg(kernel, index++, sizeof(cl_mem), &buffers[slot].handle));
    }
    check(clEnqueueNDRangeKernel(queue, kernel, 2, nullptr, grid, nullptr, 0, nullptr, nullptr));
}

int render_scene(const FFGpuRenderDesc* desc) {
    if (!desc || desc->W <= 0 || desc->H <= 0 || desc->n_ops <= 0) return -1;
    try {
        const size_t grid[] = {size_t(desc->W), size_t(desc->H)};
        const size_t pixels = grid[0] * grid[1];
        const FFUniforms u = ff_uniforms(desc);
        buffers[Params].upload(&u, sizeof(u));
        buffers[Ops].upload(desc->ops, desc->n_ops * sizeof(FFOp));
        buffers[Tree].upload(desc->tree, u.has_tree ? desc->n_tree_nodes * sizeof(FFDistanceNode) : 0);
        buffers[Materials].upload(desc->custom_mats, desc->n_custom_mats * sizeof(FFCustomMat));
        buffers[Rgba].reserve(pixels * 4);
        buffers[Depth].reserve(pixels * sizeof(float));
        buffers[Id].reserve(pixels * sizeof(int32_t));
        buffers[Hit].reserve(pixels);
        buffers[Emission].reserve(pixels * 4 * sizeof(float));
        buffers[Normal].reserve(u.want_normal ? pixels * 4 * sizeof(float) : 1);
        buffers[Albedo].reserve(u.want_albedo ? pixels * 4 : 1);
        dispatch(render, {Params, Ops, Tree, Materials, Rgba, Depth, Id, Hit, Emission, Normal, Albedo}, grid);
        if (desc->vol_aura.enabled) {
            const FFVolUniforms vol = ff_vol_uniforms(desc, u);
            buffers[VolParams].upload(&vol, sizeof(vol));
            dispatch(aura, {VolParams, Ops, Tree, Rgba, Depth, Hit, Emission}, grid);
        }
        rgba.resize(pixels * 4);
        emission.resize(pixels * 4);
        buffers[Rgba].download(rgba.data(), rgba.size());
        buffers[Emission].download(emission.data(), emission.size() * sizeof(float));
        buffers[Depth].download(desc->depth_hi, pixels * sizeof(float));
        buffers[Id].download(desc->mat_hi, pixels * sizeof(int32_t));
        buffers[Hit].download(desc->hit_hi, pixels);
        if (u.want_normal) {
            normals.resize(pixels * 4);
            buffers[Normal].download(normals.data(), normals.size() * sizeof(float));
        }
        if (u.want_albedo) buffers[Albedo].download(desc->albedo_hi, pixels * 4);
        ff_unpack_pixels(desc, rgba.data(), emission.data(), normals.data());
        return 0;
    } catch (const std::exception& error) {
        fprintf(stderr, "FF: %s\n", error.what());
        return -1;
    }
}

cl_device_id find_device() {
    cl_uint count = 0;
    check(clGetPlatformIDs(0, nullptr, &count));
    if (!count) return nullptr;
    std::vector<cl_platform_id> platforms(count);
    check(clGetPlatformIDs(count, platforms.data(), nullptr));
    for (auto platform : platforms) {
        cl_device_id id;
        if (clGetDeviceIDs(platform, CL_DEVICE_TYPE_GPU, 1, &id, nullptr) != CL_SUCCESS) continue;
        cl_bool available, compiler;
        if (clGetDeviceInfo(id, CL_DEVICE_AVAILABLE, sizeof(available), &available, nullptr) != CL_SUCCESS ||
            clGetDeviceInfo(id, CL_DEVICE_COMPILER_AVAILABLE, sizeof(compiler), &compiler, nullptr) != CL_SUCCESS ||
            !available || !compiler) continue;
        return id;
    }
    return nullptr;
}

std::string shader_source(const char* dir) {
    std::string path = std::string(dir) + "/native_cli/ff_shader.cl";
    int64_t length = ff_file_size(path.c_str());
    if (length <= 0 || length > 1024 * 1024) throw std::runtime_error("Missing or invalid " + path);
    std::string source(size_t(length), '\0');
    FILE* file = ff_open(path.c_str(), "rb");
    if (!file) throw std::runtime_error("Cannot open " + path);
    size_t bytes = fread(source.data(), 1, source.size(), file);
    fclose(file);
    if (bytes != source.size()) throw std::runtime_error("Cannot read " + path);
    return source;
}

int init_opencl(const char* dir) {
    try {
#ifdef _WIN32
        if (!load_driver()) return -1;
#endif
        cl_device_id device = find_device();
        if (!device) return -1;
        check(clGetDeviceInfo(device, CL_DEVICE_NAME, sizeof(device_name), device_name, nullptr));
        const auto source = shader_source(dir);
        const char* text = source.c_str();
        cl_int status;
        context = clCreateContext(nullptr, 1, &device, nullptr, nullptr, &status);
        check(status);
        queue = clCreateCommandQueue(context, device, 0, &status);
        check(status);
        program = clCreateProgramWithSource(context, 1, &text, nullptr, &status);
        check(status);
        status = clBuildProgram(program, 1, &device, "-cl-std=CL1.2", nullptr, nullptr);
        if (status != CL_SUCCESS) {
            size_t size = 0;
            clGetProgramBuildInfo(program, device, CL_PROGRAM_BUILD_LOG, 0, nullptr, &size);
            std::string log(size, '\0');
            clGetProgramBuildInfo(program, device, CL_PROGRAM_BUILD_LOG, size, log.data(), nullptr);
            fprintf(stderr, "FF: OpenCL build failed on %s\n%s\n", device_name, log.c_str());
            check(status);
        }
        render = clCreateKernel(program, "ff_render_kernel", &status);
        check(status);
        aura = clCreateKernel(program, "ff_volumetric_aura_kernel", &status);
        check(status);
        fprintf(stderr, "FF: OpenCL device %s\n", device_name);
        ff_register_gpu_renderer(render_scene);
        return 0;
    } catch (const std::exception& error) {
        fprintf(stderr, "FF: %s\n", error.what());
        return -1;
    }
}

void shutdown_opencl() {
    ff_register_gpu_renderer(nullptr);
    for (auto& buffer : buffers) buffer.release();
    if (aura) clReleaseKernel(aura);
    if (render) clReleaseKernel(render);
    if (program) clReleaseProgram(program);
    if (queue) clReleaseCommandQueue(queue);
    if (context) clReleaseContext(context);
#ifdef _WIN32
    if (library) FreeLibrary(library);
#endif
}

} // namespace

extern "C" const char* ff_opencl_device() { return device_name; }
int ff_gpu_init(const char* dir) { return init_opencl(dir); }
void ff_gpu_shutdown() { shutdown_opencl(); }

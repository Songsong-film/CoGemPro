// CoGem Pro - OpenCL backend loaded at run time (no OpenCL SDK, headers or import library needed).
// If anything fails (no driver, no GPU, kernel build error) create() returns nullptr and the caller uses the CPU engine.
#pragma once
#include <cstdint>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "GpuDevice.h"

#if defined(_WIN32)
  #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
  #endif
  #ifndef NOMINMAX
  #define NOMINMAX
  #endif
  #include <windows.h>
  #define FILM_CL_CALL __stdcall
#else
  #include <dlfcn.h>
  #define FILM_CL_CALL
#endif

namespace film { namespace gpu { namespace cl {

typedef int32_t cl_int; typedef uint32_t cl_uint; typedef uint64_t cl_ulong;
typedef struct _cl_platform_id* cl_platform_id; typedef struct _cl_device_id* cl_device_id;
typedef struct _cl_context* cl_context; typedef struct _cl_command_queue* cl_command_queue;
typedef struct _cl_mem* cl_mem; typedef struct _cl_program* cl_program; typedef struct _cl_kernel* cl_kernel;
typedef struct _cl_event* cl_event;

static const cl_int CL_SUCCESS_ = 0;
static const cl_ulong CL_DEVICE_TYPE_GPU_ = 4;
static const cl_uint CL_DEVICE_NAME_ = 0x102B, CL_DEVICE_GLOBAL_MEM_SIZE_ = 0x101F, CL_PROGRAM_BUILD_LOG_ = 0x1183;
static const cl_ulong CL_MEM_READ_WRITE_ = 1;
static const intptr_t CL_CONTEXT_PLATFORM_ = 0x1084;

struct Api {
    cl_int (FILM_CL_CALL *GetPlatformIDs)(cl_uint, cl_platform_id*, cl_uint*) = nullptr;
    cl_int (FILM_CL_CALL *GetDeviceIDs)(cl_platform_id, cl_ulong, cl_uint, cl_device_id*, cl_uint*) = nullptr;
    cl_int (FILM_CL_CALL *GetDeviceInfo)(cl_device_id, cl_uint, size_t, void*, size_t*) = nullptr;
    cl_context (FILM_CL_CALL *CreateContext)(const intptr_t*, cl_uint, const cl_device_id*, void*, void*, cl_int*) = nullptr;
    cl_command_queue (FILM_CL_CALL *CreateCommandQueue)(cl_context, cl_device_id, cl_ulong, cl_int*) = nullptr;
    cl_program (FILM_CL_CALL *CreateProgramWithSource)(cl_context, cl_uint, const char**, const size_t*, cl_int*) = nullptr;
    cl_int (FILM_CL_CALL *BuildProgram)(cl_program, cl_uint, const cl_device_id*, const char*, void*, void*) = nullptr;
    cl_int (FILM_CL_CALL *GetProgramBuildInfo)(cl_program, cl_device_id, cl_uint, size_t, void*, size_t*) = nullptr;
    cl_kernel (FILM_CL_CALL *CreateKernel)(cl_program, const char*, cl_int*) = nullptr;
    cl_int (FILM_CL_CALL *SetKernelArg)(cl_kernel, cl_uint, size_t, const void*) = nullptr;
    cl_int (FILM_CL_CALL *EnqueueNDRangeKernel)(cl_command_queue, cl_kernel, cl_uint, const size_t*, const size_t*, const size_t*, cl_uint, const cl_event*, cl_event*) = nullptr;
    cl_mem (FILM_CL_CALL *CreateBuffer)(cl_context, cl_ulong, size_t, void*, cl_int*) = nullptr;
    cl_int (FILM_CL_CALL *EnqueueWriteBuffer)(cl_command_queue, cl_mem, cl_uint, size_t, size_t, const void*, cl_uint, const cl_event*, cl_event*) = nullptr;
    cl_int (FILM_CL_CALL *EnqueueReadBuffer)(cl_command_queue, cl_mem, cl_uint, size_t, size_t, void*, cl_uint, const cl_event*, cl_event*) = nullptr;
    cl_int (FILM_CL_CALL *ReleaseMemObject)(cl_mem) = nullptr;
    cl_int (FILM_CL_CALL *ReleaseKernel)(cl_kernel) = nullptr;
    cl_int (FILM_CL_CALL *ReleaseProgram)(cl_program) = nullptr;
    cl_int (FILM_CL_CALL *ReleaseCommandQueue)(cl_command_queue) = nullptr;
    cl_int (FILM_CL_CALL *ReleaseContext)(cl_context) = nullptr;
    cl_int (FILM_CL_CALL *Finish)(cl_command_queue) = nullptr;
    cl_int (FILM_CL_CALL *GetCommandQueueInfo)(cl_command_queue, cl_uint, size_t, void*, size_t*) = nullptr;
};

inline void* openLibrary(std::string& log) {
#if defined(_WIN32)
    void* h = (void*)LoadLibraryA("OpenCL.dll");
#elif defined(__APPLE__)
    void* h = dlopen("/System/Library/Frameworks/OpenCL.framework/OpenCL", RTLD_NOW | RTLD_LOCAL);
#else
    void* h = dlopen("libOpenCL.so.1", RTLD_NOW | RTLD_LOCAL);
    if (!h) h = dlopen("libOpenCL.so", RTLD_NOW | RTLD_LOCAL);
#endif
    if (!h) log += "OpenCL library not found.\n";
    return h;
}

inline void* symbol(void* lib, const char* name) {
#if defined(_WIN32)
    return (void*)GetProcAddress((HMODULE)lib, name);
#else
    return dlsym(lib, name);
#endif
}

template <class T> inline bool load(void* lib, const char* name, T& fn) {
    fn = reinterpret_cast<T>(symbol(lib, name));
    return fn != nullptr;
}

}}} // namespace film::gpu::cl

namespace film { namespace gpu {

class OpenClDevice : public Device {
public:
    static std::unique_ptr<OpenClDevice> create(const char* source, std::string& log) {
        std::unique_ptr<OpenClDevice> d(new OpenClDevice());
        return d->init(source, log) ? std::move(d) : nullptr;
    }
    // the host application's OpenCL command queue (zero-copy: its buffers are cl_mem handles of the same context)
    static std::unique_ptr<OpenClDevice> createFromQueue(void* queue, const char* source, std::string& log) {
        std::unique_ptr<OpenClDevice> d(new OpenClDevice());
        d->owns_ = false;
        return d->initFromQueue(queue, source, log) ? std::move(d) : nullptr;
    }
    bool sync() override { return queue_ && api_.Finish(queue_) == cl::CL_SUCCESS_; }
    void setQueue(void* q) override { if (!owns_ && q) queue_ = (cl::cl_command_queue)q; }
    void* context() const { return (void*)ctx_; }
    ~OpenClDevice() override {
        for (std::map<std::string, cl::cl_kernel>::iterator it = kernels_.begin(); it != kernels_.end(); ++it)
            if (it->second) api_.ReleaseKernel(it->second);
        if (prog_) api_.ReleaseProgram(prog_);
        if (owns_ && queue_) api_.ReleaseCommandQueue(queue_);
        if (owns_ && ctx_) api_.ReleaseContext(ctx_);
        // the library handle is intentionally kept loaded
    }
    const char* name() const override { return name_.c_str(); }

    Buf alloc(size_t bytes) override {
        Buf b; b.bytes = bytes;
        cl::cl_int err = 0;
        cl::cl_mem m = api_.CreateBuffer(ctx_, cl::CL_MEM_READ_WRITE_, bytes, nullptr, &err);
        b.h = (err == cl::CL_SUCCESS_) ? (void*)m : nullptr;
        return b;
    }
    void release(Buf& b) override {
        if (b.h) api_.ReleaseMemObject((cl::cl_mem)b.h);
        b.h = nullptr;
    }
    bool write(const Buf& b, const void* src, size_t bytes) override {
        return b.h && api_.EnqueueWriteBuffer(queue_, (cl::cl_mem)b.h, 1, 0, bytes, src, 0, nullptr, nullptr) == cl::CL_SUCCESS_;
    }
    bool read(const Buf& b, void* dst, size_t bytes) override {
        return b.h && api_.EnqueueReadBuffer(queue_, (cl::cl_mem)b.h, 1, 0, bytes, dst, 0, nullptr, nullptr) == cl::CL_SUCCESS_;
    }
    bool launch(const char* kernel, size_t globalSize, const std::vector<Arg>& args) override {
        std::map<std::string, cl::cl_kernel>::iterator it = kernels_.find(kernel);
        if (it == kernels_.end() || !it->second || globalSize == 0) return false;
        cl::cl_kernel k = it->second;
        for (size_t i = 0; i < args.size(); ++i) {
            const Arg& a = args[i];
            cl::cl_int e;
            if (a.kind == Arg::MEM) {
                if (!a.mem.h) return false;
                cl::cl_mem m = (cl::cl_mem)a.mem.h;
                e = api_.SetKernelArg(k, (cl::cl_uint)i, sizeof(m), &m);
            } else if (a.kind == Arg::INT) e = api_.SetKernelArg(k, (cl::cl_uint)i, sizeof(int), &a.i);
            else if (a.kind == Arg::UINT) e = api_.SetKernelArg(k, (cl::cl_uint)i, sizeof(unsigned), &a.u);
            else e = api_.SetKernelArg(k, (cl::cl_uint)i, sizeof(float), &a.f);
            if (e != cl::CL_SUCCESS_) return false;
        }
        return api_.EnqueueNDRangeKernel(queue_, k, 1, nullptr, &globalSize, nullptr, 0, nullptr, nullptr) == cl::CL_SUCCESS_;
    }

private:
    OpenClDevice() {}
    bool loadApi(std::string& log) {
        void* lib = cl::openLibrary(log);
        if (!lib) return false;
        bool ok = true;
        ok &= cl::load(lib, "clGetPlatformIDs", api_.GetPlatformIDs);
        ok &= cl::load(lib, "clGetDeviceIDs", api_.GetDeviceIDs);
        ok &= cl::load(lib, "clGetDeviceInfo", api_.GetDeviceInfo);
        ok &= cl::load(lib, "clCreateContext", api_.CreateContext);
        ok &= cl::load(lib, "clCreateCommandQueue", api_.CreateCommandQueue);
        ok &= cl::load(lib, "clCreateProgramWithSource", api_.CreateProgramWithSource);
        ok &= cl::load(lib, "clBuildProgram", api_.BuildProgram);
        ok &= cl::load(lib, "clGetProgramBuildInfo", api_.GetProgramBuildInfo);
        ok &= cl::load(lib, "clCreateKernel", api_.CreateKernel);
        ok &= cl::load(lib, "clSetKernelArg", api_.SetKernelArg);
        ok &= cl::load(lib, "clEnqueueNDRangeKernel", api_.EnqueueNDRangeKernel);
        ok &= cl::load(lib, "clCreateBuffer", api_.CreateBuffer);
        ok &= cl::load(lib, "clEnqueueWriteBuffer", api_.EnqueueWriteBuffer);
        ok &= cl::load(lib, "clEnqueueReadBuffer", api_.EnqueueReadBuffer);
        ok &= cl::load(lib, "clReleaseMemObject", api_.ReleaseMemObject);
        ok &= cl::load(lib, "clReleaseKernel", api_.ReleaseKernel);
        ok &= cl::load(lib, "clReleaseProgram", api_.ReleaseProgram);
        ok &= cl::load(lib, "clReleaseCommandQueue", api_.ReleaseCommandQueue);
        ok &= cl::load(lib, "clReleaseContext", api_.ReleaseContext);
        ok &= cl::load(lib, "clFinish", api_.Finish);
        ok &= cl::load(lib, "clGetCommandQueueInfo", api_.GetCommandQueueInfo);
        if (!ok) { log += "OpenCL entry points missing.\n"; return false; }
        return true;
    }

    bool init(const char* source, std::string& log) {
        if (!loadApi(log)) return false;

        cl::cl_uint np = 0;
        if (api_.GetPlatformIDs(0, nullptr, &np) != cl::CL_SUCCESS_ || np == 0) { log += "No OpenCL platform.\n"; return false; }
        std::vector<cl::cl_platform_id> plats(np);
        api_.GetPlatformIDs(np, plats.data(), nullptr);

        cl::cl_platform_id bestP = nullptr; cl::cl_device_id bestD = nullptr; cl::cl_ulong bestMem = 0;
        for (size_t p = 0; p < plats.size(); ++p) {
            cl::cl_uint nd = 0;
            if (api_.GetDeviceIDs(plats[p], cl::CL_DEVICE_TYPE_GPU_, 0, nullptr, &nd) != cl::CL_SUCCESS_ || nd == 0) continue;
            std::vector<cl::cl_device_id> devs(nd);
            api_.GetDeviceIDs(plats[p], cl::CL_DEVICE_TYPE_GPU_, nd, devs.data(), nullptr);
            for (size_t d = 0; d < devs.size(); ++d) {
                cl::cl_ulong mem = 0;
                api_.GetDeviceInfo(devs[d], cl::CL_DEVICE_GLOBAL_MEM_SIZE_, sizeof(mem), &mem, nullptr);
                if (!bestD || mem > bestMem) { bestD = devs[d]; bestP = plats[p]; bestMem = mem; }
            }
        }
        if (!bestD) { log += "No OpenCL GPU device.\n"; return false; }
        char nm[256] = {0};
        api_.GetDeviceInfo(bestD, cl::CL_DEVICE_NAME_, sizeof(nm) - 1, nm, nullptr);
        name_ = nm;
        log += "OpenCL GPU: " + name_ + " (" + std::to_string((unsigned long long)(bestMem >> 20)) + " MB)\n";

        const intptr_t props[3] = {cl::CL_CONTEXT_PLATFORM_, (intptr_t)bestP, 0};
        cl::cl_int err = 0;
        ctx_ = api_.CreateContext(props, 1, &bestD, nullptr, nullptr, &err);
        if (!ctx_ || err != cl::CL_SUCCESS_) { log += "clCreateContext failed.\n"; ctx_ = nullptr; return false; }
        queue_ = api_.CreateCommandQueue(ctx_, bestD, 0, &err);
        if (!queue_ || err != cl::CL_SUCCESS_) { log += "clCreateCommandQueue failed.\n"; queue_ = nullptr; return false; }

        return buildProgram(source, bestD, log);
    }

    bool initFromQueue(void* queue, const char* source, std::string& log) {
        if (!loadApi(log)) return false;
        queue_ = (cl::cl_command_queue)queue;
        cl::cl_device_id dev = nullptr;
        if (!queue_ || api_.GetCommandQueueInfo(queue_, 0x1090, sizeof(ctx_), &ctx_, nullptr) != cl::CL_SUCCESS_ ||
            api_.GetCommandQueueInfo(queue_, 0x1091, sizeof(dev), &dev, nullptr) != cl::CL_SUCCESS_ || !ctx_) { log += "clGetCommandQueueInfo failed.\n"; return false; }
        name_ = "OpenCL (host queue)";
        return buildProgram(source, dev, log);
    }

    bool buildProgram(const char* source, cl::cl_device_id bestD, std::string& log) {
        cl::cl_int err = 0;
        const char* srcs[1] = {source};
        const size_t lens[1] = {std::strlen(source)};
        prog_ = api_.CreateProgramWithSource(ctx_, 1, srcs, lens, &err);
        if (!prog_ || err != cl::CL_SUCCESS_) { log += "clCreateProgramWithSource failed.\n"; prog_ = nullptr; return false; }
        cl::cl_int be = api_.BuildProgram(prog_, 1, &bestD, "", nullptr, nullptr);
        size_t blen = 0;
        api_.GetProgramBuildInfo(prog_, bestD, cl::CL_PROGRAM_BUILD_LOG_, 0, nullptr, &blen);
        if (blen > 1) {
            std::vector<char> bl(blen + 1, 0);
            api_.GetProgramBuildInfo(prog_, bestD, cl::CL_PROGRAM_BUILD_LOG_, blen, bl.data(), nullptr);
            log += std::string("Build log:\n") + bl.data() + "\n";
        }
        if (be != cl::CL_SUCCESS_) { log += "OpenCL kernel build FAILED.\n"; return false; }
        for (size_t i = 0; i < kNumKernels; ++i) {
            cl::cl_kernel k = api_.CreateKernel(prog_, kKernelNames[i], &err);
            if (!k || err != cl::CL_SUCCESS_) { log += std::string("clCreateKernel failed: ") + kKernelNames[i] + "\n"; return false; }
            kernels_[kKernelNames[i]] = k;
        }
        return true;
    }

    bool owns_ = true;
    cl::Api api_;
    cl::cl_context ctx_ = nullptr;
    cl::cl_command_queue queue_ = nullptr;
    cl::cl_program prog_ = nullptr;
    std::map<std::string, cl::cl_kernel> kernels_;
    std::string name_;
};

}} // namespace film::gpu

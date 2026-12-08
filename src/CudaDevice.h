// CoGem Pro - CUDA backend. The NVIDIA driver (nvcuda / libcuda) and NVRTC are loaded at run time, so no CUDA
// toolkit is needed to build. Kernels are translated from the OpenCL C source and compiled to PTX by NVRTC; the driver
// JIT-compiles the PTX for the installed GPU. If anything is missing create*() returns nullptr (caller falls back).
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <mutex>
#include <string>
#include <vector>
#include "GpuDevice.h"
#include "gpu/KernelTranslate.h"

#if defined(_WIN32)
  #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
  #endif
  #ifndef NOMINMAX
  #define NOMINMAX
  #endif
  #include <windows.h>
#else
  #include <dlfcn.h>
#endif

namespace film { namespace gpu { namespace cu {

typedef int CUresult; typedef int CUdevice;
typedef struct CUctx_st* CUcontext; typedef struct CUmod_st* CUmodule; typedef struct CUfunc_st* CUfunction; typedef struct CUstream_st* CUstream;
typedef unsigned long long CUdeviceptr;
typedef int nvrtcResult; typedef struct _nvrtcProgram* nvrtcProgram;

struct Api {
    CUresult (*cuInit)(unsigned) = nullptr;
    CUresult (*cuDeviceGetCount)(int*) = nullptr;
    CUresult (*cuDeviceGet)(CUdevice*, int) = nullptr;
    CUresult (*cuDeviceGetName)(char*, int, CUdevice) = nullptr;
    CUresult (*cuDeviceGetAttribute)(int*, int, CUdevice) = nullptr;
    CUresult (*cuDeviceTotalMem)(size_t*, CUdevice) = nullptr;
    CUresult (*cuDevicePrimaryCtxRetain)(CUcontext*, CUdevice) = nullptr;
    CUresult (*cuCtxSetCurrent)(CUcontext) = nullptr;
    CUresult (*cuCtxGetCurrent)(CUcontext*) = nullptr;
    CUresult (*cuCtxGetDevice)(CUdevice*) = nullptr;
    CUresult (*cuModuleLoadData)(CUmodule*, const void*) = nullptr;
    CUresult (*cuModuleGetFunction)(CUfunction*, CUmodule, const char*) = nullptr;
    CUresult (*cuMemAlloc)(CUdeviceptr*, size_t) = nullptr;
    CUresult (*cuMemFree)(CUdeviceptr) = nullptr;
    CUresult (*cuMemcpyHtoD)(CUdeviceptr, const void*, size_t) = nullptr;
    CUresult (*cuMemcpyDtoH)(void*, CUdeviceptr, size_t) = nullptr;
    CUresult (*cuLaunchKernel)(CUfunction, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, unsigned, CUstream, void**, void**) = nullptr;
    CUresult (*cuStreamSynchronize)(CUstream) = nullptr;
    CUresult (*cuCtxSynchronize)() = nullptr;
    CUresult (*cuMemcpyHtoDAsync)(CUdeviceptr, const void*, size_t, CUstream) = nullptr;   // optional (fallback: sync + cuMemcpyHtoD)
    CUresult (*cuModuleUnload)(CUmodule) = nullptr;                                         // optional: cleanup only
    CUresult (*cuDevicePrimaryCtxRelease)(CUdevice) = nullptr;                              // optional: cleanup only

    nvrtcResult (*nvrtcCreateProgram)(nvrtcProgram*, const char*, const char*, int, const char* const*, const char* const*) = nullptr;
    nvrtcResult (*nvrtcCompileProgram)(nvrtcProgram, int, const char* const*) = nullptr;
    nvrtcResult (*nvrtcGetPTXSize)(nvrtcProgram, size_t*) = nullptr;
    nvrtcResult (*nvrtcGetPTX)(nvrtcProgram, char*) = nullptr;
    nvrtcResult (*nvrtcGetProgramLogSize)(nvrtcProgram, size_t*) = nullptr;
    nvrtcResult (*nvrtcGetProgramLog)(nvrtcProgram, char*) = nullptr;
    nvrtcResult (*nvrtcDestroyProgram)(nvrtcProgram*) = nullptr;
    nvrtcResult (*nvrtcGetNumSupportedArchs)(int*) = nullptr;   // optional (NVRTC 11.2+)
    nvrtcResult (*nvrtcGetSupportedArchs)(int*) = nullptr;      // optional (NVRTC 11.2+)
    bool nvrtc = false;              // false: the driver works but kernels cannot be compiled (buffer access only)
    std::string nvrtcWhy;
};

inline void* openLib(const char* name) {
#if defined(_WIN32)
    return (void*)LoadLibraryExA(name, nullptr, std::strchr(name, '\\') || std::strchr(name, '/') ? 0x8 /*LOAD_WITH_ALTERED_SEARCH_PATH*/ : 0);
#else
    return dlopen(name, RTLD_LAZY | RTLD_LOCAL);
#endif
}
inline void* sym(void* lib, const char* name) {
#if defined(_WIN32)
    return (void*)GetProcAddress((HMODULE)lib, name);
#else
    return dlsym(lib, name);
#endif
}

inline const Api* loadApi(std::string& log) {
    // Resolve renders on several threads at once: loading is done exactly once under a lock (before, a second thread could
    // see the half-finished state and get "no CUDA" with an empty reason, or read function pointers while they were written)
    static std::mutex m;
    static Api api; static int state = 0; static std::string why;
    std::lock_guard<std::mutex> lock(m);
    if (state == 0) {
        state = -1;
#if defined(_WIN32)
        void* drv = openLib("nvcuda.dll");
#else
        void* drv = openLib("libcuda.so.1");
        if (!drv) drv = openLib("libcuda.so");
#endif
        if (!drv) { why = "No NVIDIA CUDA driver found.\n"; }
        else {
#define FILM_CU(field, name) api.field = (decltype(api.field))sym(drv, name)
            FILM_CU(cuInit, "cuInit"); FILM_CU(cuDeviceGetCount, "cuDeviceGetCount"); FILM_CU(cuDeviceGet, "cuDeviceGet");
            FILM_CU(cuDeviceGetName, "cuDeviceGetName"); FILM_CU(cuDeviceGetAttribute, "cuDeviceGetAttribute");
            FILM_CU(cuDeviceTotalMem, "cuDeviceTotalMem_v2"); FILM_CU(cuDevicePrimaryCtxRetain, "cuDevicePrimaryCtxRetain");
            FILM_CU(cuCtxSetCurrent, "cuCtxSetCurrent"); FILM_CU(cuCtxGetCurrent, "cuCtxGetCurrent"); FILM_CU(cuCtxGetDevice, "cuCtxGetDevice");
            FILM_CU(cuModuleLoadData, "cuModuleLoadData"); FILM_CU(cuModuleGetFunction, "cuModuleGetFunction");
            FILM_CU(cuMemAlloc, "cuMemAlloc_v2"); FILM_CU(cuMemFree, "cuMemFree_v2");
            FILM_CU(cuMemcpyHtoD, "cuMemcpyHtoD_v2"); FILM_CU(cuMemcpyDtoH, "cuMemcpyDtoH_v2");
            FILM_CU(cuLaunchKernel, "cuLaunchKernel"); FILM_CU(cuStreamSynchronize, "cuStreamSynchronize"); FILM_CU(cuCtxSynchronize, "cuCtxSynchronize");
            FILM_CU(cuMemcpyHtoDAsync, "cuMemcpyHtoDAsync_v2"); FILM_CU(cuModuleUnload, "cuModuleUnload");
            FILM_CU(cuDevicePrimaryCtxRelease, "cuDevicePrimaryCtxRelease_v2");
            if (!api.cuDevicePrimaryCtxRelease) FILM_CU(cuDevicePrimaryCtxRelease, "cuDevicePrimaryCtxRelease");
            const bool drvOk = api.cuInit && api.cuDeviceGetCount && api.cuDeviceGet && api.cuDeviceGetAttribute && api.cuDevicePrimaryCtxRetain &&
                               api.cuCtxSetCurrent && api.cuCtxGetCurrent && api.cuCtxGetDevice && api.cuModuleLoadData && api.cuModuleGetFunction &&
                               api.cuMemAlloc && api.cuMemFree && api.cuMemcpyHtoD && api.cuMemcpyDtoH && api.cuLaunchKernel && api.cuStreamSynchronize;
            if (!drvOk) { why = "CUDA driver is missing required entry points.\n"; }
            else {
                // NVRTC is not part of the display driver: look for it in the usual places
                std::vector<std::string> names;
#if defined(_WIN32)
                static const char* const v[] = {"nvrtc64_130_0.dll", "nvrtc64_120_0.dll", "nvrtc64_112_0.dll", "nvrtc64_111_0.dll", "nvrtc64_110_0.dll", "nvrtc64_102_0.dll", "nvrtc64_101_0.dll"};
                std::vector<std::string> dirs;
                const char* cp = std::getenv("CUDA_PATH");
                if (cp) { dirs.push_back(std::string(cp) + "\\bin"); dirs.push_back(std::string(cp) + "\\bin\\x64"); }
                dirs.push_back("");
                for (size_t d = 0; d < dirs.size(); ++d)
                    for (size_t i = 0; i < sizeof(v) / sizeof(v[0]); ++i) names.push_back(dirs[d].empty() ? std::string(v[i]) : dirs[d] + "\\" + v[i]);
#else
                static const char* const v[] = {"libnvrtc.so.13", "libnvrtc.so.12", "libnvrtc.so.11.2", "libnvrtc.so.11.1", "libnvrtc.so.11.0", "libnvrtc.so"};
                const char* cp = std::getenv("CUDA_PATH");
                if (cp) for (size_t i = 0; i < sizeof(v) / sizeof(v[0]); ++i) names.push_back(std::string(cp) + "/lib64/" + v[i]);
                for (size_t i = 0; i < sizeof(v) / sizeof(v[0]); ++i) names.push_back(v[i]);
                for (size_t i = 0; i < sizeof(v) / sizeof(v[0]); ++i) names.push_back(std::string("/usr/local/cuda/lib64/") + v[i]);
#endif
                void* rt = nullptr;
                for (size_t i = 0; i < names.size() && !rt; ++i) rt = openLib(names[i].c_str());
                state = 1;                 // the driver alone is enough to reach the host's CUDA frames
                if (!rt) { api.nvrtcWhy = "NVRTC (CUDA runtime compiler, part of the CUDA Toolkit) not found.\n"; }
                else {
#define FILM_NV(name) api.name = (decltype(api.name))sym(rt, #name)
                    FILM_NV(nvrtcCreateProgram); FILM_NV(nvrtcCompileProgram); FILM_NV(nvrtcGetPTXSize); FILM_NV(nvrtcGetPTX);
                    FILM_NV(nvrtcGetProgramLogSize); FILM_NV(nvrtcGetProgramLog); FILM_NV(nvrtcDestroyProgram);
                    FILM_NV(nvrtcGetNumSupportedArchs); FILM_NV(nvrtcGetSupportedArchs);
                    api.nvrtc = api.nvrtcCreateProgram && api.nvrtcCompileProgram && api.nvrtcGetPTXSize && api.nvrtcGetPTX &&
                                api.nvrtcGetProgramLogSize && api.nvrtcGetProgramLog && api.nvrtcDestroyProgram;
                    if (!api.nvrtc) api.nvrtcWhy = "NVRTC is missing required entry points.\n";
                }
            }
        }
    }
    if (state != 1) { log += why; return nullptr; }
    return &api;
}

}}} // namespace film::gpu::cu

namespace film { namespace gpu {

class CudaDevice : public Device {
public:
    // own context on the best GPU (data is copied to / from the CPU)
    static std::unique_ptr<Device> createOwn(const char* clSource, std::string& log) { return make(clSource, false, log); }
    // the host application's (DaVinci Resolve's) current CUDA context; the host stream is supplied per render via setQueue()
    static std::unique_ptr<Device> createHost(const char* clSource, std::string& log) { return make(clSource, true, log); }

    // the CUDA context that is current on the calling thread (nullptr if none / no driver)
    static void* currentContext() {
        std::string l; const cu::Api* a = cu::loadApi(l);
        cu::CUcontext c = nullptr;
        if (a && a->cuInit(0) == 0) a->cuCtxGetCurrent(&c);
        return (void*)c;
    }

    // Unloads the module and drops the primary-context reference taken by createOwn (the host's context is never released).
    // Errors are ignored: at process exit the driver may already be shut down and then simply returns an error code.
    ~CudaDevice() override {
        if (!api_) return;
        cu::CUcontext prev = nullptr;
        if (hostMode_ && ctx_) { api_->cuCtxGetCurrent(&prev); api_->cuCtxSetCurrent(ctx_); }   // the module belongs to ctx_
        else bind();
        if (mod_ && api_->cuModuleUnload) api_->cuModuleUnload(mod_);
        mod_ = nullptr;
        if (hostMode_) { if (ctx_) api_->cuCtxSetCurrent(prev); }
        else if (ctx_ && api_->cuDevicePrimaryCtxRelease) { api_->cuCtxSetCurrent(nullptr); api_->cuDevicePrimaryCtxRelease(dev_); }
        ctx_ = nullptr;
    }

    const char* name() const override { return name_.c_str(); }
    void* context() const { return (void*)ctx_; }

    Buf alloc(size_t bytes) override {
        Buf b; bind();
        cu::CUdeviceptr p = 0;
        if (api_->cuMemAlloc(&p, bytes) == 0) { b.h = (void*)(uintptr_t)p; b.bytes = bytes; }
        return b;
    }
    void release(Buf& b) override { if (b.h) { bind(); api_->cuMemFree((cu::CUdeviceptr)(uintptr_t)b.h); } b = Buf(); }
    // Buffers are rewritten during a frame (parameter block, dust particles) while kernels may still be queued on the host's
    // stream. cuMemcpyHtoD runs on the legacy default stream, which is not ordered against a non-blocking host stream, and for
    // pageable memory it can return before the copy reaches the GPU. So: wait for the stream, copy on that same stream, wait again
    // (the CPU source may be freed right after this returns). Same rule as the Metal backend's write().
    bool write(const Buf& b, const void* s, size_t n) override {
        if (!b.h) return false;
        bind();
        if (!sync()) return false;
        const cu::CUdeviceptr p = (cu::CUdeviceptr)(uintptr_t)b.h;
        if (api_->cuMemcpyHtoDAsync) return api_->cuMemcpyHtoDAsync(p, s, n, (cu::CUstream)stream_) == 0 && sync();
        return api_->cuMemcpyHtoD(p, s, n) == 0 && sync();
    }
    bool read(const Buf& b, void* d, size_t n) override {
        bind();
        if (!sync()) return false;
        return b.h && api_->cuMemcpyDtoH(d, (cu::CUdeviceptr)(uintptr_t)b.h, n) == 0;
    }
    bool sync() override { bind(); return (stream_ ? api_->cuStreamSynchronize((cu::CUstream)stream_) : api_->cuCtxSynchronize()) == 0; }
    void setQueue(void* stream) override { stream_ = stream; }

    bool canCompute() const override { return !fn_.empty(); }

    bool launch(const char* kernel, size_t n, const std::vector<Arg>& args) override {
        std::map<std::string, cu::CUfunction>::iterator it = fn_.find(kernel);
        if (it == fn_.end() || n == 0) return false;
        bind();
        std::vector<cu::CUdeviceptr> ptrs(args.size());
        std::vector<int> ints(args.size()); std::vector<unsigned> uints(args.size()); std::vector<float> floats(args.size());
        std::vector<void*> params(args.size() + 1);
        for (size_t i = 0; i < args.size(); ++i) {
            const Arg& a = args[i];
            if (a.kind == Arg::MEM) { if (!a.mem.h) return false; ptrs[i] = (cu::CUdeviceptr)(uintptr_t)a.mem.h; params[i] = &ptrs[i]; }
            else if (a.kind == Arg::INT) { ints[i] = a.i; params[i] = &ints[i]; }
            else if (a.kind == Arg::UINT) { uints[i] = a.u; params[i] = &uints[i]; }
            else { floats[i] = a.f; params[i] = &floats[i]; }
        }
        unsigned count = (unsigned)n;
        params[args.size()] = &count;                                    // film_n: work-item count (guard in every kernel)
        const unsigned block = 256, grid = (unsigned)((n + block - 1) / block);
        return api_->cuLaunchKernel(it->second, grid, 1, 1, block, 1, 1, 0, (cu::CUstream)stream_, params.data(), nullptr) == 0;
    }

private:
    CudaDevice() {}

    // Architectures to compile for, best first. NVRTC can only target architectures it knows: an NVRTC older than the GPU
    // (e.g. NVRTC 12.0-12.7 with an RTX 50-series card, compute_120, which needs 12.8+; all 12.x share one DLL name) fails for the
    // device's own architecture. PTX for an older architecture is JIT-compiled forward by the driver, so the newest architecture
    // NVRTC supports that is not above the device's is used, then older ones.
    std::vector<int> archCandidates(int devArch) const {
        std::vector<int> c;
        int n = 0;
        if (api_->nvrtcGetNumSupportedArchs && api_->nvrtcGetSupportedArchs && api_->nvrtcGetNumSupportedArchs(&n) == 0 && n > 0) {
            std::vector<int> a((size_t)n);
            if (api_->nvrtcGetSupportedArchs(a.data()) == 0)
                for (int i = 0; i < n; ++i) if (a[(size_t)i] <= devArch) c.push_back(a[(size_t)i]);
        }
        if (c.empty()) {                                   // NVRTC older than 11.2: no list, try the device's own architecture, then older ones
            static const int known[] = {120, 100, 90, 89, 87, 86, 80, 75, 72, 70, 61, 60, 53, 52};
            c.push_back(devArch);
            for (size_t i = 0; i < sizeof(known) / sizeof(known[0]); ++i) if (known[i] < devArch) c.push_back(known[i]);
        }
        std::sort(c.begin(), c.end(), [](int x, int y) { return x > y; });
        c.erase(std::unique(c.begin(), c.end()), c.end());
        if (c.size() > 4) c.resize(4);                     // each failed attempt costs a compile
        return c;
    }

    bool buildKernels(const char* clSource, int devArch, std::string& log) {
        const std::string src = translateKernels(clSource, DIALECT_CUDA);
        const std::vector<int> archs = archCandidates(devArch);
        std::string ptx;
        for (size_t k = 0; k < archs.size() && ptx.empty(); ++k) {
            cu::nvrtcProgram prog = nullptr;
            if (api_->nvrtcCreateProgram(&prog, src.c_str(), "film_kernels.cu", 0, nullptr, nullptr) != 0) { log += "nvrtcCreateProgram failed.\n"; return false; }
            const std::string arch = "--gpu-architecture=compute_" + std::to_string(archs[k]);
            const char* opts[] = {arch.c_str(), "--std=c++14"};
            const int cr = api_->nvrtcCompileProgram(prog, 2, opts);
            if (cr == 0) {
                size_t ps = 0; api_->nvrtcGetPTXSize(prog, &ps);
                ptx.assign(ps, '\0'); api_->nvrtcGetPTX(prog, &ptx[0]);
                if (archs[k] != devArch) log += "NVRTC cannot target compute_" + std::to_string(devArch) + "; using compute_" + std::to_string(archs[k]) + " (driver JIT).\n";
            } else {
                size_t ls = 0; api_->nvrtcGetProgramLogSize(prog, &ls);
                std::string plog(ls ? ls : 1, '\0'); if (ls) api_->nvrtcGetProgramLog(prog, &plog[0]);
                log += "NVRTC compile for compute_" + std::to_string(archs[k]) + " failed" + (plog.size() > 1 ? ":\n" + plog : std::string(".")) + "\n";
            }
            api_->nvrtcDestroyProgram(&prog);
        }
        if (ptx.empty()) return false;
        return loadModule(ptx.c_str(), log);
    }

    bool loadModule(const char* ptx, std::string& log) {
        cu::CUcontext prev = nullptr;
        if (hostMode_) { api_->cuCtxGetCurrent(&prev); api_->cuCtxSetCurrent(ctx_); } else bind();   // the module belongs to ctx_
        bool ok = api_->cuModuleLoadData(&mod_, ptx) == 0;
        if (!ok) { mod_ = nullptr; log += "cuModuleLoadData failed (PTX JIT).\n"; }
        for (size_t i = 0; ok && i < kNumKernels; ++i) {
            cu::CUfunction f = nullptr;
            if (api_->cuModuleGetFunction(&f, mod_, kKernelNames[i]) != 0 || !f) { log += std::string("Missing CUDA kernel: ") + kKernelNames[i] + "\n"; ok = false; break; }
            fn_[kKernelNames[i]] = f;
        }
        if (!ok) {
            fn_.clear();
            if (mod_ && api_->cuModuleUnload) api_->cuModuleUnload(mod_);
            mod_ = nullptr;
        }
        if (hostMode_) api_->cuCtxSetCurrent(prev);
        return ok;
    }

    void bind() { if (!hostMode_ && api_) api_->cuCtxSetCurrent(ctx_); }

    static std::unique_ptr<Device> make(const char* clSource, bool host, std::string& log) {
        const cu::Api* api = cu::loadApi(log);
        if (!api) return nullptr;
        const char* ptx = cudaPtxRef();
        if (!host && !api->nvrtc && !ptx) { log += api->nvrtcWhy + "CUDA path unavailable (OpenCL is used instead).\n"; return nullptr; }
        std::unique_ptr<CudaDevice> d(new CudaDevice());
        d->api_ = api; d->hostMode_ = host;
        if (api->cuInit(0) != 0) { log += "cuInit failed.\n"; return nullptr; }
        cu::CUdevice& dev = d->dev_;
        if (host) {
            api->cuCtxGetCurrent(&d->ctx_);
            if (!d->ctx_) { log += "No current CUDA context on this thread.\n"; return nullptr; }
            if (api->cuCtxGetDevice(&dev) != 0) { log += "cuCtxGetDevice failed.\n"; return nullptr; }
        } else {
            int count = 0;
            if (api->cuDeviceGetCount(&count) != 0 || count <= 0) { log += "No CUDA device.\n"; return nullptr; }
            size_t best = 0; dev = 0;
            for (int i = 0; i < count && api->cuDeviceTotalMem; ++i) {
                cu::CUdevice di; size_t mem = 0;
                if (api->cuDeviceGet(&di, i) == 0 && api->cuDeviceTotalMem(&mem, di) == 0 && mem > best) { best = mem; dev = di; }
            }
            if (api->cuDevicePrimaryCtxRetain(&d->ctx_, dev) != 0 || !d->ctx_) { log += "cuDevicePrimaryCtxRetain failed.\n"; return nullptr; }
            api->cuCtxSetCurrent(d->ctx_);
        }
        char nm[128] = {0};
        if (api->cuDeviceGetName) api->cuDeviceGetName(nm, 127, dev);
        d->name_ = std::string("CUDA: ") + nm + (host ? " (host context)" : "");
        int maj = 0, min = 0;
        api->cuDeviceGetAttribute(&maj, 75, dev); api->cuDeviceGetAttribute(&min, 76, dev);
        if (maj <= 0) { maj = 5; min = 0; }

        // 1) the PTX precompiled at build time: needs only the display driver, which JIT-compiles it for this GPU
        // 2) otherwise compile at run time with NVRTC (CUDA Toolkit)
        // 3) otherwise, with the host's frames, a buffer-only device moves them to and from the CPU engine
        bool built = false;
        if (ptx) {
            built = d->loadModule(ptx, log);
            log += built ? "Using the precompiled CUDA kernels (PTX, JIT-compiled by the driver).\n"
                         : "The precompiled CUDA kernels could not be loaded (display driver older than the build's CUDA Toolkit?).\n";
        }
        if (!built && api->nvrtc) built = d->buildKernels(clSource, maj * 10 + min, log);
        else if (!built) log += api->nvrtcWhy;
        if (!built) {
            if (!host) return nullptr;
            log += "Kernels unavailable; the host's CUDA frames are processed by the CPU engine.\n";
            d->fn_.clear();
        }
        return std::unique_ptr<Device>(d.release());
    }

    const cu::Api* api_ = nullptr;
    cu::CUcontext ctx_ = nullptr;
    cu::CUmodule mod_ = nullptr;
    cu::CUdevice dev_ = 0;
    std::map<std::string, cu::CUfunction> fn_;
    std::string name_;
    void* stream_ = nullptr;
    bool hostMode_ = false;
};

}} // namespace film::gpu

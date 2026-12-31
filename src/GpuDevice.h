// CoGem Pro - minimal compute-device abstraction (OpenCL implementation + CPU emulation for tests)
#pragma once
#include <vector>
#include <cstddef>

namespace film { namespace gpu {

struct Buf { void* h = nullptr; size_t bytes = 0; };

struct Arg {
    enum Kind { MEM, INT, UINT, FLOAT } kind;
    Buf mem; int i; unsigned u; float f;
    Arg(const Buf& b) : kind(MEM), mem(b), i(0), u(0), f(0) {}
    Arg(int v) : kind(INT), mem(), i(v), u(0), f(0) {}
    Arg(unsigned v) : kind(UINT), mem(), i(0), u(v), f(0) {}
    Arg(float v) : kind(FLOAT), mem(), i(0), u(0), f(v) {}
};

class Device {
public:
    virtual ~Device() {}
    virtual const char* name() const = 0;
    virtual Buf alloc(size_t bytes) = 0;                         // h == nullptr on failure
    virtual void release(Buf& b) = 0;
    virtual bool write(const Buf& b, const void* src, size_t bytes) = 0;
    virtual bool read(const Buf& b, void* dst, size_t bytes) = 0; // blocking, waits for queued kernels
    virtual bool launch(const char* kernel, size_t globalSize, const std::vector<Arg>& args) = 0;
    virtual bool sync() { return true; }            // wait until everything queued so far has finished
    virtual void setQueue(void*) {}                 // host-provided stream / command queue for the next calls (zero-copy mode)
    virtual bool canCompute() const { return true; } // false: buffer access only (kernels could not be compiled)
};

// The kernels precompiled to PTX by NVRTC at build time (CUDA only; nullptr when the build had no NVRTC). Set once by the plug-in.
inline const char*& cudaPtxRef() { static const char* p = nullptr; return p; }
inline void setCudaPtx(const char* ptx) { cudaPtxRef() = (ptx && *ptx) ? ptx : nullptr; }

static const char* const kKernelNames[] = {
    "k_decode", "k_weave", "k_boxH", "k_boxV", "k_down", "k_up", "k_copy", "k_fill", "k_mix", "k_logluma", "k_acut_apply",
    "k_hal_src", "k_halbase_src", "k_hal_apply", "k_aura_apply", "k_negcolor", "k_phys_expose", "k_phys_develop", "k_phys_adj", "k_phys_log", "k_phys_curves", "k_phys_finish", "k_noise", "k_scale",
    "k_grain_apply", "k_dust", "k_lab", "k_output", "k_camc_down", "k_camc_smear", "k_camc_video", "k_camc_noise", "k_camc_detail",
    "k_camc_tape", "k_camc_dct", "k_camc_broken", "k_camc_out", "k_firH", "k_firV", "k_grain_density"};
static const size_t kNumKernels = sizeof(kKernelNames) / sizeof(kKernelNames[0]);

}} // namespace film::gpu

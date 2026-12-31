// Runs the OpenCL C kernel source (src/gpu/film_kernels.cl) as plain C++ on the CPU, one "work-item" at a time,
// behind the same Device interface the OpenCL backend implements. Used to verify the kernels and the host
// orchestration against the CPU engine without needing a GPU.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

// ---- OpenCL C -> C++ shim
#define __kernel
#define __global
#define __constant const
typedef uint32_t uint;
static size_t g_gid = 0;
static size_t get_global_id(int) { return g_gid; }
using std::log2; using std::exp2; using std::exp; using std::pow; using std::tanh; using std::floor; using std::ceil;
using std::fabs; using std::fmax; using std::fmin; using std::sqrt; using std::log10;

#include "../src/gpu/film_idx.h"
#include "../src/gpu/film_kernels.cl"

#undef __kernel
#undef __global
#undef __constant

#include "../src/GpuDevice.h"

namespace emu {
using film::gpu::Arg; using film::gpu::Buf;

template <class T> struct Unpack;
template <> struct Unpack<const float*> { static const float* get(const Arg& a) { return (const float*)a.mem.h; } };
template <> struct Unpack<float*> { static float* get(const Arg& a) { return (float*)a.mem.h; } };
template <> struct Unpack<uint32_t> { static uint32_t get(const Arg& a) { if (a.kind != Arg::UINT) throw std::runtime_error("arg kind: expected uint"); return a.u; } };
template <> struct Unpack<int> { static int get(const Arg& a) { if (a.kind != Arg::INT) throw std::runtime_error("arg kind: expected int"); return a.i; } };
template <> struct Unpack<float> { static float get(const Arg& a) { if (a.kind != Arg::FLOAT) throw std::runtime_error("arg kind: expected float"); return a.f; } };

typedef std::function<void(size_t, const std::vector<Arg>&)> Runner;

template <class... A, size_t... I>
void call(void (*f)(A...), size_t n, const std::vector<Arg>& a, std::index_sequence<I...>) {
    for (size_t g = 0; g < n; ++g) { g_gid = g; f(Unpack<A>::get(a[I])...); }
}
template <class... A>
Runner wrap(void (*f)(A...)) {
    return [f](size_t n, const std::vector<Arg>& a) {
        if (a.size() != sizeof...(A)) throw std::runtime_error("wrong argument count");
        call(f, n, a, std::index_sequence_for<A...>{});
    };
}

class EmuDevice : public film::gpu::Device {
public:
    EmuDevice() {
        k_["k_decode"] = wrap(k_decode); k_["k_weave"] = wrap(k_weave); k_["k_boxH"] = wrap(k_boxH);
        k_["k_boxV"] = wrap(k_boxV); k_["k_firH"] = wrap(k_firH); k_["k_firV"] = wrap(k_firV); k_["k_copy"] = wrap(k_copy); k_["k_down"] = wrap(k_down); k_["k_up"] = wrap(k_up); k_["k_fill"] = wrap(k_fill);
        k_["k_mix"] = wrap(k_mix); k_["k_logluma"] = wrap(k_logluma); k_["k_acut_apply"] = wrap(k_acut_apply);
        k_["k_hal_src"] = wrap(k_hal_src); k_["k_halbase_src"] = wrap(k_halbase_src); k_["k_hal_apply"] = wrap(k_hal_apply); k_["k_aura_apply"] = wrap(k_aura_apply);
        k_["k_negcolor"] = wrap(k_negcolor); k_["k_phys_expose"] = wrap(k_phys_expose); k_["k_phys_develop"] = wrap(k_phys_develop); k_["k_phys_adj"] = wrap(k_phys_adj); k_["k_phys_log"] = wrap(k_phys_log); k_["k_phys_curves"] = wrap(k_phys_curves); k_["k_phys_finish"] = wrap(k_phys_finish); k_["k_noise"] = wrap(k_noise);
        k_["k_scale"] = wrap(k_scale); k_["k_grain_apply"] = wrap(k_grain_apply); k_["k_grain_density"] = wrap(k_grain_density); k_["k_dust"] = wrap(k_dust);
        k_["k_lab"] = wrap(k_lab); k_["k_output"] = wrap(k_output);
        k_["k_camc_down"] = wrap(k_camc_down); k_["k_camc_smear"] = wrap(k_camc_smear); k_["k_camc_video"] = wrap(k_camc_video); k_["k_camc_noise"] = wrap(k_camc_noise); k_["k_camc_detail"] = wrap(k_camc_detail); k_["k_camc_tape"] = wrap(k_camc_tape); k_["k_camc_dct"] = wrap(k_camc_dct); k_["k_camc_broken"] = wrap(k_camc_broken); k_["k_camc_out"] = wrap(k_camc_out);
    }
    ~EmuDevice() override { for (size_t i = 0; i < live_.size(); ++i) std::free(live_[i]); }
    const char* name() const override { return "CPU emulation"; }
    size_t kernelCount() const { return k_.size(); }
    bool hasKernel(const char* n) const { return k_.count(n) != 0; }
    size_t launches = 0;

    Buf alloc(size_t bytes) override {
        Buf b; b.bytes = bytes; b.h = std::calloc(1, bytes);
        if (b.h) live_.push_back(b.h);
        return b;
    }
    void release(Buf& b) override { b.h = nullptr; }   // freed with the device
    bool write(const Buf& b, const void* s, size_t n) override { if (!b.h || n > b.bytes) return false; std::memcpy(b.h, s, n); return true; }
    bool read(const Buf& b, void* d, size_t n) override { if (!b.h || n > b.bytes) return false; std::memcpy(d, b.h, n); return true; }
    bool launch(const char* kernel, size_t n, const std::vector<Arg>& args) override {
        std::map<std::string, Runner>::iterator it = k_.find(kernel);
        if (it == k_.end()) return false;
        for (size_t i = 0; i < args.size(); ++i) if (args[i].kind == Arg::MEM && !args[i].mem.h) return false;
        ++launches;
        it->second(n, args);
        return true;
    }
private:
    std::map<std::string, Runner> k_;
    std::vector<void*> live_;
};
} // namespace emu

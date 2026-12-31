// Checks the CUDA / Metal translations of the kernels: the translated source is compiled as C++ (with a thin shim for
// the dialect keywords) and driven through the real host code; results must match the CPU engine.
//   tests/run_dialect_tests.sh
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <cstdio>
#include <functional>
#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>
#include <type_traits>
#include <stdexcept>
#include "../src/GpuDevice.h"
#include "../src/FilmEngine.h"
#include "../src/GpuEngine.h"
using std::log2; using std::exp2; using std::exp; using std::pow; using std::tanh; using std::floor; using std::ceil;
using std::fabs; using std::fmax; using std::fmin; using std::sqrt; using std::log10;

#ifdef TEST_CUDA
#define __global__
#define __device__
#define __forceinline__ inline
struct Dim3 { unsigned x; };
static Dim3 blockIdx = {0}, blockDim = {1}, threadIdx = {0};
#include TRANSLATED
#undef static
#undef __kernel
#undef __global
#undef __constant
#else
#define device
#define constant const
#define thread
#define kernel
namespace metal {}
#include TRANSLATED
#undef device
#undef constant
#undef thread
#undef kernel
#endif

namespace emu {
using film::gpu::Arg; using film::gpu::Buf;
template <class T> struct Unpack;
template <> struct Unpack<const float*> { static const float* get(const Arg& a) { return (const float*)a.mem.h; } };
template <> struct Unpack<float*> { static float* get(const Arg& a) { return (float*)a.mem.h; } };
template <> struct Unpack<unsigned> { static unsigned get(const Arg& a) { return a.u; } };
template <> struct Unpack<int> { static int get(const Arg& a) { return a.i; } };
template <> struct Unpack<float> { static float get(const Arg& a) { return a.f; } };
template <class T> using U = Unpack<typename std::decay<T>::type>;
typedef std::function<void(size_t, const std::vector<Arg>&)> Runner;

#ifdef TEST_CUDA
template <class... A, size_t... I>
void call(void (*f)(A...), size_t n, const std::vector<Arg>& a, std::index_sequence<I...>) {
    typedef std::tuple<A...> T;
    for (size_t g = 0; g < n; ++g) { blockIdx.x = (unsigned)g; f(U<typename std::tuple_element<I, T>::type>::get(a[I])..., (unsigned)n); }
}
template <class... A> Runner wrap(void (*f)(A...)) {
    return [f](size_t n, const std::vector<Arg>& a) {
        if (a.size() + 1 != sizeof...(A)) throw std::runtime_error("wrong argument count");
        call(f, n, a, std::make_index_sequence<sizeof...(A) - 1>{});
    };
}
#else
template <class... A, size_t... I>
void call(void (*f)(A...), size_t n, const std::vector<Arg>& a, std::index_sequence<I...>) {
    typedef std::tuple<A...> T;
    for (size_t g = 0; g < n; ++g) { const unsigned nn = (unsigned)n; f(U<typename std::tuple_element<I, T>::type>::get(a[I])..., nn, (unsigned)g); }
}
template <class... A> Runner wrap(void (*f)(A...)) {
    return [f](size_t n, const std::vector<Arg>& a) {
        if (a.size() + 2 != sizeof...(A)) throw std::runtime_error("wrong argument count");
        call(f, n, a, std::make_index_sequence<sizeof...(A) - 2>{});
    };
}
#endif

class EmuDevice : public film::gpu::Device {
public:
    EmuDevice() {
#define R(n) k_[#n] = wrap(n)
        R(k_decode); R(k_weave); R(k_boxH); R(k_boxV); R(k_firH); R(k_firV); R(k_copy); R(k_down); R(k_up); R(k_fill); R(k_mix); R(k_logluma);
        R(k_acut_apply); R(k_hal_src); R(k_halbase_src); R(k_hal_apply); R(k_aura_apply); R(k_negcolor); R(k_phys_expose); R(k_phys_develop); R(k_phys_adj); R(k_phys_log); R(k_phys_curves); R(k_phys_finish); R(k_noise); R(k_scale);
        R(k_grain_apply); R(k_grain_density); R(k_dust); R(k_lab); R(k_output); R(k_camc_down); R(k_camc_smear); R(k_camc_video); R(k_camc_noise); R(k_camc_detail); R(k_camc_tape); R(k_camc_dct); R(k_camc_broken); R(k_camc_out);
#undef R
    }
    ~EmuDevice() override { for (size_t i = 0; i < live_.size(); ++i) std::free(live_[i]); }
    const char* name() const override { return "dialect emulation"; }
    bool hasKernel(const char* n) const { return k_.count(n) != 0; }
    Buf alloc(size_t bytes) override { Buf b; b.bytes = bytes; b.h = std::calloc(1, bytes); if (b.h) live_.push_back(b.h); return b; }
    void release(Buf& b) override { b.h = nullptr; }
    bool write(const Buf& b, const void* s, size_t n) override { if (!b.h || n > b.bytes) return false; std::memcpy(b.h, s, n); return true; }
    bool read(const Buf& b, void* d, size_t n) override { if (!b.h || n > b.bytes) return false; std::memcpy(d, b.h, n); return true; }
    bool launch(const char* kernel, size_t n, const std::vector<Arg>& args) override {
        std::map<std::string, Runner>::iterator it = k_.find(kernel);
        if (it == k_.end()) return false;
        it->second(n, args);
        return true;
    }
private:
    std::map<std::string, Runner> k_;
    std::vector<void*> live_;
};
} // namespace emu

static void scene(std::vector<float>& img, int W, int H, int space) {
    img.assign((size_t)W * H * 4, 0.f);
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
        float v = y < H / 2 ? (float)x / W : ((x > W / 3 && x < W / 2) ? 6.0f : 0.05f);
        float* p = &img[((size_t)y * W + x) * 4];
        p[0] = film::srcEncode(space, v); p[1] = film::srcEncode(space, v * 0.7f + 0.02f); p[2] = film::srcEncode(space, v * 0.4f + 0.01f); p[3] = 1.f;
    }
}

int main() {
    emu::EmuDevice dev;
    int fails = 0;
    for (size_t i = 0; i < film::gpu::kNumKernels; ++i)
        if (!dev.hasKernel(film::gpu::kKernelNames[i])) { std::printf("kernel not translated: %s\n", film::gpu::kKernelNames[i]); ++fails; }
    const int W = 320, H = 180;
    for (int c = 0; c < 13; ++c) {
        film::Params p; p.instanceSeed = 3 + c; p.time = 2;
        if (c == 1) { p.mode = film::MODE_HG_ONLY; p.srcSpace = film::SRC_LOGC3; p.auraStrength = 0.5f; p.weaveStyle = 2; p.dustStyle = 3; }
        if (c == 2) { p.negStock = 20; p.display = film::DISP_SRGB; p.splitIntensity = 0.5f; p.fineDetail = 0.4f; }
        if (c == 3) { p.negStock = 19; p.grainStreaks = 0.4f; p.grainDesq = 1.4f; p.display = film::DISP_REC2020_PQ; }
        if (c == 4) { p.grainGauge = 0; p.grainIso = 2; p.grainSize = 4.0f; p.grainDesq = 1.3f; }   // fractional box radius in the grain blur
        if (c == 5) { p.mode = film::MODE_CAMCORDER; p.camcStyle = 2; p.camcGamma = 1; p.camcScan = 1.0f; p.camcJpeg = 0.5f; p.camcGlitch = 0.6f; p.display = film::DISP_SRGB; p.srcSpace = film::SRC_SLOG3; }   // Camcorder
        if (c == 6) { p.engineMode = 1; p.negStock = 7; p.physicalPrintStock = 5; }                       // Endura paper
        if (c == 7) { p.engineMode = 1; p.negStock = 3; p.physicalPrintStock = 3; p.pLight[0] = 2.0f; }   // Cineon
        if (c == 8) { p.printSystem = 5; p.negStock = 46; }                                                // Look-based 3513DI
        if (c == 9) { p.engineMode = 1; p.grainModel = 1; p.negStock = 16; p.grainStreaks = 0.3f; p.granuleBright = 0.3f; }   // density grain (1.5.0)
        if (c == 10) { p.engineMode = 1; p.grainModel = 1; p.negStock = 18; p.mode = film::MODE_NEG_ONLY; }                   // density grain, B&W
        if (c == 11) { p.engineMode = 1; p.grainGauge = 0; p.negStock = 16; p.physicalDir = 0.5f; }                             // film MTF on 8mm (1.5.0)
        if (c == 12) { p.negStock = 19; p.granuleBright = -0.3f; p.granuleDark = 0.5f; p.grainRough = 0.6f; p.grainToneStyle = 1; p.dustStyle = 4; p.dustStrength = 1.7f; p.dustDark = 0.6f; p.hairStyle = 2; }   // 1.6.0 grain menu
        std::vector<float> src, cpu((size_t)W * H * 4), out((size_t)W * H * 4, -9.f);
        scene(src, W, H, p.srcSpace);
        film::renderFrame(p, src.data(), cpu.data(), W, H);
        film::gpu::Renderer r(dev);
        bool ok = r.render(p, src.data(), out.data(), W, H);
        double maxd = 0; for (size_t k = 0; k < cpu.size(); ++k) { double d = std::fabs((double)cpu[k] - out[k]); if (!(d == d)) d = 1e9; if (d > maxd) maxd = d; }
        std::printf("case %d: render %s, max diff %.2e %s\n", c, ok ? "ok" : "FAILED", maxd, (ok && maxd < 6e-3) ? "OK" : "FAIL");
        if (!ok || maxd >= 6e-3) ++fails;
    }
    std::printf(fails ? "DIALECT TEST FAILED\n" : "DIALECT TEST OK\n");
    return fails ? 1 : 0;
}

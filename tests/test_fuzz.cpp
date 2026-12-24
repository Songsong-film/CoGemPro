// Randomised consistency checks (no OFX needed, deterministic for a given seed). Found three real bugs in the 2026-12 code review.
//   g++ -std=c++14 -O2 -pthread -Itests tests/test_fuzz.cpp -o tf -ldl && ./tf [iterations [seed]]
//   FUZZ_EXTREME=1 also draws "every slider at its minimum or maximum" sets; there float precision alone gives CPU / GPU
//   differences (lights +-25 stops etc.), so they are off by default.
// 1) CPU renderFrame vs the emulated GPU kernels (tests/gpu_emulation.h) on random parameter sets: finite output, same result.
// 2) LUT (makeLut) vs a 1x1 renderFrame with lutParams() at the same points.
// 3) A grey ramp is monotonic for every stock x print / scan output of both engines.
// Exit code 0 = all OK.
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <vector>
#include "gpu_emulation.h"
#include "../src/FilmEngine.h"
#include "../src/GpuEngine.h"
#include "../src/GpuBackends.h"
#include "../src/LutExport.h"
#include "../src/ParamTable.h"
#include "../src/ParamRead.h"
using namespace film;

static int choiceCount(const char* opts) { int n = 1; for (const char* p = opts; *p; ++p) if (*p == '|') ++n; return n; }

// random values for every parameter: mode 0 uniform over the range, 1 every slider at an end, 2 mostly the defaults
static std::vector<double> randomValues(std::mt19937& rng, int mode) {
    auto U = [&](double a, double b) { return a + (b - a) * (rng() / 4294967296.0); };
    std::vector<double> dv(kNumDefs, 0.0);
    for (size_t i = 0; i < kNumDefs; ++i) {
        const ParamDef& d = kDefs[i];
        if (d.type == PT_D) {
            const int r = rng() % 4;
            dv[i] = mode == 1 ? ((rng() & 1) ? d.mn : d.mx) : (mode == 2 && r) ? d.def : U(d.mn, d.mx);
        } else if (d.type == PT_B) dv[i] = (mode == 2 && (rng() % 3)) ? d.def : (double)(rng() & 1);
        else if (d.type == PT_C) dv[i] = (mode == 2 && (rng() % 3)) ? d.def : (double)(int)(rng() % choiceCount(d.opts));
    }
    return dv;
}
static Params buildParams(const std::vector<double>& dv, double time, uint32_t seed) {
    auto find = [&](const char* n) { for (size_t i = 0; i < kNumDefs; ++i) if (!std::strcmp(kDefs[i].name, n)) return dv[i]; std::fprintf(stderr, "unknown parameter %s\n", n); std::abort(); };
    return paramsFrom([&](const char* n) { return find(n); }, [&](const char* n) { return find(n) != 0; }, [&](const char* n) { return (int)find(n); }, time, seed);
}

static int fuzzGpu(int N, unsigned seed0) {
    emu::EmuDevice dev; int fails = 0;
    for (int it = 0; it < N; ++it) {
        std::mt19937 rng(seed0 * 100003u + it);
        int mode = rng() % 3;   // 0 uniform, 1 extremes (only with FUZZ_EXTREME), 2 mostly defaults
        if (mode == 1 && !std::getenv("FUZZ_EXTREME")) mode = 0;
        const std::vector<double> dv = randomValues(rng, mode);
        Params P = buildParams(dv, (double)(int)(rng() % 300), rng());
        static const int sz[][2] = {{1, 1}, {2, 3}, {7, 40}, {64, 33}, {130, 20}, {96, 54}, {200, 113}};
        const int s = rng() % 7, W = sz[s][0], H = sz[s][1];
        std::vector<float> src((size_t)W * H * 4);
        for (size_t k = 0; k < src.size(); ++k) src[k] = (float)(rng() / 4294967296.0);
        for (size_t k = 3; k < src.size(); k += 4) src[k] = 1.f;
        std::vector<float> cpu((size_t)W * H * 4, -5.f), gpu((size_t)W * H * 4, -9.f);
        renderFrame(P, src.data(), cpu.data(), W, H);
        bool bad = false;
        for (float v : cpu) if (!std::isfinite(v)) { bad = true; break; }
        gpu::Renderer r(dev);
        if (!r.render(P, src.data(), gpu.data(), W, H)) { std::printf("fuzz it %d: GPU render failed\n", it); ++fails; continue; }
        double maxd = 0;   // relative: the linear print output is unbounded
        for (size_t k = 0; k < cpu.size(); ++k) { double d = std::fabs((double)cpu[k] - gpu[k]) / (1.0 + std::fabs((double)cpu[k])); if (!(d == d)) d = 1e9; maxd = std::max(maxd, d); }
        if (bad || maxd > 6e-3) {
            std::printf("fuzz it %d seed %u: %s maxd %.3e mode=%d engine=%d stock=%d src=%d display=%d %dx%d\n", it, seed0, bad ? "NONFINITE" : "CPU/GPU DIFF", maxd, P.mode, P.engineMode, P.negStock, P.srcSpace, P.display, W, H);
            ++fails;
        }
    }
    std::printf("CPU vs emulated GPU on %d random parameter sets: %s\n", N, fails ? "FAIL" : "OK");
    return fails;
}

static int fuzzLut(int N, unsigned seed0) {
    int fails = 0;
    for (int it = 0; it < N; ++it) {
        std::mt19937 rng(seed0 * 7919u + it);
        const std::vector<double> dv = randomValues(rng, rng() % 3 == 0 ? 2 : 0);
        const Params P = buildParams(dv, 3.0, rng());
        const int N3 = 9; std::vector<float> lut; makeLut(P, N3, lut);
        const Params Q = lutParams(P); double mx = 0;
        for (int b = 0; b < N3; b += 2) for (int g = 0; g < N3; g += 3) for (int r = 0; r < N3; r += 2) {
            float s[4] = {r / (float)(N3 - 1), g / (float)(N3 - 1), b / (float)(N3 - 1), 1}, o[4];
            renderFrame(Q, s, o, 1, 1);
            const size_t k = ((size_t)(b * N3 + g) * N3 + r) * 3;
            for (int c = 0; c < 3; ++c) mx = std::max(mx, (double)std::fabs(std::min(1.f, std::max(0.f, o[c])) - lut[k + c]));
        }
        if (mx > 1e-4) { std::printf("lut it %d: max %.4f mode=%d engine=%d stock=%d\n", it, mx, P.mode, P.engineMode, P.negStock); ++fails; }
    }
    std::printf("LUT vs single-pixel render on %d random parameter sets: %s\n", N, fails ? "FAIL" : "OK");
    return fails;
}

static int monotonicRamps() {
    int bad = 0, tot = 0;
    for (int eng = 0; eng < 2; ++eng) for (int st = 0; st < kNumStocks; ++st) for (int ps = 0; ps < (eng ? 6 : 7); ++ps) {
        Params P; P.engineMode = eng; P.negStock = st; P.grainEnable = false; P.halEnable = false; P.srcSpace = 0; P.display = 0;
        if (eng) P.physicalPrintStock = ps; else P.printSystem = ps;
        float prev[3] = {-1e9f, -1e9f, -1e9f}, worst = 0; int nonmono = 0;   // Cineon of a slide film goes below -1 in the deep shadow; Cross-Process dips by up to 1e-3 (known), so the tolerance is 1.5e-3
        for (int i = 0; i <= 120; ++i) {   // -9 .. +6 stops about grey
            const float e = srcEncode(0, 0.18f * std::exp2(-9.0f + i * 0.125f));
            float s[4] = {e, e, e, 1}, o[4]; renderFrame(P, s, o, 1, 1);
            for (int c = 0; c < 3; ++c) { if (o[c] < prev[c] - 1.5e-3f) { ++nonmono; worst = std::max(worst, prev[c] - o[c]); } prev[c] = std::max(prev[c], o[c]); }
        }
        ++tot;
        if (nonmono) { ++bad; std::printf("grey ramp not monotonic: engine=%d stock=%d (%s) output=%d: %d decreases, worst %.4f\n", eng, st, kStocks[st].name, ps, nonmono, worst); }
    }
    std::printf("grey ramp monotonic, %d stock x output configurations: %s\n", tot, bad ? "FAIL" : "OK");
    return bad;
}

int main(int argc, char** argv) {
    const int N = argc > 1 ? std::atoi(argv[1]) : 60;
    const unsigned seed = argc > 2 ? (unsigned)std::atoi(argv[2]) : 1;
    int fails = 0;
    fails += fuzzGpu(N, seed);
    fails += fuzzLut(N, seed);
    fails += monotonicRamps();
    std::printf(fails ? "FUZZ FAILED\n" : "ALL OK\n");
    return fails ? 1 : 0;
}

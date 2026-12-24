// CPU engine benchmark + output fingerprint (no OFX needed).
//   g++ -std=c++14 -O2 -pthread tests/bench_engine.cpp -o bench && ./bench [width height [frames [outdir]]]
//   BENCH_CASE=n runs one case only; OPENFILM_THREADS=1 gives steadier timings.
// Prints the time per frame for a few typical settings and a hash of every output, so an optimisation can be checked for
// "same result" (same hash) and its speed-up. With outdir, the raw float outputs are written there for a numeric comparison.
#include "../src/FilmEngine.h"
#include "../src/ParamTable.h"
#include "../src/ParamRead.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
using namespace film;

struct Ov { const char* name; double v; };

// UI defaults (kDefs) with some values replaced, read through paramsFrom() like the plug-in does
static Params paramsWith(const std::vector<Ov>& ov, double time) {
    auto val = [&](const char* n) -> double {
        for (size_t i = 0; i < ov.size(); ++i) {
            if (!std::strcmp(ov[i].name, n)) return ov[i].v;
            if (!std::strcmp(n, "stockMenu") && !std::strcmp(ov[i].name, "negStock")) return lookParamValue("negStock", ov[i].v);   // the cases name the stock by the engine's number
            if (!std::strcmp(n, "dustEnable") && !std::strcmp(ov[i].name, "dustStyle")) return ov[i].v > 0;                        // and the dust by the engine's style (1..5)
            if (!std::strcmp(n, "dustLevel") && !std::strcmp(ov[i].name, "dustStyle")) return ov[i].v;
        }
        for (size_t i = 0; i < kNumDefs; ++i) if (!std::strcmp(kDefs[i].name, n)) return kDefs[i].def;
        return 0.0;
    };
    return paramsFrom([&](const char* n) { return val(n); }, [&](const char* n) { return val(n) != 0.0; },
                      [&](const char* n) { return (int)val(n); }, time, 1234u);
}

static void makeScene(std::vector<float>& img, int W, int H) {      // ramp, colour patches, bright window, thin lines
    img.assign((size_t)W * H * 4, 0.0f);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            float v[3] = {0.12f, 0.12f, 0.12f};
            if (y < H / 5) { const float t = (float)x / (float)(W - 1); v[0] = v[1] = v[2] = t; }
            else if (y < H * 2 / 5) {
                static const float c[6][3] = {{0.8f,0.2f,0.2f},{0.2f,0.7f,0.2f},{0.2f,0.3f,0.85f},{0.85f,0.65f,0.5f},{0.5f,0.5f,0.5f},{0.9f,0.8f,0.1f}};
                const int p = x * 6 / W; for (int k = 0; k < 3; ++k) v[k] = c[p][k];
            } else {
                const bool win = x > W / 3 && x < W / 2 && y > H * 3 / 5 && y < H * 4 / 5;
                const bool line = (x % (W / 7)) < 2 && y > H / 2;
                const float t = win || line ? 1.0f : 0.06f; v[0] = v[1] = v[2] = t;
            }
            float* p = &img[((size_t)y * W + x) * 4]; p[0] = v[0]; p[1] = v[1]; p[2] = v[2]; p[3] = 1.0f;
        }
}

static unsigned long long fnv(const std::vector<float>& d) {
    unsigned long long h = 1469598103934665603ull;
    const unsigned char* p = (const unsigned char*)d.data();
    for (size_t i = 0; i < d.size() * sizeof(float); ++i) { h ^= p[i]; h *= 1099511628211ull; }
    return h;
}

int main(int argc, char** argv) {
    const int W = argc > 2 ? std::atoi(argv[1]) : 1920, H = argc > 2 ? std::atoi(argv[2]) : 1080;
    const int frames = argc > 3 ? std::atoi(argv[3]) : 2;
    const std::string outdir = argc > 4 ? argv[4] : "";
    std::vector<float> src, dst((size_t)W * H * 4);
    makeScene(src, W, H);

    struct Case { const char* name; std::vector<Ov> ov; };
    const std::vector<Case> cases = {
        {"default (Full)", {}},
        {"H&G Only", {{"mode", 3}}},
        {"grain colour + Size 2", {{"grainSaturation", 0.4}, {"grainSize", 2.0}}},
        {"everything on", {{"bloomEnable", 1}, {"bloomStrength", 1.0}, {"auraStrength", 0.6}, {"fineDetail", 0.4}, {"coarseDetail", 0.3},
                           {"weaveStyle", 1}, {"weaveStrength", 1.0}, {"breathStyle", 3}, {"breathStrength", 1.0},
                           {"dustStyle", 4}, {"hairStyle", 2}, {"scratchStyle", 2}, {"grainStreaks", 0.5},
                           {"grainSaturation", 0.4}, {"richness", 0.3}, {"splitIntensity", 0.5}, {"display", 1}}},
        // physical engine on datasheet stocks (curves, film MTF, interimage, density grain), black-and-white, the Exposure grain
        // model, and the Look-based engine through the Cinema print curve (grain mean-shift table through the print)
        {"physical Vision3 500T", {{"negStock", 16}}},
        {"physical Double-X", {{"negStock", 43}}},
        {"physical Exposure grain", {{"negStock", 16}, {"grainModel", 0}, {"grainStreaks", 0.4}}},
        {"physical Velvia, Endura", {{"negStock", 20}, {"physicalPrintStock", 5}, {"physicalPreflash", 2.0}}},
        {"look Cinema print", {{"engineMode", 0}, {"negStock", 16}, {"printSystem", 0}}},
    };
    double total = 0.0;
    const char* only = std::getenv("BENCH_CASE");                 // run a single case (profiling)
    for (size_t c = 0; c < cases.size(); ++c) {
        if (only && std::atoi(only) != (int)c) continue;
        double best = 1e30;
        for (int f = 0; f < frames; ++f) {
            const Params P = paramsWith(cases[c].ov, 10.0);   // same frame each run: the hash must not change
            const auto t0 = std::chrono::steady_clock::now();
            renderFrame(P, src.data(), dst.data(), W, H);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            if (ms < best) best = ms;
        }
        total += best;
        std::printf("%-26s %dx%d  %8.1f ms  hash %016llx\n", cases[c].name, W, H, best, fnv(dst));
        if (!outdir.empty()) {
            const std::string p = outdir + "/case" + std::to_string(c) + ".f32";
            FILE* fo = std::fopen(p.c_str(), "wb");
            if (fo) { std::fwrite(dst.data(), sizeof(float), dst.size(), fo); std::fclose(fo); }
        }
    }
    std::printf("total %.1f ms (threads %d)\n", total, threadCount());
    return 0;
}

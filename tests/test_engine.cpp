// Engine tests (no OFX needed):
//   g++ -std=c++14 -O2 -Wall -Wextra tests/test_engine.cpp -o t && ./t [outdir]
#include "../src/FilmEngine.h"
#include "../src/LutExport.h"
#include "../src/Version.h"
#include "../src/ParamTable.h"
#include "../src/ParamRead.h"
#include "../src/UiState.h"
#include <cstring>
#include <cctype>
#include <cstdlib>
#include <algorithm>
#include <cstdio>
#include <limits>
#include <map>
#include <sstream>
#include <string>
#include <vector>
using namespace film;

static void makeScene(std::vector<float>& img, int W, int H) {   // Rec.709 gamma 2.4 coded test scene
    img.assign((size_t)W * H * 4, 0.f);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            float v[3] = {0.12f, 0.12f, 0.12f};
            if (y < H / 5) { float t = (float)x / (W - 1); v[0] = v[1] = v[2] = t; }                  // ramp
            else if (y < H * 2 / 5) {                                                                  // colour patches
                int p = x * 6 / W; static const float c[6][3] = {{0.8f,0.2f,0.2f},{0.2f,0.7f,0.2f},{0.2f,0.3f,0.85f},{0.85f,0.65f,0.5f},{0.5f,0.5f,0.5f},{0.9f,0.8f,0.1f}};
                for (int k = 0; k < 3; ++k) v[k] = c[p][k];
            } else {                                                                                    // bright window on dark
                bool win = (x > W / 3 && x < W / 2 && y > H * 3 / 5 && y < H * 4 / 5);
                float t = win ? 1.0f : 0.08f; v[0] = v[1] = v[2] = t;
            }
            float* p = &img[((size_t)y * W + x) * 4]; p[0] = v[0]; p[1] = v[1]; p[2] = v[2]; p[3] = 1.f;
        }
}

static void savePPM(const std::string& path, const std::vector<float>& img, int W, int H) {
    FILE* f = std::fopen(path.c_str(), "wb"); if (!f) return;
    std::fprintf(f, "P6\n%d %d\n255\n", W, H);
    for (size_t i = 0; i < (size_t)W * H; ++i)
        for (int k = 0; k < 3; ++k) { float v = img[4 * i + k]; v = v < 0 ? 0 : (v > 1 ? 1 : v); unsigned char b = (unsigned char)(v * 255.f + 0.5f); std::fwrite(&b, 1, 1, f); }
    std::fclose(f);
}

static bool natLess(const std::string& a, const std::string& b) {     // natural order: letters case-insensitive, numbers by value
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        if (std::isdigit((unsigned char)a[i]) && std::isdigit((unsigned char)b[j])) {
            size_t i2 = i, j2 = j; long x = 0, y = 0;
            while (i2 < a.size() && std::isdigit((unsigned char)a[i2])) x = x * 10 + (a[i2++] - '0');
            while (j2 < b.size() && std::isdigit((unsigned char)b[j2])) y = y * 10 + (b[j2++] - '0');
            if (x != y) return x < y;
            i = i2; j = j2; continue;
        }
        const int ca = std::tolower((unsigned char)a[i]), cb = std::tolower((unsigned char)b[j]);
        if (ca != cb) return ca < cb;
        ++i; ++j;
    }
    return a.size() - i < b.size() - j;
}
int main(int argc, char** argv) {
    std::string out = argc > 1 ? argv[1] : "/tmp/ofx_out";
    const int W = 640, H = 360;
    std::vector<float> src, dst((size_t)W * H * 4);
    makeScene(src, W, H);
    int fails = 0;

    // 0) every name used by paramsFrom() must exist in the parameter table with the right type
    {
        int missing = 0;
        auto find = [&](const char* n, film::PType t) -> const film::ParamDef* {
            for (size_t i = 0; i < film::kNumDefs; ++i) if (!std::strcmp(film::kDefs[i].name, n)) {
                if (film::kDefs[i].type != t) { std::printf("  wrong type: %s\n", n); ++missing; }
                return &film::kDefs[i]; }
            std::printf("  missing param: %s\n", n); ++missing; return nullptr; };
        film::Params P = film::paramsFrom(
            [&](const char* n) { const film::ParamDef* d = find(n, film::PT_D); return d ? d->def : 0.0; },
            [&](const char* n) { const film::ParamDef* d = find(n, film::PT_B); return d ? d->def != 0 : false; },
            [&](const char* n) { const film::ParamDef* d = find(n, film::PT_C); return d ? (int)d->def : 0; }, 0.0, 1u);
        // look presets must reference existing params
        for (int l = 1; l < film::kNumLooks; ++l) for (const film::LookSet* s = film::kLooks[l]; s->name; ++s) {
            bool ok = false; for (size_t i = 0; i < film::kNumDefs; ++i) ok |= !std::strcmp(film::kDefs[i].name, film::lookParamName(s->name));
            if (!ok) { std::printf("  look references unknown param %s\n", s->name); ++missing; } }
        {   // Halation & Grain Only ignores the Source menu: colour space is fixed to Rec.709
            film::Params q = film::paramsFrom(
                [&](const char* n) { const film::ParamDef* d = find(n, film::PT_D); return d ? d->def : 0.0; },
                [&](const char* n) { const film::ParamDef* d = find(n, film::PT_B); return d ? d->def != 0 : false; },
                [&](const char* n) { return std::string(n) == "mode" ? 3 : (std::string(n) == "srcMenu" ? 1 : 0); }, 0.0, 1u);
            bool okq = q.mode == film::MODE_HG_ONLY && q.srcSpace == film::SRC_REC709;
            std::printf("H&G Only fixed to Rec.709 (Source=LogC3 ignored): %s\n", okq ? "OK" : "FAIL");
            if (!okq) ++missing;
        }
        std::printf("param table check: %s (%zu params, default mode=%d)\n", missing ? "FAIL" : "OK", film::kNumDefs, P.mode);
        fails += missing;
    }
    // 0b) greyed-out / hidden controls (UiState.h): one line per rule, written out here rather than taken from the code
    {
        struct Rule { int mode, engine, print, system; const char* on; const char* off; };      // the menus, then the controls that must be active / greyed out
        const Rule rules[] = {
            {film::MODE_FULL, 1, 0, 0, "srcMenu stockMenu physicalMtf physicalPrintStock physicalPrintContrast physicalPrintBleach pLightR pushPull grainModel hdrUnroll halStrength", "gamutComp printSystem pTone camcStyle"},
            {film::MODE_FULL, 1, 1, 0, "physicalPrintStock physicalPrintExposure physicalMtf", "physicalPrintContrast physicalPreflash physicalPrintBleach"},   // a scan has no print film
            {film::MODE_FULL, 0, 0, 0, "gamutComp pLightR pushPull printSystem pTone", "grainModel physicalMtf physicalPrintStock camcStyle"},
            {film::MODE_FULL, 0, 0, 4, "printSystem", "pTone grainModel"},                                                              // a measured print has its own curve
            {film::MODE_NEG_ONLY, 1, 0, 0, "physicalMtf pushPull grainModel", "physicalPrintStock physicalPrintContrast pLightR"},
            {film::MODE_PRINT_ONLY, 1, 0, 0, "physicalPrintStock physicalPrintContrast pLightR", "physicalMtf pushPull grainModel"},
            {film::MODE_HG_ONLY, 1, 0, 0, "halStrength grainStrength pushPull", "srcMenu engineMode stockMenu physicalMtf physicalPrintStock pLightR printSystem camExposure hdrUnroll grainModel camcStyle"},
            {film::MODE_CAMCORDER, 1, 0, 0, "srcMenu camExposure hdrUnroll camcStyle", "engineMode stockMenu physicalMtf pushPull printSystem halStrength grainStrength grainModel dustEnable dustLevel"},
        };
        bool ok = true;
        auto ui = [&](const std::string& n, const film::UiInputs& in) -> film::ParamUi {
            for (size_t i = 0; i < film::kNumDefs; ++i) if (n == film::kDefs[i].name) return film::paramUi(film::kDefs[i], in);
            std::printf("  unknown control %s\n", n.c_str()); ok = false; return {}; };
        for (const Rule& r : rules) {
            film::UiInputs in; in.mode = r.mode; in.engineMode = r.engine; in.printStock = r.print; in.printSystem = r.system; in.dustEnable = true;
            for (int want = 0; want < 2; ++want) { std::istringstream names(want ? r.on : r.off); std::string n;
                while (names >> n) if (ui(n, in).enabled != (want != 0)) { std::printf("  %s: mode %d engine %d print %d system %d should be %s\n", n.c_str(), r.mode, r.engine, r.print, r.system, want ? "active" : "greyed out"); ok = false; } }
        }
        film::UiInputs in;                                                               // hidden: one Grain Style menu at a time, the manual time offset, Source in Print
        ok &= !ui("grainIso", in).secret && ui("grainBbStyle", in).secret && ui("grainHgStyle", in).secret && ui("grainTimeOffset", in).secret && !ui("srcMenu", in).secret;
        in.grainAutoTime = false; ok &= !ui("grainTimeOffset", in).secret;
        in.mode = film::MODE_HG_ONLY; ok &= ui("grainIso", in).secret && !ui("grainHgStyle", in).secret;
        in.mode = film::MODE_PRINT_ONLY; ok &= ui("srcMenu", in).secret;
        in.dustEnable = false; ok &= !ui("dustLevel", in).enabled;
        std::printf("greyed-out / hidden controls %s\n", ok ? "OK" : "FAIL"); if (!ok) ++fails;
    }

    // 1) H&G Only must be an identity when halation/grain/weave/acutance are all off, for every source space
    for (int s = 0; s < SRC_COUNT; ++s) {
        Params p; p.mode = MODE_HG_ONLY; p.srcSpace = s; p.halEnable = false; p.grainEnable = false;
        // encode the test scene into the source space first
        std::vector<float> enc = src;
        for (size_t i = 0; i < (size_t)W * H; ++i) for (int k = 0; k < 3; ++k) enc[4*i+k] = srcEncode(s, g24_dec(src[4*i+k]));
        renderFrame(p, enc.data(), dst.data(), W, H);
        double maxd = 0; for (size_t i = 0; i < (size_t)W * H; ++i) for (int k = 0; k < 3; ++k) maxd = std::max(maxd, (double)std::fabs(dst[4*i+k] - enc[4*i+k]));
        std::printf("H&G identity src=%d  max diff %.2e %s\n", s, maxd, maxd < 2e-4 ? "OK" : "FAIL");
        if (maxd >= 2e-4) ++fails;
    }

    // 2) H&G Only with halation+grain: colour must stay put away from highlights, and output must differ near the window
    {
        Params p; p.mode = MODE_HG_ONLY; p.srcSpace = SRC_REC709; p.halStrength = 1.5f; p.grainStrength = 1.0f; p.instanceSeed = 1234;
        renderFrame(p, src.data(), dst.data(), W, H);
        savePPM(out + "_hg.ppm", dst, W, H);
    }
    // 3) Full / Negative Only -> Print Only equals Full (two-node workflow)
    {
        Params a; a.mode = MODE_FULL; a.srcSpace = SRC_REC709; a.grainEnable = false; a.halEnable = false;
        std::vector<float> full((size_t)W * H * 4), neg((size_t)W * H * 4), two((size_t)W * H * 4);
        renderFrame(a, src.data(), full.data(), W, H);
        Params n = a; n.mode = MODE_NEG_ONLY; renderFrame(n, src.data(), neg.data(), W, H);
        Params q = a; q.mode = MODE_PRINT_ONLY; renderFrame(q, neg.data(), two.data(), W, H);
        double maxd = 0; for (size_t i = 0; i < (size_t)W * H; ++i) for (int k = 0; k < 3; ++k) maxd = std::max(maxd, (double)std::fabs(full[4*i+k] - two[4*i+k]));
        std::printf("Neg -> Print equals Full: max diff %.2e %s\n", maxd, maxd < 1e-3 ? "OK" : "FAIL");
        if (maxd >= 1e-3) ++fails;
        savePPM(out + "_full.ppm", full, W, H);
    }
    // 4) a few looks for eyeballing
    struct L { const char* n; int stock, gauge, print; float hal, grain; int weave, dust; } looks[] = {
        {"clean", 0, 4, 2, 0.3f, 0.35f, 0, 0}, {"full35", 1, 2, 0, 1.0f, 1.0f, 1, 2}, {"s8", 3, 0, 0, 1.2f, 1.0f, 3, 4}};
    for (auto& l : looks) {
        Params p; p.srcSpace = SRC_REC709; p.negStock = l.stock; p.halGauge = l.gauge; p.grainGauge = l.gauge; p.printStyle = l.print;
        p.halStrength = l.hal; p.grainStrength = l.grain; p.weaveStyle = l.weave; p.dustStyle = l.dust; p.instanceSeed = 99; p.time = 5;
        renderFrame(p, src.data(), dst.data(), W, H);
        savePPM(out + "_" + l.n + ".ppm", dst, W, H);
    }
    // 5) mid-gray sanity
    {
        std::vector<float> g((size_t)W * H * 4, 1.f); float code = g24_enc(0.18f);
        for (size_t i = 0; i < (size_t)W * H; ++i) { g[4*i] = g[4*i+1] = g[4*i+2] = code; }
        Params p; p.srcSpace = SRC_REC709; p.grainEnable = false; p.halEnable = false; p.printStyle = 1;
        renderFrame(p, g.data(), dst.data(), W, H);
        std::printf("mid gray 0.18 -> display %.4f %.4f %.4f\n", dst[4*1000], dst[4*1000+1], dst[4*1000+2]);
    }
    // 6) scene-referred ramp (DaVinci Intermediate) through the three print styles
    {
        const float stops[] = {-6.f, -4.f, -3.2f, -1.f, 0.f, 1.f, 2.3f, 4.f};
        for (int style = 0; style < 3; ++style) {
            std::printf("print style %d:", style);
            for (float st : stops) {
                std::vector<float> g((size_t)W * H * 4, 1.f); float lin = 0.18f * std::exp2(st), code = lin2di(lin);
                for (size_t i = 0; i < 4; ++i) { g[4*i] = g[4*i+1] = g[4*i+2] = code; }
                Params p; p.srcSpace = SRC_DWG_DI; p.grainEnable = false; p.halEnable = false; p.printStyle = style;
                renderFrame(p, g.data(), dst.data(), W, H);
                std::printf(" %+.1fEV=%.3f", st, dst[0]);
            }
            std::printf("\n");
        }
    }
    // 7) multithreading must not change a single bit of the output
    {
        Params p; p.srcSpace = SRC_REC709; p.instanceSeed = 7; p.time = 3; p.weaveStyle = 2; p.dustStyle = 3; p.auraStrength = 0.5f;
        p.grainStreaks = 0.5f; p.fineDetail = 0.5f; p.coarseDetail = 0.4f; p.richness = 0.3f; p.splitIntensity = 0.5f;
        std::vector<float> a((size_t)W * H * 4), b((size_t)W * H * 4);
        for (int mode = 0; mode < 4; ++mode) {
            p.mode = mode;
            film::setThreadCount(1); renderFrame(p, src.data(), a.data(), W, H);
            film::setThreadCount(7); renderFrame(p, src.data(), b.data(), W, H);
            bool same = std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0;
            std::printf("threads 1 vs 7, mode %d: %s\n", mode, same ? "identical OK" : "DIFFERENT FAIL");
            if (!same) ++fails;
        }
        film::setThreadCount(0);
    }

    // 7a) Fine Detail acts at every frame size (its blur has a fractional radius; a whole one was 0 at 1920) and grows with its slider
    {
        bool ok = true;
        const int widths[] = {960, 1280, 1920, 2560, 3840};
        for (int w : widths) for (float size : {0.5f, 1.0f, 2.0f, 4.0f}) {
            int r; float f; film::fineDetailRadius(size, w, w, r, f);
            const double s = 0.8 * size * w / 1920.0, n = 2 * r + 1 + 2 * f;
            double var = 2.0 * f * (r + 1) * (r + 1); for (int k = 1; k <= r; ++k) var += 2.0 * k * k;
            if (!(r > 0 || f > 0.0f) || std::fabs(3.0 * var / n - s * s) > 1e-3 * s * s + 1e-6) { std::printf("  width %d, Fine Size %.1f: radius %d + %.3f, variance %.4f, want %.4f\n", w, size, r, f, 3.0 * var / n, s * s); ok = false; }
        }
        const int w = 1920, h = 24;
        std::vector<float> im((size_t)w * h * 4, 1.0f), o0(im.size()), o1(im.size()), o2(im.size());
        for (int y = 0; y < h; ++y) for (int x = 0; x < w; ++x) { float* p = &im[((size_t)y * w + x) * 4]; p[0] = p[1] = p[2] = (x / 2) & 1 ? 0.5f : 0.4f; }
        Params p; p.srcSpace = SRC_REC709; p.grainEnable = false; p.halEnable = false;
        renderFrame(p, im.data(), o0.data(), w, h);
        p.fineDetail = 1.0f; renderFrame(p, im.data(), o1.data(), w, h);
        p.fineDetail = -1.0f; renderFrame(p, im.data(), o2.data(), w, h);
        auto contrast = [&](const std::vector<float>& v) { float lo = 1e9f, hi = -1e9f; for (int x = 900; x < 908; ++x) { const float c = v[((size_t)12 * w + x) * 4 + 1]; lo = std::min(lo, c); hi = std::max(hi, c); } return hi - lo; };
        const float c0 = contrast(o0), c1 = contrast(o1), c2 = contrast(o2);
        ok &= c1 > 1.1f * c0 && c2 < 0.95f * c0;
        std::printf("Fine Detail at 1920: texture contrast %.4f, +1 %.4f, -1 %.4f: %s\n", c0, c1, c2, ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }

    // 7b) camera log curves: known 18 % grey code values, round trip, monotonic / continuous
    {
        struct Anchor { int space; const char* name; float grey; };
        const Anchor an[] = {{film::SRC_LOGC3, "LogC3", 0.391007f}, {film::SRC_VLOG, "V-Log", 0.42331f}, {film::SRC_FLOG, "F-Log", 0.45932f},
                             {film::SRC_FLOG2, "F-Log2", 0.39101f}, {film::SRC_APPLELOG, "Apple Log", 0.48827f}, {film::SRC_BMDFILM5, "BMD Film Gen5", 0.38356f},
                             {film::SRC_CLOG2, "C-Log2", 0.39825f}, {film::SRC_CLOG3, "C-Log3", 0.34339f}, {film::SRC_CLOG, "Canon Log", 0.34339f},
                             {film::SRC_SLOG2, "S-Log2", 0.33953f}, {film::SRC_NLOG, "N-Log", 0.36367f}, {film::SRC_DLOG, "D-Log", 0.39876f},
                             {film::SRC_LLOG, "L-Log", 0.43531f}};
        int bad = 0;
        for (size_t i = 0; i < sizeof(an) / sizeof(an[0]); ++i) {
            float v = film::srcEncode(an[i].space, 0.18f);
            bool ok = std::fabs(v - an[i].grey) < 6e-4f;
            std::printf("log anchors %-14s 18%% grey -> %.5f (expected %.5f) %s\n", an[i].name, v, an[i].grey, ok ? "OK" : "FAIL");
            if (!ok) ++bad;
        }
        for (int s = 0; s < film::SRC_COUNT; ++s) {
            double worst = 0, jump = 0; float prev = film::srcEncode(s, 0.0f);
            for (int i = 1; i <= 4000; ++i) {
                float x = (i < 2000) ? (float)i * 1e-5f * 4.0f : 0.08f * std::pow(1.0035f, (float)(i - 2000));   // 0 .. ~ 0.08 and up to ~ 85
                float y = film::srcEncode(s, x), back = film::srcDecode(s, y);
                if (s == film::SRC_APPLELOG && x < 0.0f) continue;
                worst = std::max(worst, (double)(std::fabs(back - x) / std::max(x, 0.01f)));
                if (y + 1e-6f < prev) jump = std::max(jump, (double)(prev - y));                // must not go down
                prev = y;
            }
            // Leica's L-Log spec has a small step at its linear/log join (x = 0.006: 0.1380 vs 0.1371, under one 10-bit code)
            bool ok = s == film::SRC_LLOG ? (worst < 1.5e-2 && jump < 1e-3) : (worst < 2e-3 && jump == 0);
            std::printf("log curve %2d round trip max rel err %.1e, non-monotonic %.1e %s\n", s, worst, jump, ok ? "OK" : "FAIL");
            if (!ok) ++bad;
        }
        fails += bad;
    }

    // 8) grain animation: every grain pattern must change from frame to frame (no static component)
    {
        film::Params p; p.mode = film::MODE_HG_ONLY; p.srcSpace = film::SRC_REC709; p.halEnable = false; p.instanceSeed = 77; p.grainStrength = 2.0f; p.grainStreaks = 0.6f;
        std::vector<float> flat((size_t)W * H * 4, 0.4f), f1((size_t)W * H * 4), f2((size_t)W * H * 4);
        for (size_t i = 0; i < (size_t)W * H; ++i) flat[4 * i + 3] = 1.0f;
        p.time = 10; film::renderFrame(p, flat.data(), f1.data(), W, H);
        p.time = 11; film::renderFrame(p, flat.data(), f2.data(), W, H);
        double m1 = 0, m2 = 0; size_t n = (size_t)W * H;
        for (size_t i = 0; i < n; ++i) { m1 += f1[4 * i + 1]; m2 += f2[4 * i + 1]; }
        m1 /= n; m2 /= n;
        double c12 = 0, v1 = 0, v2 = 0;
        for (size_t i = 0; i < n; ++i) { double a = f1[4 * i + 1] - m1, b = f2[4 * i + 1] - m2; c12 += a * b; v1 += a * a; v2 += b * b; }
        double corr = c12 / std::sqrt(v1 * v2);
        bool ok = std::fabs(corr) < 0.05 && v1 > 0;
        std::printf("grain animation: correlation between consecutive frames %.3f %s\n", corr, ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }

    // 8b) 1.6.0 Grain menu: Dark / Bright Granules, Roughness, Tonal Distribution Style, Dust Strength and Dark Dust Mix
    {
        const int GW2 = 480, GH2 = 270; const size_t n2 = (size_t)GW2 * GH2;
        std::vector<float> flat(n2 * 4, 0.4f); for (size_t i = 0; i < n2; ++i) flat[4 * i + 3] = 1.0f;
        auto grainOf = [&](film::Params p, double* mean, double* sd, double* lag) {
            p.mode = film::MODE_HG_ONLY; p.srcSpace = film::SRC_REC709; p.halEnable = false; p.instanceSeed = 5; p.grainStrength = 2.0f; p.grainSat = 0.0f;
            std::vector<float> o(n2 * 4); film::renderFrame(p, flat.data(), o.data(), GW2, GH2);
            double m = 0, v = 0, c = 0; for (size_t i = 0; i < n2; ++i) m += o[4 * i + 1]; m /= n2;
            for (size_t i = 0; i < n2; ++i) { const double a = o[4 * i + 1] - m; v += a * a; }
            for (int y = 0; y < GH2; ++y) for (int x = 0; x + 1 < GW2; ++x) c += (o[4 * ((size_t)y * GW2 + x) + 1] - m) * (o[4 * ((size_t)y * GW2 + x + 1) + 1] - m);
            if (mean) *mean = m;
            if (sd) *sd = std::sqrt(v / n2);
            if (lag) *lag = c / (v * (GW2 - 1) / GW2);
        };
        film::Params base; base.grainGauge = 0;
        double m0, s0, l0, m1, s1, l1, m2, s2, l2, sh, sd1, lg;
        grainOf(base, &m0, &s0, &l0);
        film::Params d = base; d.granuleDark = 0.8f; grainOf(d, &m1, &s1, &l1);          // dark granules 1.8x: more spread
        film::Params d2 = base; d2.granuleDark = -0.8f; grainOf(d2, &m2, &s2, &l2);      // 0.2x: less spread
        film::Params r1 = base; r1.grainRough = 1.0f; double sr, lr; grainOf(r1, &m1, &sr, &lr);   // coarse
        film::Params r2 = base; r2.grainRough = -1.0f; double sf, lf; grainOf(r2, &m1, &sf, &lf);  // fine
        film::Params t1 = base; t1.grainToneStyle = 1; grainOf(t1, &sh, &sd1, &lg);
        bool ok = s1 > s0 * 1.05 && s2 < s0 * 0.95 && lr > l0 + 0.02 && lf < l0 - 0.02 && std::fabs(sd1 - s0) < 0.25 * s0;
        // Dust: Strength 0 draws nothing, Dark Dust Mix 1 makes every speck dark, 0 gives a 25 % dark share; hair is not scaled by Strength
        film::Params dp; dp.dustStyle = 4; dp.grainEnable = false; dp.halEnable = false; dp.mode = film::MODE_HG_ONLY; dp.srcSpace = film::SRC_REC709; dp.instanceSeed = 3;
        auto dustCount = [&](film::Params q, int* bright, int* dark) {
            std::vector<film::DustParticle> v; film::damageParticles(q, 3840, 2160, 2.0f, v);
            int b = 0, k = 0; for (const film::DustParticle& x : v) (x.bright ? b : k)++; if (bright) *bright = b; if (dark) *dark = k; return (int)v.size();
        };
        int b0, k0, b1, k1;
        dp.dustStrength = 0.0f; const int none = dustCount(dp, nullptr, nullptr);
        dp.dustStrength = 1.5f; dp.dustStyle = 5; dustCount(dp, &b0, &k0);
        dp.dustDark = 1.0f; dustCount(dp, &b1, &k1);
        film::Params hp = dp; hp.dustStyle = 0; hp.hairStyle = 2; hp.dustStrength = 0.0f; const int hair = dustCount(hp, nullptr, nullptr);
        ok &= none == 0 && b0 > k0 && b1 == 0 && k1 == b0 + k0 && hair > 0;
        std::printf("grain menu (1.6.0): dark granules sd %.4f / %.4f / %.4f, roughness neighbour corr %.3f / %.3f / %.3f, smooth tones sd %.4f, dust none %d, dark share %d/%d -> all dark %d, hair %d %s\n",
                    s0, s1, s2, lf, l0, lr, sd1, none, k0, b0 + k0, k1, hair, ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }

    // 9) grain Size slider: bigger Size -> bigger clumps (higher neighbour-pixel correlation) at about the same grain strength;
    //    the grain size follows the slider continuously from 0.25 up (1.2.0: no whole-pixel rounding); Size is clamped to its range
    {
        const int GW = 1920, GH = 96;
        std::vector<float> flat((size_t)GW * GH * 4, 0.4f), o((size_t)GW * GH * 4);
        for (size_t i = 0; i < (size_t)GW * GH; ++i) flat[4 * i + 3] = 1.0f;
        const float sizes[5] = {0.25f, 1.0f, 2.0f, 3.0f, 4.0f};
        double corr[5], sd[5]; bool ok = true;
        for (int k = 0; k < 5; ++k) {
            film::Params p; p.mode = film::MODE_HG_ONLY; p.srcSpace = film::SRC_REC709; p.halEnable = false; p.instanceSeed = 91; p.time = 5;
            p.grainStrength = 2.0f; p.grainSat = 0.0f; p.grainSize = sizes[k];
            film::renderFrame(p, flat.data(), o.data(), GW, GH);
            double m = 0; const size_t n = (size_t)GW * GH;
            for (size_t i = 0; i < n; ++i) m += o[4 * i + 1];
            m /= n;
            double v = 0, c = 0; size_t cn = 0;
            for (int y = 0; y < GH; ++y)
                for (int x = 0; x < GW; ++x) {
                    double a = o[4 * ((size_t)y * GW + x) + 1] - m; v += a * a;
                    if (x + 1 < GW) { c += a * (o[4 * ((size_t)y * GW + x + 1) + 1] - m); ++cn; }
                }
            corr[k] = (c / cn) / (v / n); sd[k] = std::sqrt(v / n);
        }
        for (int k = 1; k < 5; ++k) ok &= corr[k] > corr[k - 1] + 0.03;   // grows with every step, from the smallest Size
        for (int k = 1; k < 5; ++k) ok &= sd[k] > 0.7 * sd[1] && sd[k] < 1.3 * sd[1];   // strength stays about the same
        // out-of-range values equal the clamped ends
        film::Params a, b; a.mode = b.mode = film::MODE_HG_ONLY; a.srcSpace = b.srcSpace = film::SRC_REC709; a.halEnable = b.halEnable = false;
        a.instanceSeed = b.instanceSeed = 92; a.grainSize = 4.0f; b.grainSize = 9.0f;
        std::vector<float> oa((size_t)GW * GH * 4), ob((size_t)GW * GH * 4);
        film::renderFrame(a, flat.data(), oa.data(), GW, GH); film::renderFrame(b, flat.data(), ob.data(), GW, GH);
        ok &= oa == ob;
        std::printf("grain size: neighbour correlation %.2f / %.2f / %.2f / %.2f / %.2f for Size 0.25 / 1 / 2 / 3 / 4, noise sd %.3f / %.3f / %.3f / %.3f / %.3f %s\n",
                    corr[0], corr[1], corr[2], corr[3], corr[4], sd[0], sd[1], sd[2], sd[3], sd[4], ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // 10) halation is a tight glow around bright edges, clearly smaller than the bloom
    {
        const int HW = 960, HH = 540;
        std::vector<float> img((size_t)HW * HH * 4, 0.02f);
        for (size_t i = 0; i < (size_t)HW * HH; ++i) img[4 * i + 3] = 1.0f;
        for (int y = HH / 2 - 4; y < HH / 2 + 4; ++y) for (int x = HW / 2 - 4; x < HW / 2 + 4; ++x) { float* q = &img[4 * ((size_t)y * HW + x)]; q[0] = q[1] = q[2] = 1.0f; }
        auto base = [&](film::Params& p) { p.mode = film::MODE_HG_ONLY; p.srcSpace = film::SRC_REC709; p.grainEnable = false; p.halEnable = false; p.bloomEnable = false; };
        auto radius90 = [&](film::Params& p, const std::vector<float>& ref, double& total) {
            std::vector<float> o((size_t)HW * HH * 4);
            film::renderFrame(p, img.data(), o.data(), HW, HH);
            std::vector<std::pair<double, double>> v;     // (distance from the square, added light)
            total = 0;
            for (int y = 0; y < HH; ++y) for (int x = 0; x < HW; ++x) {
                const int dx = std::max(std::abs(x - HW / 2) - 4, 0), dy = std::max(std::abs(y - HH / 2) - 4, 0);
                if (dx == 0 && dy == 0) continue;
                const size_t k = 4 * ((size_t)y * HW + x);
                double a = (o[k] - ref[k]) + (o[k + 1] - ref[k + 1]) + (o[k + 2] - ref[k + 2]);
                if (a < 0) a = 0;
                v.push_back({std::sqrt((double)dx * dx + (double)dy * dy), a}); total += a;
            }
            std::sort(v.begin(), v.end());
            double acc = 0; for (auto& e : v) { acc += e.second; if (acc >= 0.9 * total) return e.first; }
            return 0.0;
        };
        film::Params p0; base(p0);
        std::vector<float> ref((size_t)HW * HH * 4); film::renderFrame(p0, img.data(), ref.data(), HW, HH);
        film::Params ph; base(ph); ph.halEnable = true;
        film::Params pb; base(pb); pb.bloomEnable = true;
        double th, tb; const double rh = radius90(ph, ref, th), rb = radius90(pb, ref, tb);
        const bool ok = th > 0 && tb > 0 && rh < 0.25 * rb;
        std::printf("halation vs bloom: 90%% of the added light within %.1f px (halation) / %.1f px (bloom) %s\n", rh, rb, ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // 11) default halation matches the look of DaVinci Resolve's Film Look Creator (calibrated on a Rec.709 frame, see
    //     docs/HALATION_CALIBRATION.md): bright yellow-orange glow right outside thin bright lines, nothing inside bright areas
    {
        const int HW = 1288, HH = 160;
        std::vector<float> img((size_t)HW * HH * 4, 0.03f);
        for (size_t i = 0; i < (size_t)HW * HH; ++i) img[4 * i + 3] = 1.0f;
        auto paint = [&](int x0, int x1, int y0, int y1) { for (int y = y0; y < y1; ++y) for (int x = x0; x < x1; ++x) { float* q = &img[4 * ((size_t)y * HW + x)]; q[0] = q[1] = q[2] = 0.92f; } };
        paint(300, 306, 0, HH);          // a 6 px bright line (like the jacket stripes)
        paint(800, 1000, 0, HH);         // a wide bright area
        film::Params off; off.mode = film::MODE_HG_ONLY; off.srcSpace = film::SRC_REC709; off.grainEnable = false; off.bloomEnable = false; off.halEnable = false;
        film::Params on = off; on.halEnable = true;
        std::vector<float> a((size_t)HW * HH * 4), b((size_t)HW * HH * 4);
        film::renderFrame(off, img.data(), a.data(), HW, HH); film::renderFrame(on, img.data(), b.data(), HW, HH);
        auto added = [&](int x, int c) { const size_t k = 4 * ((size_t)(HH / 2) * HW + x) + c; return (double)film::srcDecode(film::SRC_REC709, b[k]) - (double)film::srcDecode(film::SRC_REC709, a[k]); };
        const double r2 = added(308, 0), g2 = added(308, 1), b2 = added(308, 2), r12 = added(317, 0), inside = added(900, 0), wideEdge = added(1002, 0);
        bool ok = r2 > 0.05 && r2 < 0.25 && g2 / r2 > 0.3 && g2 / r2 < 0.6 && std::fabs(b2) < 0.002 && r12 < 0.2 * r2 && std::fabs(inside) < 0.002 && wideEdge > 0.03;
        std::printf("halation default: 2 px beside a thin line adds R %.3f (G/R %.2f, B %.4f), 12 px away %.3f, inside a wide bright area %.4f, beside it %.3f %s\n",
                    r2, g2 / r2, b2, r12, inside, wideEdge, ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // 12) menu layout (Halation / Grain / Dust) and what the new controls mean for the engine
    {
        auto def = [&](const char* n) -> const film::ParamDef* { for (size_t i = 0; i < film::kNumDefs; ++i) if (!std::strcmp(film::kDefs[i].name, n)) return &film::kDefs[i]; return nullptr; };
        auto optCount = [&](const char* n) { const film::ParamDef* d = def(n); int c = d && d->opts ? 1 : 0; if (d && d->opts) for (const char* q = d->opts; *q; ++q) c += *q == '|'; return c; };
        auto groupOf = [&](const char* n) { const film::ParamDef* d = def(n); return d ? d->group : nullptr; };
        auto parentOf = [&](const char* g) -> const char* { for (const film::GroupDef& gd : film::kGroups) if (!std::strcmp(gd.id, g)) return gd.parent; return nullptr; };
        bool ok = true;
        // every group exists, a sub-group's parent is defined before it, and every parameter's group exists
        for (size_t i = 0; i < sizeof(film::kGroups) / sizeof(film::kGroups[0]); ++i) {
            const char* par = film::kGroups[i].parent; if (!par) continue;
            bool before = false; for (size_t j = 0; j < i; ++j) before |= !std::strcmp(film::kGroups[j].id, par);
            ok &= before;
        }
        for (size_t i = 0; i < film::kNumDefs; ++i) if (film::kDefs[i].group) { bool f = false; for (const film::GroupDef& gd : film::kGroups) f |= !std::strcmp(gd.id, film::kDefs[i].group); ok &= f; }
        ok &= !std::strcmp(groupOf("halSat"), "grpHalColor") && !std::strcmp(parentOf("grpHalColor"), "grpHalation");
        ok &= !std::strcmp(groupOf("dustEnable"), "grpDust") && !std::strcmp(parentOf("grpDust"), "grpGrain");
        ok &= optCount("grainIso") == 3 && optCount("grainBbStyle") == 10 && optCount("grainHgStyle") == 13 && optCount("dustLevel") == 6 && optCount("halGauge") == 5 && optCount("grainGauge") == 5 && optCount("bloomGauge") == 5 && optCount("damageGauge") == 5;
        // the menus have one parameter each: no hidden "(old)" duplicates are left
        for (size_t i = 0; i < film::kNumDefs; ++i) ok &= !std::strstr(film::kDefs[i].label, "(old)");
        for (const char* n : {"srcSpace", "negStock", "grainStyle", "grainType", "grainFormat", "dustStyle", "halSharp", "grainSoft", "grainSat", "gSh", "gMid", "gHi"}) ok &= !def(n);
        for (const char* n : {"halSharpness", "grainIso", "grainGauge", "grainBbStyle", "grainHgStyle", "grainShadows", "grainMidtones", "grainHighlights", "grainSoftness", "grainSaturation", "grainRoughness", "grainToneStyle", "granuleBright", "granuleDark", "dustEnable", "dustLevel", "dustDarkMix", "srcMenu", "stockMenu"}) ok &= def(n) != nullptr;
        // the table defaults give the same engine settings as before the menus were reorganised (the look does not change)
        film::Params D = film::paramsFrom(
            [&](const char* n) { const film::ParamDef* d = def(n); return d ? d->def : 0.0; },
            [&](const char* n) { const film::ParamDef* d = def(n); return d ? d->def != 0 : false; },
            [&](const char* n) { const film::ParamDef* d = def(n); return d ? (int)d->def : 0; }, 0.0, 1u);
        ok &= std::fabs(D.halSharp - 0.82f) < 1e-6f && std::fabs(D.grainSoft - 0.5f) < 1e-6f && std::fabs(D.grainSat - 0.5f) < 1e-6f;
        ok &= std::fabs(D.gSh - 1.0f) < 1e-6f && std::fabs(D.gMid - 1.0f) < 1e-6f && std::fabs(D.gHi - 0.8f) < 1e-6f;
        ok &= D.grainGauge == 2 && D.grainIso == 1 && D.dustStyle == 0 && D.halGauge == 2;
        // the Bleach Bypass stock (and only it) uses the Bleach Bypass Style menu: 10% .. Full -> grainBleach 0.1 .. 1
        ok &= !std::strcmp(film::kStocks[film::kStockBleachBypass].name, "Bleach Bypass") && D.grainBleach == 0.0f;
        // Halation & Grain Only: its own menu, 50D / 250D / 500T (no bleach grain) or Bleach Bypass 10% .. Full, whatever the stock
        ok &= (int)def("grainHgStyle")->def == D.grainIso;
        for (int h = 0; h < 13; ++h) for (int st : {0, film::kStockBleachBypass}) for (int md : {(int)film::MODE_FULL, (int)film::MODE_HG_ONLY}) {
            film::Params q = film::paramsFrom(
                [&](const char* n) { const film::ParamDef* d = def(n); return d ? d->def : 0.0; },
                [&](const char* n) { const film::ParamDef* d = def(n); return d ? d->def != 0 : false; },
                [&](const char* n) { if (!std::strcmp(n, "stockMenu")) return film::engineToMenu(film::kStockMenuOrder, film::kStockMenuCount, st); if (!std::strcmp(n, "mode")) return md; if (!std::strcmp(n, "grainHgStyle")) return h;
                                     const film::ParamDef* d = def(n); return d ? (int)d->def : 0; }, 0.0, 1u);
            const float want = md == film::MODE_HG_ONLY ? (h >= 3 ? 0.1f * (h - 2) : 0.0f) : (st == film::kStockBleachBypass ? 0.3f : 0.0f);
            ok &= std::fabs(q.grainBleach - want) < 1e-6f;
        }
        for (int bbs = 0; bbs < 10; ++bbs) for (int st : {0, film::kStockBleachBypass, 16}) for (int md : {(int)film::MODE_FULL, (int)film::MODE_HG_ONLY}) {
            film::Params q = film::paramsFrom(
                [&](const char* n) { const film::ParamDef* d = def(n); return d ? d->def : 0.0; },
                [&](const char* n) { const film::ParamDef* d = def(n); return d ? d->def != 0 : false; },
                [&](const char* n) { if (!std::strcmp(n, "stockMenu")) return film::engineToMenu(film::kStockMenuOrder, film::kStockMenuCount, st); if (!std::strcmp(n, "mode")) return md; if (!std::strcmp(n, "grainBbStyle")) return bbs;
                                     const film::ParamDef* d = def(n); return d ? (int)d->def : 0; }, 0.0, 1u);
            const float want = st == film::kStockBleachBypass && md == film::MODE_FULL ? 0.1f * (bbs + 1) : 0.0f;
            ok &= std::fabs(q.grainBleach - want) < 1e-6f;
        }
        ok &= film::dustStyleFrom(false, 3) == 0 && film::dustStyleFrom(true, 0) == 6 && film::dustStyleFrom(true, 1) == 1 && film::dustStyleFrom(true, 5) == 5;
        ok &= !std::strncmp(def("dustLevel")->opts, "Minimum|Very Light|", 19) && def("dustLevel")->def == 3;   // Normal stays the default
        // new slider ends map to the old ranges
        film::Params lo = film::paramsFrom(
            [&](const char* n) { const std::string k(n); if (k == "grainShadows" || k == "grainSoftness" || k == "grainSaturation" || k == "halSharpness" || k == "grainHighlights") return -1.0; const film::ParamDef* d = def(n); return d ? d->def : 0.0; },
            [&](const char*) { return false; }, [&](const char*) { return 0; }, 0.0, 1u);
        ok &= lo.gSh == 0.0f && lo.gHi == 0.0f && lo.grainSoft == 0.0f && lo.grainSat == 0.0f && std::fabs(lo.halSharp - 0.32f) < 1e-6f;
        // dust: Very Heavy (5) puts more dust on the frame than Heavy (4)
        film::Params d4; d4.dustStyle = 4; film::Params d5; d5.dustStyle = 5;
        std::vector<film::DustParticle> a4, a5; film::damageParticles(d4, 1920, 1080, 1.0f, a4); film::damageParticles(d5, 1920, 1080, 1.0f, a5);
        ok &= a5.size() > a4.size() * 2;
        // dust: Minimum (6) is about half of Very Light (1), averaged over many frames, with Very Light's particle sizes
        {
            size_t n1 = 0, n6 = 0; float r6 = 0;
            for (int f = 0; f < 400; ++f) {
                film::Params v1; v1.dustStyle = 1; v1.time = (float)f; film::Params v6 = v1; v6.dustStyle = 6;
                std::vector<film::DustParticle> q1, q6; film::damageParticles(v1, 3840, 2160, 1.0f, q1); film::damageParticles(v6, 3840, 2160, 1.0f, q6);
                n1 += q1.size(); n6 += q6.size();
                for (const auto& q : q6) r6 = std::max(r6, q.rad);
            }
            const double ratio = (double)n6 / (double)n1;
            ok &= ratio > 0.4 && ratio < 0.6 && r6 <= 0.8f * 1.0f + 1e-4f;
            std::printf("dust Minimum: %zu vs Very Light %zu particles over 400 frames (ratio %.2f), max radius %.2f\n", n6, n1, ratio, r6);
        }
        // Looks: none turns dust on (1.4.2), and every Look says so itself (Dust Enabled off)
        {
            bool lk = true;
            for (int l = 1; l < film::kNumLooks; ++l) {
                int found = 0, on = 0;
                for (const film::LookSet* q = film::kLooks[l]; q->name; ++q) if (!std::strcmp(q->name, "dustEnable")) { ++found; on |= q->v != 0; }
                lk &= found == 1 && !on;
            }
            ok &= lk;
            std::printf("no Look turns dust on %s\n", lk ? "OK" : "FAIL");
        }
        std::printf("menu layout: Halation > Color, Grain > Dust, no duplicate old parameters, defaults unchanged, Style menus, Very Heavy dust (%zu vs %zu particles) %s\n", a5.size(), a4.size(), ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // 13) full-frame 35 (Super 35 -> full-frame 35 -> 65mm): finer grain, smaller halation / bloom / damage than Super 35, larger than 65mm
    {
        const film::Gauge& s35 = film::kGauge[2]; const film::Gauge& ff = film::kGauge[3]; const film::Gauge& g65 = film::kGauge[4];
        bool ok = film::kNumGauges == 5;
        ok &= s35.halRadiusFrac > ff.halRadiusFrac && ff.halRadiusFrac > g65.halRadiusFrac;
        ok &= s35.grainSize > ff.grainSize && ff.grainSize > g65.grainSize && s35.grainAmp > ff.grainAmp && ff.grainAmp > g65.grainAmp;
        ok &= film::kBloom[2].radiusFrac > film::kBloom[3].radiusFrac && film::kBloom[3].radiusFrac > film::kBloom[4].radiusFrac;
        ok &= film::kDamage[2].freq > film::kDamage[3].freq && film::kDamage[3].freq > film::kDamage[4].freq;
        // the Look preset "Full Frame 35" is the last entry of the Look menu and uses the new format
        ok &= film::kNumLooks == 24;
        bool hg = false, gg = false; for (const film::LookSet* q = film::kLooks[15]; q->name; ++q) { hg |= !std::strcmp(q->name, "halGauge") && q->v == 3; gg |= !std::strcmp(q->name, "grainGauge") && q->v == 3; }
        ok &= hg && gg;
        // grain: finer than Super 35 (same Size slider), measured as the neighbour-pixel correlation on a flat frame
        auto corr = [&](int gauge) {
            const int GW = 1920, GH = 96; std::vector<float> flat((size_t)GW * GH * 4, 0.4f), o((size_t)GW * GH * 4);
            for (size_t i = 0; i < (size_t)GW * GH; ++i) flat[4 * i + 3] = 1.0f;
            film::Params p; p.mode = film::MODE_HG_ONLY; p.srcSpace = film::SRC_REC709; p.halEnable = false; p.instanceSeed = 91; p.time = 5;
            p.grainStrength = 2.0f; p.grainSat = 0.0f; p.grainGauge = gauge; p.grainSize = 3.0f;
            film::renderFrame(p, flat.data(), o.data(), GW, GH);
            double m = 0, v = 0, c = 0; const size_t n = (size_t)GW * GH; size_t cn = 0;
            for (size_t i = 0; i < n; ++i) m += o[4 * i + 1];
            m /= n;
            for (int y = 0; y < GH; ++y) for (int x = 0; x < GW; ++x) { double a = o[4 * ((size_t)y * GW + x) + 1] - m; v += a * a; if (x + 1 < GW) { c += a * (o[4 * ((size_t)y * GW + x + 1) + 1] - m); ++cn; } }
            return (c / cn) / (v / n); };
        const double c35 = corr(2), cff = corr(3), c65 = corr(4);
        ok &= c35 > cff && cff > c65;
        std::printf("full-frame 35: grain neighbour correlation Super 35 %.2f > full-frame 35 %.2f > 65mm %.2f, smaller halation / bloom / damage, Look preset %s\n", c35, cff, c65, ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // 14) grain Softness moves the grain smoothly (it used to jump in 3 steps because the blur radius was a whole number, and did
    //     nothing at all on HD frames), and its default 0.5 is unchanged
    {
        auto corr = [&](int GW, float soft) {
            const int GH = 64; std::vector<float> flat((size_t)GW * GH * 4, 0.4f), o((size_t)GW * GH * 4);
            for (size_t i = 0; i < (size_t)GW * GH; ++i) flat[4 * i + 3] = 1.0f;
            film::Params p; p.mode = film::MODE_HG_ONLY; p.srcSpace = film::SRC_REC709; p.halEnable = false; p.instanceSeed = 91; p.time = 5;
            p.grainStrength = 2.0f; p.grainSat = 0.0f; p.grainSoft = soft;
            film::renderFrame(p, flat.data(), o.data(), GW, GH);
            double m = 0, v = 0, c = 0; const size_t n = (size_t)GW * GH; size_t cn = 0;
            for (size_t i = 0; i < n; ++i) m += o[4 * i + 1];
            m /= n;
            for (int y = 0; y < GH; ++y) for (int x = 0; x < GW; ++x) { double a = o[4 * ((size_t)y * GW + x) + 1] - m; v += a * a; if (x + 1 < GW) { c += a * (o[4 * ((size_t)y * GW + x + 1) + 1] - m); ++cn; } }
            return (c / cn) / (v / n); };
        bool ok = true; double hd[11], uhd[11];
        for (int k = 0; k <= 10; ++k) { hd[k] = corr(1920, k / 10.0f); uhd[k] = corr(3840, k / 10.0f); }
        for (int k = 0; k < 10; ++k) { ok &= hd[k + 1] > hd[k] + 0.002; ok &= uhd[k + 1] > uhd[k] + 0.002; }      // every step changes the grain
        ok &= hd[10] > hd[5] + 0.15;                                                                             // softer = clearly softer on HD (1.2.0: two-field luma grain, default already 0.45)
        std::printf("grain softness: HD neighbour correlation %.2f (0) / %.2f (0.5 default) / %.2f (1), 4K %.2f / %.2f / %.2f, every 0.1 step differs %s\n", hd[0], hd[5], hd[10], uhd[0], uhd[5], uhd[10], ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // 15) the four original looks: values inside the parameter ranges, every control they rely on is set, and they look different
    {
        auto def = [&](const char* n) -> const film::ParamDef* { for (size_t i = 0; i < film::kNumDefs; ++i) if (!std::strcmp(film::kDefs[i].name, n)) return &film::kDefs[i]; return nullptr; };
        bool ok = film::kNumLooks >= 24;
        for (int l = 16; l < 24; ++l) {
            int n = 0;
            for (const film::LookSet* q = film::kLooks[l]; q->name; ++q, ++n) {
                const film::ParamDef* d = def(film::lookParamName(q->name));
                if (!d) { ok = false; continue; }
                if (d->type == film::PT_D) ok &= q->v >= d->mn && q->v <= d->mx;
                else if (d->type == film::PT_C) { int cnt = 1; for (const char* c = d->opts; *c; ++c) cnt += *c == '|'; ok &= q->v >= 0 && q->v < cnt; }
            }
            ok &= n >= 40;       // complete: colour, glow, grain, damage, lab, split tone, acutance and print are all set
        }
        // render the same frame with each look: results are finite and clearly different from one another
        const int LW = 320, LH = 180;
        std::vector<float> src((size_t)LW * LH * 4);
        for (int y = 0; y < LH; ++y) for (int x = 0; x < LW; ++x) { float* q = &src[((size_t)y * LW + x) * 4]; const float v = 0.05f + 0.9f * (float)x / LW; q[0] = v; q[1] = v * (0.6f + 0.4f * (float)y / LH); q[2] = v * 0.5f; q[3] = 1.0f; }
        std::vector<std::vector<float>> outs;
        for (int l = 16; l < 24; ++l) {
            film::Params p = film::paramsFrom(
                [&](const char* n) { for (const film::LookSet* q = film::kLooks[l]; q->name; ++q) if (!std::strcmp(film::lookParamName(q->name), n)) return film::lookParamValue(q->name, q->v); const film::ParamDef* d = def(n); return d ? d->def : 0.0; },
                [&](const char* n) { for (const film::LookSet* q = film::kLooks[l]; q->name; ++q) if (!std::strcmp(film::lookParamName(q->name), n)) return film::lookParamValue(q->name, q->v) != 0; const film::ParamDef* d = def(n); return d ? d->def != 0 : false; },
                [&](const char* n) { for (const film::LookSet* q = film::kLooks[l]; q->name; ++q) if (!std::strcmp(film::lookParamName(q->name), n)) return (int)film::lookParamValue(q->name, q->v); const film::ParamDef* d = def(n); return d ? (int)d->def : 0; }, 0.0, 1u);
            p.srcSpace = film::SRC_REC709; p.instanceSeed = 7;
            std::vector<float> o((size_t)LW * LH * 4); film::renderFrame(p, src.data(), o.data(), LW, LH);
            for (float v : o) ok &= std::isfinite(v);
            outs.push_back(o);
        }
        for (size_t a = 0; a < outs.size(); ++a) for (size_t b2 = a + 1; b2 < outs.size(); ++b2) {
            double diff = 0; for (size_t i = 0; i < outs[a].size(); ++i) diff += std::fabs(outs[a][i] - outs[b2][i]);
            // 0.014: Neon Dusk vs Golden Haze measure 0.0149 with the Density grain (0.0156 with the Exposure grain, 0.0131
            // without grain): the closest pair, about as far apart as before
            ok &= diff / outs[a].size() > 0.014;
        }
        std::printf("original looks (Neon Dusk, Sun-Faded, Silver Ash, Golden Haze, Cold Steel, Pastel Pop, Clean White, Mint Pastel): complete, in range, finite and different from each other %s\n", ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // 16) "< Previous Look" / "Next Look >": steps through the menu, skips Custom, wraps around, visits every look once
    {
        bool ok = true; const int n = film::kNumLooks;
        ok &= film::nextLookIndex(0, 1, n) == 1 && film::nextLookIndex(0, -1, n) == n - 1;
        ok &= film::nextLookIndex(n - 1, 1, n) == 1 && film::nextLookIndex(1, -1, n) == n - 1;
        ok &= film::nextLookIndex(5, 1, n) == 6 && film::nextLookIndex(5, -1, n) == 4;
        std::vector<int> seen((size_t)n, 0); int idx = 1;
        for (int k = 0; k < n - 1; ++k) { ++seen[(size_t)idx]; idx = film::nextLookIndex(idx, 1, n); }
        ok &= idx == 1 && seen[0] == 0; for (int k = 1; k < n; ++k) ok &= seen[(size_t)k] == 1;
        for (int k = 1; k < n; ++k) ok &= film::nextLookIndex(film::nextLookIndex(k, 1, n), -1, n) == k;     // next then previous = same look
        std::printf("look buttons: next / previous wrap over %d looks, Custom skipped %s\n", n - 1, ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }

    // 17) LUT generator
    {
        bool ok = true;
        // (a) a setting that leaves colour alone gives the identity LUT, in .cube order (red fastest, then green, then blue)
        film::Params id; id.mode = film::MODE_HG_ONLY; id.srcSpace = film::SRC_REC709; id.display = film::DISP_REC709;
        std::vector<float> lut; const int N = 17;
        ok &= film::makeLut(id, N, lut) && lut.size() == (size_t)N * N * N * 3;
        double maxd = 0;
        for (int b = 0; b < N; ++b) for (int g = 0; g < N; ++g) for (int r = 0; r < N; ++r) {
            const size_t k = (((size_t)b * N + g) * N + r) * 3;
            maxd = std::max(maxd, std::max(std::fabs(lut[k] - (double)r / (N - 1)), std::max(std::fabs(lut[k + 1] - (double)g / (N - 1)), std::fabs(lut[k + 2] - (double)b / (N - 1)))));
        }
        ok &= maxd < 2e-3;
        // (b) a real look: every LUT entry equals what the engine gives that colour (colour only)
        film::Params look; look.srcSpace = film::SRC_REC709; look.negStock = 2; look.labContrast = 0.3f; look.richness = 0.2f; look.camTemp = 300.0f;
        look.splitIntensity = 0.4f; look.printStyle = 2; look.halEnable = true; look.grainEnable = true; look.bloomEnable = true; look.dustStyle = 2;
        std::vector<float> l2; ok &= film::makeLut(look, N, l2);
        const int pts[6][3] = {{0, 0, 0}, {16, 16, 16}, {3, 9, 14}, {12, 2, 7}, {8, 8, 8}, {16, 0, 5}};
        double maxe = 0;
        for (const auto& q : pts) {
            float px[16]; for (int i = 0; i < 4; ++i) { px[4 * i] = (float)q[0] / (N - 1); px[4 * i + 1] = (float)q[1] / (N - 1); px[4 * i + 2] = (float)q[2] / (N - 1); px[4 * i + 3] = 1.0f; }
            float out[16]; film::renderFrame(film::lutParams(look), px, out, 2, 2);
            const size_t k = (((size_t)q[2] * N + q[1]) * N + q[0]) * 3;
            for (int c = 0; c < 3; ++c) maxe = std::max(maxe, (double)std::fabs(l2[k + c] - std::min(1.0f, std::max(0.0f, out[c]))));
        }
        ok &= maxe < 1e-4;
        ok &= l2 != lut;                                                                         // the look changes colour
        // (c) the spatial effects are not in the LUT: with or without them the LUT is the same
        film::Params plain = look; plain.halEnable = false; plain.grainEnable = false; plain.bloomEnable = false; plain.dustStyle = 0; plain.hairStyle = 0; plain.weaveStyle = 0; plain.fineDetail = 0;
        std::vector<float> l3; ok &= film::makeLut(plain, N, l3) && l3 == l2;
        // (d) the .cube text: header, N^3 lines, values 0..1, and it reads back
        const std::string txt = film::cubeText(l2, N, "test");
        ok &= txt.find("LUT_3D_SIZE 17") != std::string::npos && txt.find("TITLE \"test\"") != std::string::npos && txt.find("DOMAIN_MAX 1.0 1.0 1.0") != std::string::npos;
        size_t lines = 0; const size_t dataStart = txt.find("DOMAIN_MAX"); size_t pos = txt.find('\n', dataStart) + 1; bool range = true;
        while (pos < txt.size()) { const size_t e = txt.find('\n', pos); float a, b, c; if (std::sscanf(txt.c_str() + pos, "%f %f %f", &a, &b, &c) == 3) { ++lines; range &= a >= 0 && a <= 1 && b >= 0 && b <= 1 && c >= 0 && c <= 1; } pos = e == std::string::npos ? txt.size() : e + 1; }
        ok &= lines == (size_t)N * N * N && range;
        // (e) writing the file, and the three sizes
        const std::string path = "openfilm_test_lut.cube";      // in the working folder: works on Windows too (there is no /tmp)
        ok &= film::writeTextFile(path, txt); { FILE* f = std::fopen(path.c_str(), "rb"); ok &= f != nullptr; if (f) { std::fseek(f, 0, SEEK_END); ok &= (size_t)std::ftell(f) == txt.size(); std::fclose(f); } std::remove(path.c_str()); }
        ok &= !film::writeTextFile("/nonexistent_folder_xyz/x.cube", txt);
        ok &= film::lutSizeFromIndex(0) == 17 && film::lutSizeFromIndex(1) == 33 && film::lutSizeFromIndex(2) == 65;
        std::vector<float> big; ok &= film::makeLut(look, 65, big) && big.size() == (size_t)65 * 65 * 65 * 3;
        std::printf("LUT generator: identity in .cube order (max error %.1e), matches the engine (max error %.1e), no spatial effects, .cube text and 65^3 size %s\n", maxd, maxe, ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // Physical Film Engine: density increases with scene exposure, print reverses negative polarity, and controls remain finite.
    {
        bool ok = true;
        film::Params p; p.engineMode = 1; p.negStock = 0; p.physicalPrintStock = 0;
        float shadow[3] = {0.02f,0.02f,0.02f}, mid[3] = {0.18f,0.18f,0.18f}, high[3] = {1.0f,1.0f,1.0f};
        film::physicalExposeNegative(p, film::kStocks[0], shadow); film::physicalExposeNegative(p, film::kStocks[0], mid); film::physicalExposeNegative(p, film::kStocks[0], high);
        for (int c=0;c<3;++c) ok &= shadow[c] > mid[c] && mid[c] > high[c] && shadow[c] > 0.0f && high[c] > 0.0f;
        film::physicalPrintNegative(p, shadow); film::physicalPrintNegative(p, mid); film::physicalPrintNegative(p, high);
        for (int c=0;c<3;++c) ok &= shadow[c] < mid[c] && mid[c] < high[c] && std::isfinite(shadow[c]) && std::isfinite(high[c]);
        for (int stock=0; stock<film::kNumStocks; ++stock) {
            p.negStock = stock;
            float q[3] = {0.18f,0.18f,0.18f}; film::physicalExposeNegative(p, film::kStocks[stock], q); film::physicalPrintNegative(p,q);
            for(int c=0;c<3;++c) ok &= std::isfinite(q[c]) && q[c] >= 0.0f;
        }
        // Full render integration: scene-linear neutral ramp must stay ordered after negative + print + display.
        film::Params rp; rp.engineMode = 1; rp.srcSpace = 15; rp.mode = film::MODE_FULL;
        rp.halEnable = false; rp.grainEnable = false; rp.bloomEnable = false; rp.dustStyle = 0;
        const float srcRamp[12] = {0.02f,0.02f,0.02f,1.0f, 0.18f,0.18f,0.18f,1.0f, 1.0f,1.0f,1.0f,1.0f};
        float dstRamp[12] = {}; film::renderFrame(rp, srcRamp, dstRamp, 3, 1);
        ok &= dstRamp[0] < dstRamp[4] && dstRamp[4] < dstRamp[8];
        ok &= dstRamp[3] == 1.0f && dstRamp[7] == 1.0f && dstRamp[11] == 1.0f;
        std::printf("Physical density pipeline: negative polarity, positive print polarity, profile bounds and full-render integration %s\n", ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // Physical Film Engine (1.3.2): tone and display anchors, scan polarity, two-node workflow, printer lights, dust and grain
    {
        bool ok = true;
        const int W = 13;
        auto ramp = [&](film::Params p, std::vector<float>& o) {       // grey ramp -6 .. +6 stops around 18% (scene linear)
            std::vector<float> src((size_t)W * 4); o.assign((size_t)W * 4, 0.0f);
            for (int x = 0; x < W; ++x) { for (int k = 0; k < 3; ++k) src[4 * x + k] = 0.18f * std::exp2((float)(x - 6)); src[4 * x + 3] = 1.0f; }
            film::renderFrame(p, src.data(), o.data(), W, 1);
        };
        film::Params p; p.engineMode = 1; p.srcSpace = film::SRC_LINEAR709; p.negStock = 0; p.grainEnable = false; p.halEnable = false; p.dustStyle = 0;
        std::vector<float> o, l; ramp(p, o);
        film::Params lp = p; lp.engineMode = 0; ramp(lp, l);
        // 2383: grey near the Look-based grey and neutral, dense blacks, bright whites (display code values)
        ok &= std::fabs(o[4 * 6 + 1] - l[4 * 6 + 1]) < 0.03f && std::fabs(o[4 * 6] - o[4 * 6 + 1]) < 0.005f && std::fabs(o[4 * 6 + 2] - o[4 * 6 + 1]) < 0.005f;
        ok &= o[1] < 0.09f && o[4 * 12 + 1] > 0.9f;     // 1.4.0: Kodak 2383 from its datasheet (black at -6 stops ~0.075)
        for (int x = 1; x < W; ++x) ok &= o[4 * x + 1] > o[4 * (x - 1) + 1];
        std::printf("  physical 2383: -6 %.3f, grey %.3f %.3f %.3f (Look-based %.3f), +6 %.3f\n", o[1], o[24], o[25], o[26], l[25], o[4 * 12 + 1]);
        // neutral positive scan: a positive image, the reference negative's grey back at 18% (display code 0.18^(1/2.4))
        film::Params sp = p; sp.physicalPrintStock = 1; ramp(sp, o);
        for (int x = 1; x < W; ++x) ok &= o[4 * x + 1] > o[4 * (x - 1) + 1];
        ok &= std::fabs(o[4 * 6 + 1] - std::pow(0.18f, 1.0f / 2.4f)) < 0.01f;
        // Negative mode: a positive scan in DaVinci Intermediate; Print mode reads it back: Negative -> Print equals Full
        film::Params np = p; np.mode = film::MODE_NEG_ONLY; ramp(np, o);
        for (int x = 1; x < W; ++x) ok &= o[4 * x + 1] > o[4 * (x - 1) + 1];
        {
            const int w = 96, h = 54;
            std::vector<float> src((size_t)w * h * 4), full(src.size()), neg(src.size()), two(src.size());
            for (int i = 0; i < w * h; ++i) { const int x = i % w, y = i / w; src[4 * i] = 0.004f * std::exp2(x * 0.11f); src[4 * i + 1] = 0.01f * std::exp2(y * 0.15f); src[4 * i + 2] = 0.05f + 0.002f * (x + y); src[4 * i + 3] = 1.0f; }
            for (int s = 0; s < 2; ++s) {
                film::Params a = p; a.negStock = 66; a.physicalPrintStock = s; a.pLight[0] = 4; a.physicalPrintExposure = 0.3f; a.physicalPrintContrast = 1.2f;
                film::renderFrame(a, src.data(), full.data(), w, h);
                film::Params n = a; n.mode = film::MODE_NEG_ONLY; film::renderFrame(n, src.data(), neg.data(), w, h);
                film::Params q = a; q.mode = film::MODE_PRINT_ONLY; film::renderFrame(q, neg.data(), two.data(), w, h);
                double md = 0; for (size_t i = 0; i < full.size(); ++i) if (i % 4 != 3) md = std::max(md, (double)std::fabs(full[i] - two[i]));
                ok &= md < 1e-3;
                std::printf("  physical Negative -> Print equals Full (%s): max diff %.2e\n", s ? "scan" : "2383", md);
            }
        }
        // printer lights: the same direction as in the Look-based engine, with Invert Lights on and off
        for (int inv = 0; inv < 2; ++inv) {
            film::Params a = p; a.printerInvert = inv != 0; film::Params b = a; b.pLight[0] = 5.0f;
            film::Params la = a, lb = b; la.engineMode = lb.engineMode = 0;
            std::vector<float> oa, ob, ola, olb; ramp(a, oa); ramp(b, ob); ramp(la, ola); ramp(lb, olb);
            ok &= (ob[24] - oa[24]) * (olb[24] - ola[24]) > 0.0f;
        }
        // dust: specks brighten / darken the picture as in the Look-based engine (they act on the exposure, not the negative)
        {
            const int w = 640, h = 360;
            std::vector<float> src((size_t)w * h * 4, 0.18f), a(src.size()), b(src.size()), c(src.size()), d(src.size());
            for (int i = 0; i < w * h; ++i) src[4 * i + 3] = 1.0f;
            film::Params q = p; q.dustStyle = 5; q.hairStyle = 3; q.time = 3; q.instanceSeed = 4;
            film::Params q0 = q; q0.dustStrength = 0.0f;
            film::renderFrame(q, src.data(), a.data(), w, h); film::renderFrame(q0, src.data(), b.data(), w, h);
            film::Params lq = q, lq0 = q0; lq.engineMode = lq0.engineMode = 0;
            film::renderFrame(lq, src.data(), c.data(), w, h); film::renderFrame(lq0, src.data(), d.data(), w, h);
            int agree = 0, disagree = 0;
            for (int i = 0; i < w * h; ++i) {
                const float dl = c[4 * i + 1] - d[4 * i + 1], dp = a[4 * i + 1] - b[4 * i + 1];
                if (std::fabs(dl) > 0.01f) { if (dl * dp > 0.0f) ++agree; else ++disagree; }
            }
            ok &= agree > 20 && disagree == 0;
            std::printf("  physical dust: %d speck pixels with the Look-based polarity, %d opposite\n", agree, disagree);
        }
        // grain: no exposure shift at grey (it acts on the exposure, with the linear mean kept)
        {
            const int w = 256, h = 144;
            std::vector<float> src((size_t)w * h * 4, 0.18f), a(src.size()), b(src.size());
            for (int i = 0; i < w * h; ++i) src[4 * i + 3] = 1.0f;
            film::Params g = p; g.grainEnable = true; g.grainStrength = 1.5f; g.instanceSeed = 3; g.time = 2;
            film::Params g0 = g; g0.grainEnable = false;
            film::renderFrame(g, src.data(), a.data(), w, h); film::renderFrame(g0, src.data(), b.data(), w, h);
            double ma = 0, mb = 0; for (int i = 0; i < w * h; ++i) { ma += std::pow((double)a[4 * i + 1], 2.4); mb += std::pow((double)b[4 * i + 1], 2.4); }
            const double st = std::log2(ma / mb);
            ok &= std::fabs(st) < 0.05;
            std::printf("  physical grain at grey: displayed light %+.3f stop\n", st);
        }
        std::printf("Physical density (1.3.2): 2383 anchors, scan polarity, Negative -> Print, printer lights, dust, grain %s\n", ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // after 1.5.0: low-light tone and colour on Kodak 2383. The print's dyes are scaled to END (equal END 1.0 = a visual neutral of
    // 1.0), colour negatives' red / blue printing densities keep their grey scale neutral, and the Look-based reference
    // negative has a toe (it was clipped 2.9 stops under the grey: one flat black).
    {
        bool ok = true;
        const int W = 41;                                            // -10 .. +0 stops in quarter stops, then +1 .. +4
        auto ramp = [&](film::Params p, std::vector<float>& o) {
            std::vector<float> src((size_t)W * 4); o.assign((size_t)W * 4, 0.0f);
            for (int x = 0; x < W; ++x) { for (int k = 0; k < 3; ++k) src[4 * x + k] = 0.18f * std::exp2(-10.0f + 0.25f * (float)x); src[4 * x + 3] = 1.0f; }
            film::renderFrame(p, src.data(), o.data(), W, 1);
        };
        film::Params p; p.engineMode = 1; p.srcSpace = film::SRC_LINEAR709; p.grainEnable = false; p.halEnable = false; p.dustStyle = 0;
        p.physicalMtf = 0;
        static const int stocks[] = {14, 15, 16, 45, 8, 26};         // Vision3 50D / 250D / 500T / 200T, Portra 400, Eterna 500T
        float worst = 0.0f, black = 0.0f;
        for (int s : stocks) {
            p.negStock = s; std::vector<float> o; ramp(p, o);
            for (int x = 12; x < W; ++x)                               // -7 stops .. grey: R / G and B / G in display light within 25 %
                for (int k = 0; k < 3; k += 2) worst = std::max(worst, std::fabs(std::pow(o[4 * x + k] / o[4 * x + 1], 2.4f) - 1.0f));
            if (s == 16) black = o[1];
        }
        ok &= worst < 0.25f && black < 0.045f;
        // Fujifilm 3513DI and Kodak Endura (Status A charts): the black a clear negative prints to is neutral (each was
        // strongly coloured: 3513DI red, R 6.8x G in display light; Endura purple). 3513DI: a clear negative does not quite reach
        // its D-max, where its curves differ: within 1/100 of the display range (it was 0.034 then)
        float worstBlack = 0.0f, black3513 = 0.0f;
        for (int pr : {4, 5}) {
            film::Params q = p; q.negStock = 16; q.physicalPrintStock = pr; std::vector<float> o; ramp(q, o);
            for (int k = 0; k < 3; k += 2) {
                if (pr == 4) black3513 = std::max(black3513, std::fabs(o[k] - o[1]));
                else worstBlack = std::max(worstBlack, std::fabs(std::pow(o[k] / o[1], 2.4f) - 1.0f));
            }
        }
        ok &= worstBlack < 0.2f && black3513 < 0.01f;
        film::Params lp = p; lp.engineMode = 0; lp.negStock = 0; lp.printSystem = 4; std::vector<float> l; ramp(lp, l);
        for (int x = 1; x < W; ++x) ok &= l[4 * x + 1] > l[4 * (x - 1) + 1];   // Look-based on 2383: rises all the way, no clip
        std::printf("Low-light 2383: neutral grey scale (worst channel ratio %.0f %%), 500T black %.3f, Look-based 2383 toe %.3f .. %.3f, "
                    "Endura black channel ratio %.0f %%, 3513DI black channels within %.4f %s\n", worst * 100.0f, black, l[1], l[4 * 28 + 1], worstBlack * 100.0f, black3513, ok ? "OK" : "FAIL");
        fails += ok ? 0 : 1;
    }
    // Status A charts read as dye amounts (after 1.5.0). Slides: the grey and the projector's white (clear base) are both neutral (the
    // base was tinted: Velvia 50 R +27 % of G, Ektachrome E100 B -16 %). 3513DI: its charted layers differ in shape (B has the softer
    // toe), so a grey scale keeps some crossover; the display channels stay within 0.045 of each other from -3 to +4 stops (was 0.064).
    {
        bool ok = true;
        float slideWhite = 0.0f, slideGrey = 0.0f, print3513 = 0.0f;
        auto pixel = [](int stock, int print, float stops, float* v) {
            film::Params p; p.engineMode = 1; p.negStock = stock; p.physicalPrintStock = print;
            const PhysPrint pp = physicalPrintSetup(p, film::kStocks[stock]);
            PhysNeg n = physicalNegSetup(p, film::kStocks[stock]); physicalNegSetupGrey(n);
            for (int c = 0; c < 3; ++c) v[c] = 0.18f * std::exp2(stops);
            physicalNegLayers(n, v); physicalNegFinish(n, v); physicalPrintDensity(pp, v);
        };
        auto cast = [](const float* v) {               // largest of R / G, B / G in display light against 1
            return std::max(std::fabs(std::pow(v[0] / v[1], 2.4f) - 1.0f), std::fabs(std::pow(v[2] / v[1], 2.4f) - 1.0f));
        };
        for (int s = 0; s < film::kNumStocks; ++s) {
            const film::MeasuredStock* m = film::physicalMeasured(film::kStocks[s].name);
            if (!m || film::kStocks[s].mono) continue;
            float v[3];
            if (m->reversal) {
                pixel(s, 0, 8.0f, v); slideWhite = std::max(slideWhite, cast(v)); ok &= v[1] > 0.97f;
                pixel(s, 0, 0.0f, v); slideGrey = std::max(slideGrey, cast(v));
            } else {
                for (float x = -3.0f; x <= 4.0f; x += 0.25f) { pixel(s, 4, x, v); print3513 = std::max(print3513, std::max({v[0], v[1], v[2]}) - std::min({v[0], v[1], v[2]})); }
            }
        }
        ok &= slideWhite < 0.02f && slideGrey < 0.01f && print3513 < 0.045f;
        std::printf("Status A charts: slides white within %.1f %%, grey %.1f %%; colour negatives on 3513DI, grey scale channels within %.3f display code %s\n",
                    slideWhite * 100.0f, slideGrey * 100.0f, print3513, ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // Push / pull from the datasheets' own curves (after 1.5.0): the stocks with several development times charted use them at whole
    // stops, change without a jump in between and around 0, and more development never gives less density.
    {
        bool ok = true; int stocks = 0; float jump = 0.0f, off = 0.0f;
        for (int s = 0; s < film::kNumStocks; ++s) {
            const film::MeasuredStock* m = film::physicalMeasured(film::kStocks[s].name);
            const film::MeasuredPush* q = nullptr;
            for (int i = 0; m && i < film::kNumMeasuredPush; ++i) if (!std::strcmp(film::kMeasuredPush[i].source, m->source)) q = &film::kMeasuredPush[i];
            film::Params p; p.engineMode = 1; p.negStock = s;
            { p.pushPull = 1.0f; const PhysNeg n = physicalNegSetup(p, film::kStocks[s]); ok &= n.pushed == (q != nullptr); }
            if (!q) continue;
            ++stocks;
            for (int e = 0; e < 4; ++e) {
                static const float at[4] = {-2.0f, -1.0f, 1.0f, 2.0f};
                p.pushPull = at[e]; const PhysNeg n = physicalNegSetup(p, film::kStocks[s]);
                for (int c = 0; c < 3; ++c) for (int k = 0; k < film::kMeasNegN; ++k)
                    off = std::max(off, std::fabs(physicalNegCurve(n, c, film::kMeasNegX0 + film::kMeasNegDX * (float)k) - q->curve[e * q->channels + (q->channels == 3 ? c : 0)][k]));
            }
            float last[3] = {-1.0f, -1.0f, -1.0f};
            for (int i = -200; i <= 200; ++i) {
                p.pushPull = 0.01f * (float)i; const PhysNeg n = physicalNegSetup(p, film::kStocks[s]);
                for (int c = 0; c < 3; ++c) {
                    const float d = physicalNegCurve(n, c, 0.0f);
                    if (last[c] >= 0.0f) { ok &= d >= last[c] - 1e-5f; jump = std::max(jump, d - last[c]); }
                    last[c] = d;
                }
            }
        }
        ok &= stocks == film::kNumMeasuredPush && stocks == 7 && off < 1e-4f && jump < 0.005f;
        std::printf("Push / pull from datasheet curves: %d stocks, curves met within %.1e, largest step per 0.01 stop %.4f D %s\n", stocks, off, jump, ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // Physical Film Engine (1.4.0): push / pull, DIR couplers, bleach bypass, preflash
    {
        bool ok = true;
        const int W = 13;
        auto ramp = [&](film::Params p, std::vector<float>& o) {
            std::vector<float> src((size_t)W * 4); o.assign((size_t)W * 4, 0.0f);
            for (int x = 0; x < W; ++x) { for (int k = 0; k < 3; ++k) src[4 * x + k] = 0.18f * std::exp2((float)(x - 6)); src[4 * x + 3] = 1.0f; }
            film::renderFrame(p, src.data(), o.data(), W, 1);
        };
        auto patch = [&](film::Params p, float* o) { const float s[4] = {0.30f, 0.12f, 0.06f, 1.0f}; film::renderFrame(p, s, o, 1, 1); };
        film::Params b; b.engineMode = 1; b.srcSpace = film::SRC_LINEAR709; b.grainEnable = false; b.halEnable = false; b.dustStyle = 0; b.bloomEnable = false;
        std::vector<float> o0, o; float c0[4], c[4];
        ramp(b, o0); patch(b, c0);
        const float chroma0 = c0[0] - c0[2];
        auto grey = [](const std::vector<float>& v) { return v[4 * 6 + 1]; };
        auto slope = [](const std::vector<float>& v) { return v[4 * 7 + 1] - v[4 * 5 + 1]; };
        // DIR Couplers (more interimage) without diffusion: neutral tones unchanged, more saturation
        film::Params q = b; q.physicalDir = 1.0f; q.physicalDirSize = 0.0f; ramp(q, o); patch(q, c);
        double md = 0; for (size_t i = 0; i < o.size(); ++i) md = std::max(md, (double)std::fabs(o[i] - o0[i]));
        ok &= md < 1e-4 && c[0] - c[2] > chroma0 * 1.15f;
        std::printf("  DIR: grey ramp max change %.1e, chroma %.3f -> %.3f\n", md, chroma0, c[0] - c[2]);
        // negative bleach bypass: grey kept (timed), more contrast, less colour
        q = b; q.physicalNegBleach = 1.0f; ramp(q, o); patch(q, c);
        ok &= std::fabs(grey(o) - grey(o0)) < 0.005f && slope(o) > slope(o0) * 1.2f && c[0] - c[2] < chroma0 * 0.8f;
        std::printf("  negative bleach bypass: grey %.3f (%.3f), slope %.3f (%.3f), chroma %.3f (%.3f)\n", grey(o), grey(o0), slope(o), slope(o0), c[0] - c[2], chroma0);
        // print bleach bypass: grey kept, denser blacks, less colour
        q = b; q.physicalPrintBleach = 1.0f; ramp(q, o); patch(q, c);
        ok &= std::fabs(grey(o) - grey(o0)) < 0.005f && o[1] < o0[1] - 0.005f && o[4 * 4 + 1] < o0[4 * 4 + 1] && c[0] - c[2] < chroma0;
        std::printf("  print bleach bypass: grey %.3f, -6 %.3f (%.3f), chroma %.3f\n", grey(o), o[1], o0[1], c[0] - c[2]);
        // preflash: grey kept, highlights get density (darker, compressed)
        q = b; q.physicalPreflash = 5.0f; ramp(q, o);
        ok &= std::fabs(grey(o) - grey(o0)) < 0.005f && o[4 * 12 + 1] < o0[4 * 12 + 1] - 0.01f;
        std::printf("  preflash 5%%: grey %.3f, +6 %.3f (%.3f)\n", grey(o), o[4 * 12 + 1], o0[4 * 12 + 1]);
        // push / pull: more / less density and contrast for the same exposure
        q = b; q.pushPull = 1.0f; ramp(q, o);
        film::Params r = b; r.pushPull = -1.0f; std::vector<float> o2; ramp(r, o2);
        ok &= grey(o) > grey(o0) + 0.05f && grey(o2) < grey(o0) - 0.05f;
        std::printf("  push +1 grey %.3f, pull -1 grey %.3f\n", grey(o), grey(o2));
        // all of them: Negative -> Print still equals Full
        {
            const int w = 96, h = 54;
            std::vector<float> src((size_t)w * h * 4), full(src.size()), neg(src.size()), two(src.size());
            for (int i = 0; i < w * h; ++i) { const int x = i % w, y = i / w; src[4 * i] = 0.004f * std::exp2(x * 0.11f); src[4 * i + 1] = 0.01f * std::exp2(y * 0.15f); src[4 * i + 2] = 0.05f + 0.002f * (x + y); src[4 * i + 3] = 1.0f; }
            film::Params a = b; a.physicalDir = 0.7f; a.physicalDirSize = 60.0f; a.physicalNegBleach = 0.5f; a.physicalPreflash = 3.0f; a.physicalPrintBleach = 0.5f; a.pushPull = 0.5f;
            film::renderFrame(a, src.data(), full.data(), w, h);
            film::Params n = a; n.mode = film::MODE_NEG_ONLY; film::renderFrame(n, src.data(), neg.data(), w, h);
            film::Params p2 = a; p2.mode = film::MODE_PRINT_ONLY; film::renderFrame(p2, neg.data(), two.data(), w, h);
            double m = 0; for (size_t i = 0; i < full.size(); ++i) if (i % 4 != 3) m = std::max(m, (double)std::fabs(full[i] - two[i]));
            ok &= m < 1e-3;
            std::printf("  with all 1.4.0 effects: Negative -> Print equals Full, max diff %.2e\n", m);
        }
        std::printf("Physical density (1.4.0): DIR couplers, bleach bypass, preflash, push / pull %s\n", ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // Physical Film Engine (1.4.0): manufacturer datasheet profiles (FilmProfiles.h, generated by tools/filmdata)
    {
        bool ok = true;
        int measured = 0, reversal = 0, mono = 0;
        // the tables: every profile replaces an existing stock; curves monotonic; exposure matrices keep neutrals
        for (int i = 0; i < film::kNumMeasuredStocks; ++i) {
            const film::MeasuredStock& m = film::kMeasuredStocks[i];
            int si = -1; for (int s = 0; s < film::kNumStocks; ++s) if (!std::strcmp(film::kStocks[s].name, m.name)) si = s;
            ok &= si >= 0 && film::kMeasuredOf[si] == i;
            for (int c = 0; c < 3; ++c) {
                { float rs = 0.0f; for (int k = 0; k < 6; ++k) rs += m.rootPoly[c][k]; ok &= std::fabs(rs - 1.0f) < 1e-4f; }
                for (int k = 1; k < film::kMeasNegN; ++k) ok &= m.reversal ? m.curve[c][k] <= m.curve[c][k - 1] + 1e-4f : m.curve[c][k] >= m.curve[c][k - 1] - 1e-4f;
            }
            ok &= m.interimage >= 0.0f && m.interimage < 6.0f && (m.interimage > 0.0f) == (m.curve[0][40] != m.curve[1][40] || m.curve[0][40] != m.curve[2][40] || m.reversal);
        }
        for (int c = 0; c < 3; ++c) for (int k = 1; k < film::kMeasPrintN; ++k) ok &= film::kPrint2383.curve[c][k] >= film::kPrint2383.curve[c][k - 1] - 1e-4f;
        // per stock: the timed grey is neutral at the display grey; the ramp rises; the scan returns the grey to 18 %;
        // Negative -> Print equals Full
        const int W = 13;
        auto ramp = [&](film::Params p, std::vector<float>& o) {
            std::vector<float> src((size_t)W * 4); o.assign((size_t)W * 4, 0.0f);
            for (int x = 0; x < W; ++x) { for (int k = 0; k < 3; ++k) src[4 * x + k] = 0.18f * std::exp2((float)(x - 6)); src[4 * x + 3] = 1.0f; }
            film::renderFrame(p, src.data(), o.data(), W, 1);
        };
        double worstGrey = 0, worstScan = 0, worstTwo = 0;
        for (int s = 0; s < film::kNumStocks; ++s) {
            const film::MeasuredStock* m = film::physicalMeasured(film::kStocks[s].name);
            if (!m) continue;
            ++measured; reversal += m->reversal; mono += film::kStocks[s].mono;
            film::Params p; p.engineMode = 1; p.srcSpace = film::SRC_LINEAR709; p.negStock = s; p.grainEnable = false; p.halEnable = false; p.dustStyle = 0; p.bloomEnable = false;
            std::vector<float> o; ramp(p, o);
            for (int k = 0; k < 3; ++k) worstGrey = std::max(worstGrey, (double)std::fabs(o[4 * 6 + k] - film::kPhysGreyCode));
            // rising; a reversal stock reaches its clear base (D-min, flat) a few stops over the grey: there it may level off; so may
            // the first 2 stops of the ramp, where a chart is flat or not drawn (T-Max P3200, Fomapan 400: 5 stops under)
            for (int x = 1; x < W; ++x) ok &= ((m->reversal && x > 9) || x <= 2) ? o[4 * x + 1] >= o[4 * (x - 1) + 1] - 1e-5f : o[4 * x + 1] > o[4 * (x - 1) + 1];
            for (int x = 0; x < W; ++x) for (int k = 0; k < 3; ++k) ok &= o[4 * x + k] <= 1.0001f;
            ok &= o[1] < 0.15f && o[4 * 12 + 1] > 0.85f;
            film::Params sp = p; sp.physicalPrintStock = 1; ramp(sp, o);
            for (int k = 0; k < 3; ++k) worstScan = std::max(worstScan, (double)std::fabs(o[4 * 6 + k] - std::pow(0.18f, 1.0f / 2.4f)));
            // the scan follows the negative's density: flat where the curve is (a toe charted flat, Pro 400H 5 stops under)
            for (int x = 1; x < W; ++x) ok &= ((m->reversal && x > 9) || x <= 2) ? o[4 * x + 1] >= o[4 * (x - 1) + 1] - 1e-5f : o[4 * x + 1] > o[4 * (x - 1) + 1];
            const int w = 48, h = 27;
            std::vector<float> src((size_t)w * h * 4), full(src.size()), neg(src.size()), two(src.size());
            for (int i = 0; i < w * h; ++i) { const int x = i % w, y = i / w; src[4 * i] = 0.004f * std::exp2(x * 0.22f); src[4 * i + 1] = 0.01f * std::exp2(y * 0.3f); src[4 * i + 2] = 0.05f + 0.004f * (x + y); src[4 * i + 3] = 1.0f; }
            for (int ps = 0; ps < 2; ++ps) {
                film::Params a = p; a.physicalPrintStock = ps; a.pLight[0] = 3; a.physicalPrintContrast = 1.1f; a.physicalPreflash = 2.0f; a.physicalPrintBleach = 0.3f;
                film::renderFrame(a, src.data(), full.data(), w, h);
                film::Params n = a; n.mode = film::MODE_NEG_ONLY; film::renderFrame(n, src.data(), neg.data(), w, h);
                film::Params q = a; q.mode = film::MODE_PRINT_ONLY; film::renderFrame(q, neg.data(), two.data(), w, h);
                for (size_t i = 0; i < full.size(); ++i) if (i % 4 != 3) worstTwo = std::max(worstTwo, (double)std::fabs(full[i] - two[i]));
            }
        }
        ok &= worstGrey < 2e-3 && worstScan < 2e-3 && worstTwo < 2e-3 && measured == film::kNumMeasuredStocks && reversal >= 1 && mono >= 1;
        // stocks without a datasheet keep the preset translation
        { film::Params p; p.engineMode = 1; const film::PhysNeg n = film::physicalNegSetup(p, film::kStocks[0]); ok &= n.meas == nullptr; }
        std::printf("  datasheet profiles: %d stocks (%d reversal, %d black-and-white); timed grey off by %.1e, scan grey %.1e, Negative -> Print %.1e\n",
                    measured, reversal, mono, worstGrey, worstScan, worstTwo);
        std::printf("Physical density (1.4.1): datasheet stocks, Kodak 2383 print, tables %s\n", ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // Print / output options (Print > System and Physical > Print / Scan): Linear, Cineon Film Log, Kodak 2383 / Fujifilm 3513DI /
    // Kodak Endura Premier paper. The old menu entries keep their index and pictures (checked against main separately).
    {
        bool ok = true;
        for (int pi = 0; pi < film::kNumMeasuredPrints; ++pi)
            for (int c = 0; c < 3; ++c) for (int k = 1; k < film::kMeasPrintN; ++k)
                ok &= film::kMeasuredPrints[pi].curve[c][k] >= film::kMeasuredPrints[pi].curve[c][k - 1] - 1e-4f;
        ok &= film::kNumMeasuredPrints == 3 && film::kMeasPrintCount == 3;
        auto menu = [](const char* name) { for (size_t i = 0; i < film::kNumDefs; ++i) if (!std::strcmp(film::kDefs[i].name, name)) return std::string(film::kDefs[i].opts); return std::string(); };
        ok &= menu("printSystem").rfind("Cinema|Telecine|Linear|Cineon Film Log|Kodak 2383", 0) == 0;
        ok &= menu("physicalPrintStock").rfind("Kodak 2383 print (datasheet)|Neutral positive scan|Linear|Cineon Film Log|", 0) == 0;
        {   // both menus start on Kodak 2383 (Print > System default 4; Print / Scan default 0)
            int sysDef = -1, stockDef = -1;
            for (size_t i = 0; i < film::kNumDefs; ++i) {
                if (!std::strcmp(film::kDefs[i].name, "printSystem")) sysDef = (int)film::kDefs[i].def;
                if (!std::strcmp(film::kDefs[i].name, "physicalPrintStock")) stockDef = (int)film::kDefs[i].def;
            }
            ok &= sysDef == 4 && film::lookOutKind(sysDef) == film::LOOK_OUT_PRINT && film::lookPrintIndex(sysDef) == 0;
            ok &= stockDef == 0 && film::physicalOutKind(stockDef) == film::PHYS_OUT_PRINT && film::physicalPrintIndex(stockDef) == 0;
        }
        ok &= film::physicalOutKind(0) == film::PHYS_OUT_PRINT && film::physicalOutKind(1) == film::PHYS_OUT_SCAN && film::physicalOutKind(2) == film::PHYS_OUT_LINEAR &&
              film::physicalOutKind(3) == film::PHYS_OUT_CINEON && film::physicalOutKind(4) == film::PHYS_OUT_PRINT && film::physicalOutKind(5) == film::PHYS_OUT_PRINT;
        ok &= film::physicalPrintIndex(0) == 0 && film::physicalPrintIndex(4) == 1 && film::physicalPrintIndex(5) == 2;
        ok &= film::lookOutKind(0) == film::LOOK_OUT_CURVE && film::lookOutKind(1) == film::LOOK_OUT_CURVE && film::lookOutKind(2) == film::LOOK_OUT_LINEAR &&
              film::lookOutKind(3) == film::LOOK_OUT_CINEON && film::lookOutKind(4) == film::LOOK_OUT_PRINT && film::lookPrintIndex(6) == 2;
        const int W = 13;
        auto ramp = [&](film::Params p, std::vector<float>& o) {
            std::vector<float> src((size_t)W * 4); o.assign((size_t)W * 4, 0.0f);
            for (int x = 0; x < W; ++x) { for (int k = 0; k < 3; ++k) src[4 * x + k] = 0.18f * std::exp2((float)(x - 6)); src[4 * x + 3] = 1.0f; }
            film::renderFrame(p, src.data(), o.data(), W, 1);
        };
        double worstGrey = 0, worstLin = 0, worstCin = 0, worstTwo = 0, worstDisp = 0;
        const int w = 48, h = 27;
        std::vector<float> src((size_t)w * h * 4), full(src.size()), neg(src.size()), two(src.size()), alt(src.size());
        for (int i = 0; i < w * h; ++i) { const int x = i % w, y = i / w; src[4 * i] = 0.004f * std::exp2(x * 0.22f); src[4 * i + 1] = 0.01f * std::exp2(y * 0.3f); src[4 * i + 2] = 0.05f + 0.004f * (x + y); src[4 * i + 3] = 1.0f; }
        for (int s = 0; s < film::kNumStocks; ++s) {
            const film::MeasuredStock* m = film::physicalMeasured(film::kStocks[s].name);
            if (!m || m->reversal) continue;
            film::Params p; p.engineMode = 1; p.srcSpace = film::SRC_LINEAR709; p.negStock = s; p.grainEnable = false; p.halEnable = false; p.dustStyle = 0; p.bloomEnable = false;
            std::vector<float> o, sc;
            for (int ps : {4, 5}) {            // 3513DI / Endura: timed grey neutral at the display grey, ramp rising
                film::Params a = p; a.physicalPrintStock = ps; ramp(a, o);
                for (int k = 0; k < 3; ++k) worstGrey = std::max(worstGrey, (double)std::fabs(o[4 * 6 + k] - film::kPhysGreyCode));
                for (int x = 1; x < W; ++x) ok &= o[4 * x + 1] >= o[4 * (x - 1) + 1];
                ok &= o[1] < 0.15f && o[4 * 12 + 1] > 0.85f;
            }
            { film::Params a = p; a.physicalPrintStock = 1; ramp(a, sc); }
            { film::Params a = p; a.physicalPrintStock = 2; ramp(a, o);           // Linear = the scan without the display gamma
              for (int i = 0; i < 4 * W; ++i) if (i % 4 != 3) worstLin = std::max(worstLin, (double)std::fabs(std::pow(std::max(o[i], 0.0f), 1.0f / 2.4f) - sc[i]));
              for (int k = 0; k < 3; ++k) worstLin = std::max(worstLin, (double)std::fabs(o[4 * 6 + k] - 0.18f)); }
            { film::Params a = p; a.physicalPrintStock = 3; ramp(a, o);           // Cineon: grey at the Cineon curve's 0.18, rising
              for (int k = 0; k < 3; ++k) worstCin = std::max(worstCin, (double)std::fabs(o[4 * 6 + k] - film::lookCineonCode(0.18f)));
              for (int x = 1; x < W; ++x) ok &= x <= 2 ? o[4 * x + 1] >= o[4 * (x - 1) + 1] : o[4 * x + 1] > o[4 * (x - 1) + 1]; }   // (x <= 2: a flat toe)
            for (int ps : {2, 3, 4, 5}) {      // Negative -> Print equals Full
                film::Params a = p; a.physicalPrintStock = ps; a.pLight[0] = 3; a.physicalPrintContrast = 1.1f; a.physicalPreflash = 2.0f; a.physicalPrintBleach = 0.3f;
                film::renderFrame(a, src.data(), full.data(), w, h);
                film::Params n = a; n.mode = film::MODE_NEG_ONLY; film::renderFrame(n, src.data(), neg.data(), w, h);
                film::Params q = a; q.mode = film::MODE_PRINT_ONLY; film::renderFrame(q, neg.data(), two.data(), w, h);
                for (size_t i = 0; i < full.size(); ++i) if (i % 4 != 3) worstTwo = std::max(worstTwo, (double)std::fabs(full[i] - two[i]) / std::max(1.0, (double)std::fabs(full[i])));
                if (ps == 3) {                  // Cineon ignores the Output menu
                    film::Params d = a; d.display = film::DISP_REC2020_PQ; film::renderFrame(d, src.data(), alt.data(), w, h);
                    for (size_t i = 0; i < full.size(); ++i) worstDisp = std::max(worstDisp, (double)std::fabs(full[i] - alt[i]));
                }
            }
        }
        // Look-based engine: Linear passes the image, Cineon is its log encoding, the print films are timed on the grey
        {
            film::Params p; p.engineMode = 0; p.srcSpace = film::SRC_LINEAR709; p.negStock = 0; p.grainEnable = false; p.halEnable = false; p.dustStyle = 0; p.bloomEnable = false;
            std::vector<float> lin, cin, o;
            film::Params a = p; a.printSystem = 2; ramp(a, lin);
            a.printSystem = 3; ramp(a, cin);
            for (int i = 0; i < 4 * W; ++i) if (i % 4 != 3) worstCin = std::max(worstCin, (double)std::fabs(film::lookCineonCode(lin[i]) - cin[i]));
            for (int x = 1; x < W; ++x) ok &= lin[4 * x + 1] > lin[4 * (x - 1) + 1] && cin[4 * x + 1] > cin[4 * (x - 1) + 1];
            for (int sys = 4; sys <= 6; ++sys) {
                film::Params b = p; b.printSystem = sys;
                const film::PhysPrint pp = film::lookPrintSetup(b);
                float g[3] = {film::kPhysRefD, film::kPhysRefD, film::kPhysRefD};
                film::physicalPrintDensity(pp, g);
                for (int k = 0; k < 3; ++k) worstGrey = std::max(worstGrey, (double)std::fabs(g[k] - film::kPhysGreyCode));
                ramp(b, o);
                for (int x = 1; x < W; ++x) ok &= o[4 * x + 1] >= o[4 * (x - 1) + 1];
                ok &= o[1] < 0.15f && o[4 * 12 + 1] > 0.85f;
            }
            ok &= std::fabs(film::lookCineonCode(0.18f) * 1023.0f - film::kCineonGreyCode) < 0.05f;
        }
        ok &= worstGrey < 2e-3 && worstLin < 2e-3 && worstCin < 2e-3 && worstTwo < 2e-3 && worstDisp == 0.0;
        std::printf("  outputs: print films grey off by %.1e, Linear %.1e, Cineon %.1e, Negative -> Print %.1e, Cineon vs Output menu %.1e\n",
                    worstGrey, worstLin, worstCin, worstTwo, worstDisp);
        std::printf("Print outputs: Linear, Cineon Film Log, 2383 / 3513DI / Endura in both engines %s\n", ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // Review fixes (after 1.5.0): a slide film's Cineon output rises with exposure, and the LUT generator holds colour only (the Physical
    // engine's film MTF / interimage diffusion no longer blur neighbouring LUT texels).
    {
        bool ok = true;
        const int RW = 25;
        double worstCinGrey = 0, worstLut = 0; int nSlides = 0;
        for (int s = 0; s < film::kNumStocks; ++s) {
            const film::MeasuredStock* m = film::physicalMeasured(film::kStocks[s].name);
            if (!m || !m->reversal) continue;
            ++nSlides;
            film::Params p; p.engineMode = 1; p.srcSpace = film::SRC_LINEAR709; p.negStock = s; p.grainEnable = false; p.halEnable = false; p.physicalPrintStock = 3;   // Cineon
            std::vector<float> src((size_t)RW * 4), o((size_t)RW * 4);
            for (int x = 0; x < RW; ++x) { for (int k = 0; k < 3; ++k) src[4 * x + k] = 0.18f * std::exp2((float)(x - 12) * 0.5f); src[4 * x + 3] = 1.0f; }
            film::Params q = p; q.physicalMtf = 0; q.physicalDirSize = 0.0f;                  // a ramp row has neighbours: per pixel
            film::renderFrame(q, src.data(), o.data(), RW, 1);
            for (int k = 0; k < 3; ++k) worstCinGrey = std::max(worstCinGrey, (double)std::fabs(o[4 * 12 + k] - film::lookCineonCode(0.18f)));
            for (int x = 1; x < RW; ++x) for (int k = 0; k < 3; ++k) ok &= o[4 * x + k] > o[4 * (x - 1) + k] - 1e-5f;      // rising with exposure
            ok &= o[4 * 24 + 1] > o[1] + 0.3f;
        }
        ok &= nSlides >= 4;
        for (int e = 0; e < 2; ++e) {
            film::Params p; p.engineMode = e; p.negStock = e ? 16 : 8; p.grainGauge = 0; p.physicalMtf = 1; p.physicalDir = 0.6f; p.physicalDirSize = 60.0f;
            const int N = 9; std::vector<float> lut; ok &= film::makeLut(p, N, lut);
            const film::Params q = film::lutParams(p);
            for (int b = 0; b < N; b += 2) for (int g = 0; g < N; g += 2) for (int r = 0; r < N; r += 2) {
                float in[4] = {r / 8.0f, g / 8.0f, b / 8.0f, 1.0f}, out[4];
                film::renderFrame(q, in, out, 1, 1);        // one pixel: no neighbours at all
                const size_t k = (((size_t)b * N + g) * N + r) * 3;
                for (int c = 0; c < 3; ++c) worstLut = std::max(worstLut, (double)std::fabs(std::min(1.0f, std::max(0.0f, out[c])) - lut[k + c]));
            }
        }
        ok &= worstCinGrey < 2e-3 && worstLut < 1e-5;
        std::printf("review fixes (after 1.5.0): slide Cineon (%d stocks) grey off by %.1e and rising, LUT vs single pixels (Physical + MTF + DIR) %.1e %s\n", nSlides, worstCinGrey, worstLut, ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // 1.4.1: monotone cubic sensitometric interpolation and physically valid D-min floors.
    {
        bool ok = true;
        const float rising[5] = {0.10f, 0.18f, 0.46f, 1.20f, 1.80f};
        const float falling[5] = {1.80f, 1.20f, 0.46f, 0.18f, 0.10f};
        for (int i = 0; i < 5; ++i) {
            ok &= std::fabs(physicalTable(rising, 5, 0.0f, 1.0f, (float)i) - rising[i]) < 1e-6f;
            ok &= std::fabs(physicalTable(falling, 5, 0.0f, 1.0f, (float)i) - falling[i]) < 1e-6f;
        }
        for (int j = 0; j <= 400; ++j) {
            const float x = 4.0f * j / 400.0f;
            const float a = physicalTable(rising, 5, 0.0f, 1.0f, x);
            const float b = physicalTable(falling, 5, 0.0f, 1.0f, x);
            ok &= a >= rising[0] - 1e-6f && a <= rising[4] + 1e-6f;
            ok &= b <= falling[0] + 1e-6f && b >= falling[4] - 1e-6f;
            if (j > 0) {
                const float xp = 4.0f * (j - 1) / 400.0f;
                ok &= a >= physicalTable(rising, 5, 0.0f, 1.0f, xp) - 1e-6f;
                ok &= b <= physicalTable(falling, 5, 0.0f, 1.0f, xp) + 1e-6f;
            }
        }
        // At strong interimage (DIR Couplers 1) and deep underexposure or an extreme colour, no developed layer may fall below
        // its base + fog density.
        for (int si = 0; si < kNumStocks; ++si) {
            Params p; p.engineMode = 1; p.physicalDir = 1.0f;
            PhysNeg n = physicalNegSetup(p, kStocks[si]); physicalNegSetupGrey(n);
            const float in[3][3] = {{1e-8f, 1e-8f, 1e-8f}, {1e-8f, 50.0f, 1e-8f}, {50.0f, 1e-8f, 1e-8f}};
            for (int t = 0; t < 3; ++t) {
                float d[3] = {in[t][0], in[t][1], in[t][2]};
                physicalNegLayers(n, d);
                physicalNegFinish(n, d);
                for (int c = 0; c < 3; ++c) ok &= d[c] >= n.dMin[c] - 1e-6f && std::isfinite(d[c]);
            }
        }
        std::printf("Physical curves: monotone cubic interpolation + D-min floor %s\n", ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // 1.4.0: Camcorder after Print, Dust and the other film-damage amounts halved, every Look on the Physical density engine
    {
        bool ok = true;
        auto gpos = [&](const char* id) { for (size_t i = 0; i < sizeof(film::kGroups) / sizeof(film::kGroups[0]); ++i) if (!std::strcmp(film::kGroups[i].id, id)) return (int)i; return -1; };
        auto firstDef = [&](const char* id) { for (size_t i = 0; i < film::kNumDefs; ++i) if (film::kDefs[i].group && !std::strcmp(film::kDefs[i].group, id)) return (int)i; return -1; };
        auto lastDef = [&](const char* id) { int r = -1; for (size_t i = 0; i < film::kNumDefs; ++i) if (film::kDefs[i].group && !std::strcmp(film::kDefs[i].group, id)) r = (int)i; return r; };
        ok &= gpos("grpCamc") == gpos("grpPrint") + 1 && gpos("grpCamcJpeg") == gpos("grpCamc") + 1 && gpos("grpDisplay") == gpos("grpCamcJpeg") + 1;   // Print, Camcorder (with JPEG Damage), Display
        ok &= firstDef("grpCamc") == lastDef("grpPrint") + 1 && firstDef("grpCamcJpeg") == lastDef("grpCamc") + 1 && firstDef("grpDisplay") > lastDef("grpCamcJpeg");        // the order Resolve shows (first use)
        // hair and scratches: half of the earlier amounts (Normal: 0.5 / 0.6 strands per 2 MP instead of 1.0 / 1.2). A scratch is one disc per row
        // over 30..100 % of the height (65 % on average), a hair strand about 87 discs, so the disc total gives the strand count.
        {
            const double N = 1920.0 * 1080.0; double nh = 0, ns = 0; const int F = 2000;
            for (int f = 0; f < F; ++f) {
                film::Params h; h.hairStyle = 2; h.time = (float)f; h.instanceSeed = 5; std::vector<film::DustParticle> v; film::damageParticles(h, 1920, 1080, 1.0f, v); nh += (double)v.size();
                film::Params c; c.scratchStyle = 2; c.time = (float)f; c.instanceSeed = 5; std::vector<film::DustParticle> w; film::damageParticles(c, 1920, 1080, 1.0f, w); ns += (double)w.size();
            }
            const double hairWant = 0.5 * N / 2.0e6 * F * 86.7, scrWant = 0.6 * N / 2.0e6 * F * 0.65 * 1080.0;
            ok &= std::fabs(nh / hairWant - 1.0) < 0.12 && std::fabs(ns / scrWant - 1.0) < 0.12;
            std::printf("  hair Normal %.0f discs (want %.0f), scratches Normal %.0f (want %.0f) over %d frames\n", nh, hairWant, ns, scrWant, F);
        }
        // every Look runs on the Physical density engine
        for (int l = 1; l < film::kNumLooks; ++l) {
            bool has = false; for (const film::LookSet* q = film::kLooks[l]; q->name; ++q) has |= !std::strcmp(q->name, "engineMode") && q->v == 1.0;
            ok &= has;
        }
        // each Look rendered on the physical engine: a grey ramp stays finite, in range and rising, black is not lifted past a faded print
        {
            auto def = [](const char* n) -> const film::ParamDef* { for (size_t i = 0; i < film::kNumDefs; ++i) if (!std::strcmp(film::kDefs[i].name, n)) return &film::kDefs[i]; return nullptr; };
            double worstBlack = 0, worstWhite = 1; int worstL = 0;
            for (int l = 1; l < film::kNumLooks; ++l) {
                auto get = [&](const char* n, double fallback, bool* found) { for (const film::LookSet* q = film::kLooks[l]; q->name; ++q) if (!std::strcmp(q->name, n)) { *found = true; return q->v; } *found = false; return fallback; };
                film::Params p = film::paramsFrom(
                    [&](const char* n) { bool f; const film::ParamDef* d = def(n); return get(n, d ? d->def : 0.0, &f); },
                    [&](const char* n) { bool f; const film::ParamDef* d = def(n); return get(n, d ? d->def : 0.0, &f) != 0.0; },
                    [&](const char* n) { bool f; const film::ParamDef* d = def(n); return (int)get(n, d ? d->def : 0.0, &f); }, 0.0, 1u);
                p.srcSpace = film::SRC_LINEAR709; p.halEnable = false; p.bloomEnable = false; p.grainEnable = false; p.dustStyle = 0; p.hairStyle = 0; p.scratchStyle = 0;
                p.auraStrength = 0; p.weaveStyle = 0; p.breathStyle = 0; p.fineDetail = 0; p.coarseDetail = 0;
                ok &= film::usesPhysicalFilm(p);
                const int RW = 21; std::vector<float> in((size_t)RW * 4), out((size_t)RW * 4);
                for (int i = 0; i < RW; ++i) { const float v = 0.18f * std::exp2(-7.0f + 11.0f * i / (RW - 1)); in[4 * i] = in[4 * i + 1] = in[4 * i + 2] = v; in[4 * i + 3] = 1.0f; }
                film::renderFrame(p, in.data(), out.data(), RW, 1);
                float prev = -1.0f; bool good = true;
                for (int i = 0; i < RW; ++i) {
                    const float y = 0.2126f * out[4 * i] + 0.7152f * out[4 * i + 1] + 0.0722f * out[4 * i + 2];
                    for (int k = 0; k < 3; ++k) good &= std::isfinite(out[4 * i + k]) && out[4 * i + k] >= 0.0f && out[4 * i + k] <= 1.0001f;
                    good &= y >= prev - 2e-3f; prev = y;
                }
                const float yb = out[1], yw = out[4 * (RW - 1) + 1];
                if (yb > worstBlack) { worstBlack = yb; worstL = l; }
                worstWhite = std::min(worstWhite, (double)yw);
                good &= yb < 0.30f && yw > 0.70f;
                if (!good) std::printf("  Look %d physical ramp: black %.3f white %.3f\n", l, yb, yw);
                ok &= good;
            }
            std::printf("  every Look on the physical engine: grey ramp rising and in range, darkest black %.3f (Look %d), dimmest white %.3f\n", worstBlack, worstL, worstWhite);
        }
        std::printf("1.4.0: Camcorder follows Print, Look engine, dust amounts %s\n", ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // Look menu -> Custom (1.4.1): only a user change of the Negative Stock leaves the chosen Look; every other control keeps it
    {
        bool ok = film::editMakesLookCustom("stockMenu") && !film::editMakesLookCustom("negStock") && !film::editMakesLookCustom(nullptr);
        int others = 0;
        for (size_t i = 0; i < film::kNumDefs; ++i) if (std::strcmp(film::kDefs[i].name, "stockMenu")) { ok &= !film::editMakesLookCustom(film::kDefs[i].name); ++others; }
        std::printf("Look -> Custom on user edits: Negative Stock only (%d other parameters keep the Look) %s\n", others, ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // 1.4.1: sorted Source / Stock menus over the engine's own numbering, Film Engine inside Negative
    {
        auto def = [](const char* n) -> const film::ParamDef* { for (size_t i = 0; i < film::kNumDefs; ++i) if (!std::strcmp(film::kDefs[i].name, n)) return &film::kDefs[i]; return nullptr; };
        auto split = [](const char* o) { std::vector<std::string> v; std::string c; for (; *o; ++o) { if (*o == '|') { v.push_back(c); c.clear(); } else c += *o; } v.push_back(c); return v; };
        bool ok = true;
        // the engine's numbering of the sources (Params::srcSpace); the stock names are kStocks[].name
        static const char* const kSrcEngineNames = "DaVinci Intermediate / DaVinci Wide Gamut|ARRI LogC3 EI800 / ARRI Wide Gamut 3|ARRI LogC4 / ARRI Wide Gamut 4|Sony S-Log3 / S-Gamut3.Cine|RED Log3G10 / REDWideGamut|ACEScct / ACES AP1|Rec.709 Gamma 2.4 / Rec.709|Panasonic V-Log / V-Gamut|Canon Log 2 / Cinema Gamut|Canon Log 3 / Cinema Gamut|Fujifilm F-Log / Rec.2020|Fujifilm F-Log2 / Rec.2020|Apple Log / Rec.2020|BMDFilm Gen 5 / BMD Wide Gamut|Sony S-Log3 / S-Gamut3|Linear / Rec.709|Linear / ACES AP1 (ACEScg)|sRGB Gamma / Rec.709|Sony S-Log2 / S-Gamut|Nikon N-Log / Rec.2020|DJI D-Log / D-Gamut|Leica L-Log / Rec.2020|Canon Log / Cinema Gamut";
        const std::vector<std::string> sm = split(def("stockMenu")->opts), pm = split(def("srcMenu")->opts), pe = split(kSrcEngineNames);
        std::vector<std::string> se; for (int i = 0; i < film::kNumStocks; ++i) se.push_back(film::kStocks[i].name);
        ok &= (int)sm.size() == film::kStockMenuCount && se.size() == sm.size() && pm.size() == pe.size() && (int)pm.size() == film::SRC_COUNT;
        for (int i = 0; ok && i < film::kStockMenuCount; ++i) {          // every menu entry names the stock it writes
            ok &= sm[(size_t)i] == se[(size_t)film::kStockMenuOrder[i]];
            ok &= film::engineToMenu(film::kStockMenuOrder, film::kStockMenuCount, film::kStockMenuOrder[i]) == i;
            ok &= film::kStockMenuOrder[i] == i || i >= 7;                // Neutral .. B&W keep their place
            if (i > 7) ok &= natLess(sm[(size_t)i - 1], sm[(size_t)i]);   // the rest is alphabetical (numbers by value)
        }
        for (int i = 0; ok && i < film::SRC_COUNT; ++i) {
            ok &= pm[(size_t)i] == pe[(size_t)film::kSrcMenuOrder[i]];
            ok &= film::engineToMenu(film::kSrcMenuOrder, film::SRC_COUNT, film::kSrcMenuOrder[i]) == i;
            if (i > 0) ok &= natLess(pm[(size_t)i - 1], pm[(size_t)i]);
        }
        ok &= sm[0] == "Neutral" && sm[6] == "B&W" && sm[7] == "Agfa APX 100";
        ok &= pe[0] == "DaVinci Intermediate / DaVinci Wide Gamut" && pm[(size_t)def("srcMenu")->def] == pe[0];   // default = same entry
        ok &= !std::strcmp(def("engineMode")->group, "grpNegative");
        int iE = -1, iS = -1; for (size_t i = 0; i < film::kNumDefs; ++i) { if (!std::strcmp(film::kDefs[i].name, "engineMode")) iE = (int)i; if (!std::strcmp(film::kDefs[i].name, "stockMenu")) iS = (int)i; }
        ok &= iE >= 0 && iE < iS;                                         // Film Engine sits above Stock in the Negative group
        std::printf("1.4.1: Source / Stock menus sorted (engine numbering unchanged), Film Engine in Negative %s\n", ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    {   // Film Engine defaults to Physical density (the engine of every Look); the menu numbering is unchanged for saved projects
        auto def = [](const char* n) -> const film::ParamDef* { for (size_t i = 0; i < film::kNumDefs; ++i) if (!std::strcmp(film::kDefs[i].name, n)) return &film::kDefs[i]; return nullptr; };
        const film::ParamDef* e = def("engineMode");
        bool ok = e && e->type == film::PT_C && (int)e->def == 1 && !std::strcmp(e->opts, "Look-based|Physical density");
        film::Params D = film::paramsFrom(
            [&](const char* n) { const film::ParamDef* d = def(n); return d ? d->def : 0.0; },
            [&](const char* n) { const film::ParamDef* d = def(n); return d ? d->def != 0 : false; },
            [&](const char* n) { const film::ParamDef* d = def(n); return d ? (int)d->def : 0; }, 0.0, 1u);
        ok &= D.engineMode == 1 && film::usesPhysicalFilm(D);
        // a saved Look-based value still reads as Look-based
        film::Params L = film::paramsFrom(
            [&](const char* n) { const film::ParamDef* d = def(n); return d ? d->def : 0.0; },
            [&](const char* n) { const film::ParamDef* d = def(n); return d ? d->def != 0 : false; },
            [&](const char* n) { if (!std::strcmp(n, "engineMode")) return 0; const film::ParamDef* d = def(n); return d ? (int)d->def : 0; }, 0.0, 1u);
        ok &= L.engineMode == 0 && !film::usesPhysicalFilm(L);
        std::printf("Film Engine default = Physical density, saved Look-based kept: %s\n", ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // every parameter group starts closed
    {
        bool ok = true;
        for (size_t i = 0; i < sizeof(film::kGroups) / sizeof(film::kGroups[0]); ++i) ok &= !film::kGroups[i].open;
        std::printf("parameter groups closed when the plug-in is added %s\n", ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // 18) one version everywhere (1.5.0.1): the header, CMake, the Windows / macOS / Linux installers and the bundle's Info.plist
    {
        auto readAll = [](const char* path, std::string& out) { FILE* f = std::fopen(path, "rb"); if (!f) return false; char buf[4096]; size_t n; out.clear(); while ((n = std::fread(buf, 1, sizeof(buf), f)) > 0) out.append(buf, n); std::fclose(f); return true; };
        const std::string v = OPENFILM_VERSION_STRING;
        bool ok = v == std::to_string(OPENFILM_VERSION_MAJOR) + "." + std::to_string(OPENFILM_VERSION_MINOR) + "." + std::to_string(OPENFILM_VERSION_PATCH) + "." + std::to_string(OPENFILM_VERSION_BUILD) && v == "1.5.0.1";
        struct Check { const char* file; std::string needle; } checks[] = {
            {"CMakeLists.txt", "project(CoGemPro VERSION " + v},
            {"resources/Info.plist", "<key>CFBundleShortVersionString</key><string>" + v + "</string>"},
            {"installer/windows/CoGemPro.iss", "#define AppVersion \"" + v + "\""},
            {"installer/macos/build_pkg.sh", "VERSION=" + v},
            {"installer/linux/build_deb.sh", "V=" + v}};
        int found = 0;
        // Files checked out on Windows can have CRLF line endings, so the needles do not contain line breaks. The character after the
        // version must not continue it (1.0.0 must not match 1.0.01 or 1.0.0.1).
        auto hasVersion = [](const std::string& text, const std::string& needle) {
            for (size_t pos = text.find(needle); pos != std::string::npos; pos = text.find(needle, pos + 1)) {
                const size_t e = pos + needle.size();
                const char next = e < text.size() ? text[e] : ' ';
                if (!(next == '.' || (next >= '0' && next <= '9'))) return true;
            }
            return false; };
        for (const Check& c : checks) { std::string text; if (!readAll(c.file, text)) continue; ++found; ok &= hasVersion(text, c.needle); }
        std::printf("version %s: %d of %d version files checked (run from the repository folder to check them all) %s\n", v.c_str(), found, (int)(sizeof(checks) / sizeof(checks[0])), ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // 19) code review fixes and optimisations (1.0.0 review): the Output and Use GPU controls are read; the copy-free blur and the
    //     per-frame constants give exactly the old results
    {
        bool ok = true;
        {   // Output (display) and Use GPU were inside a comment in paramsFrom(), so they never reached the engine
            auto dflt = [](const char* n) { for (size_t i = 0; i < film::kNumDefs; ++i) if (!std::strcmp(film::kDefs[i].name, n)) return film::kDefs[i].def; return 0.0; };
            const film::Params q = film::paramsFrom([&](const char* n) { return dflt(n); },
                [&](const char* n) { return std::string(n) == "useGpu" ? false : dflt(n) != 0.0; },
                [&](const char* n) { return std::string(n) == "display" ? 2 : (int)dflt(n); }, 0.0, 1u);
            const bool okp = q.display == film::DISP_P3D65 && !q.useGpu;
            if (!okp) std::printf("  Output / Use GPU not read (display %d, useGpu %d)\n", q.display, (int)q.useGpu);
            ok &= okp;
        }
        // reference: the blur as defined (three box passes per axis, one after the other, clamped indices on every pixel). The engine
        // computes the same sums in another order (one weighted sum or a cascade of running sums), so it may differ by rounding only.
        auto refBoxH = [](const float* in, float* out, int W, int H, int r, float fr) {
            const float inv = 1.0f / ((float)(2 * r + 1) + 2.0f * fr);
            for (int y = 0; y < H; ++y) {
                const float* a = in + (size_t)y * W; float* o = out + (size_t)y * W;
                double s = 0;
                for (int k = -r; k <= r; ++k) s += a[k < 0 ? 0 : (k >= W ? W - 1 : k)];
                for (int x = 0; x < W; ++x) {
                    double v = s;
                    if (fr > 0.0f) { const int xl = x - r - 1, xr = x + r + 1; v += (double)fr * ((double)a[xl < 0 ? 0 : xl] + (double)a[xr >= W ? W - 1 : xr]); }
                    o[x] = (float)(v * inv);
                    const int xa = x + r + 1, xb = x - r;
                    s += (double)a[xa >= W ? W - 1 : xa] - (double)a[xb < 0 ? 0 : xb];   // 1.4.1+: the step in double too
                }
            }
        };
        auto refBlur = [&](std::vector<float>& a, int W, int H, int rx, float fx, int ry, float fy) {
            std::vector<float> t(a.size());
            for (int p = 0; p < 3; ++p) {
                if (rx > 0 || fx > 0.0f) { refBoxH(a.data(), t.data(), W, H, rx, fx); a = t; }
                if (ry > 0 || fy > 0.0f) {
                    std::vector<float> tr(a.size()), tb(a.size());
                    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) tr[(size_t)x * H + y] = a[(size_t)y * W + x];
                    refBoxH(tr.data(), tb.data(), H, W, ry, fy);
                    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) a[(size_t)y * W + x] = tb[(size_t)x * H + y];
                }
            }
        };
        struct BC { int W, H, rx; float fx; int ry; float fy; };
        const BC bcs[] = {{97, 61, 3, 0.0f, 2, 0.0f}, {97, 61, 4, 0.0f, 0, 0.0f}, {97, 61, 0, 0.0f, 5, 0.0f}, {64, 40, 2, 0.37f, 1, 0.81f},
                          {64, 40, 0, 0.5f, 0, 0.0f}, {9, 7, 8, 0.0f, 6, 0.0f}, {9, 7, 3, 0.6f, 2, 0.2f}, {33, 20, 0, 0.0f, 0, 0.0f}, {200, 3, 40, 0.25f, 2, 0.0f},
                          {601, 90, 1, 0.0f, 4, 0.9f}, {601, 90, 20, 0.25f, 13, 0.0f}, {601, 90, 150, 0.0f, 60, 0.5f}, {13, 13, 4, 0.0f, 3, 0.99f}, {27, 25, 4, 0.0f, 4, 0.0f}};
        int bad = 0;
        for (const BC& c : bcs) {
            const size_t n = (size_t)c.W * c.H;
            std::vector<float> src(n), ref, inplace, dstv(n, -7.0f), tmp(n);
            for (size_t i = 0; i < n; ++i) src[i] = film::gaussHash(77u, (uint32_t)i) + ((i * 37) % 11 == 0 ? 5.0f : 0.0f);
            ref = src; refBlur(ref, c.W, c.H, c.rx, c.fx, c.ry, c.fy);
            inplace = src; film::boxPasses(inplace.data(), inplace.data(), tmp.data(), c.W, c.H, c.rx, c.fx, c.ry, c.fy);
            const std::vector<float> keep = src;
            film::boxPasses(src.data(), dstv.data(), tmp.data(), c.W, c.H, c.rx, c.fx, c.ry, c.fy);
            float worst = 0.0f;                                        // (samples up to about 9)
            for (size_t i = 0; i < n; ++i) worst = std::max(worst, std::fabs(ref[i] - dstv[i]));
            if (!(worst < 6e-6f) || std::memcmp(inplace.data(), dstv.data(), n * 4) || std::memcmp(keep.data(), src.data(), n * 4)) {
                ++bad; std::printf("  blur %dx%d r %d+%.2f / %d+%.2f differs from three box passes by %.2e\n", c.W, c.H, c.rx, c.fx, c.ry, c.fy, worst);
            }
        }
        {   // the reduced-resolution blur read from a separate source = the old in-place version on a copy
            const int W = 300, H = 170; const size_t n = (size_t)W * H;
            std::vector<float> src(n), a, b(n), tmp(n);
            for (size_t i = 0; i < n; ++i) src[i] = (i % 97 < 9 ? 3.0f : 0.1f) + 0.01f * film::gaussHash(5u, (uint32_t)i);
            const float sigs[] = {2.0f, 7.0f, 15.0f, 31.0f};
            for (float sg : sigs) {
                a = src; film::gaussBlurFast(a.data(), tmp.data(), W, H, sg, sg);
                film::gaussBlurFast(src.data(), b.data(), tmp.data(), W, H, sg, sg);
                if (std::memcmp(a.data(), b.data(), n * 4)) { ++bad; std::printf("  gaussBlurFast src->dst differs (sigma %.0f)\n", sg); }
            }
        }
        {   // gamut compression with the scale worked out once per frame = the old per-pixel formula
            for (int k = 0; k < 2000; ++k) {
                const float amt = 0.05f + 0.95f * film::u01(film::hash32(k * 3u));
                float c[3] = {0.02f + film::u01(film::hash32(k * 3u + 1)), 0.001f + 0.3f * film::u01(film::hash32(k * 3u + 2)), film::u01(film::hash32(k * 7u))};
                float r[3] = {c[0], c[1], c[2]};
                const float m = std::max(r[0], std::max(r[1], r[2])), thr = 1.0f - 0.2f * amt, lim = 1.2f, pw = 1.2f;
                float s = -1.0f;
                for (int i = 0; i < 3 && m > 1e-6f; ++i) {
                    float d = (m - r[i]) / m;
                    if (d > thr) {
                        if (s < 0.0f) s = (lim - thr) / std::pow(std::pow((1.0f - thr) / (lim - thr), -pw) - 1.0f, 1.0f / pw);
                        const float x = (d - thr) / s;
                        d = thr + s * x / std::pow(1.0f + std::pow(x, pw), 1.0f / pw);
                        r[i] = m - d * m;
                    }
                }
                film::gamutCompress(c, amt, film::gamutScale(amt));
                if (std::memcmp(c, r, sizeof(c))) { ++bad; std::printf("  gamut compression differs (amount %.3f)\n", amt); break; }
            }
        }
        {   // four pixels at a time = one pixel at a time, in every lane (row ends and thread bands must not show)
            float wl = 0.0f, we = 0.0f; int lanes = 0;
            for (int k = 0; k < 4000; ++k) {
                float a[4], b[4], u[4];
                for (int j = 0; j < 4; ++j) { a[j] = std::exp2(-24.0f + 40.0f * film::u01(film::hash32(k * 4u + j))); b[j] = -30.0f + 60.0f * film::u01(film::hash32(k * 4u + j + 90000u)); }
                film::store4(u, film::vlog2(film::load4(a)));
                for (int j = 0; j < 4; ++j) { const float v = film::vlog2(a[j]); lanes += std::memcmp(&v, &u[j], 4) != 0; wl = std::max(wl, std::fabs(v - std::log2(a[j]))); }
                film::store4(u, film::vexp2(film::load4(b)));
                for (int j = 0; j < 4; ++j) { const float v = film::vexp2(b[j]); lanes += std::memcmp(&v, &u[j], 4) != 0; we = std::max(we, std::fabs(v / std::exp2(b[j]) - 1.0f)); }
                for (int o = 0; o < 6; ++o) {
                    film::store4(u, film::srcEncode(o, film::load4(a)));
                    for (int j = 0; j < 4; ++j) { const float v = film::srcEncode(o, a[j]); lanes += std::memcmp(&v, &u[j], 4) != 0; }
                }
            }
            if (lanes || !(wl < 1e-5f) || !(we < 1e-5f)) { ++bad; std::printf("  four at a time: %d lanes differ, log2 error %.2e, exp2 error %.2e\n", lanes, wl, we); }
        }
        ok &= bad == 0;
        std::printf("review fixes: Output / Use GPU read, blur = three box passes (%d cases), 4 pixels at a time = 1, per-frame gamut scale identical %s\n",
                    (int)(sizeof(bcs) / sizeof(bcs[0])) + 4, ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // 20) Camcorder mode (1.1.0): menu and controls, video tone (lifted black, clipped white, monotonic), the film stages are not
    //     used, noise moves every frame, chroma bleed, edge enhancement, interlace lines, and the LUT generator
    {
        bool ok = true;
        std::string why;
        auto fail = [&](const char* m) { ok = false; why += std::string("  ") + m + "\n"; };
        auto def = [](const char* n) -> const film::ParamDef* { for (size_t i = 0; i < film::kNumDefs; ++i) if (!std::strcmp(film::kDefs[i].name, n)) return &film::kDefs[i]; return nullptr; };
        {   // Mode menu: Camcorder appended as the last item (index 4); its controls are in their own group with the engine defaults
            const film::ParamDef* m = def("mode");
            std::string o = m ? m->opts : "";
            if (o.size() < 10 || o.substr(o.size() - 10) != "|Camcorder" || film::MODE_CAMCORDER != 4) fail("Mode menu does not end with Camcorder = 4");
            int n = 0; for (size_t i = 0; i < film::kNumDefs; ++i) n += film::kDefs[i].group && !std::strcmp(film::kDefs[i].group, "grpCamc");
            if (n != 12) fail("Camcorder group should hold 12 controls");
            n = 0; for (size_t i = 0; i < film::kNumDefs; ++i) n += film::kDefs[i].group && !std::strcmp(film::kDefs[i].group, "grpCamcJpeg");
            if (n != 3) fail("JPEG Damage group should hold 3 controls");
            bool grp = false; for (const film::GroupDef& g : film::kGroups) grp |= !std::strcmp(g.id, "grpCamc");
            if (!grp) fail("Camcorder group missing");
            auto dflt = [&](const char* n) { const film::ParamDef* d = def(n); return d ? d->def : 0.0; };
            const film::Params q = film::paramsFrom([&](const char* n) { return dflt(n); }, [&](const char* n) { return dflt(n) != 0.0; },
                                                    [&](const char* n) { return (int)dflt(n); }, 0.0, 1u);
            const film::Params e;
            if (q.camcStyle != e.camcStyle || q.camcSoft != e.camcSoft || q.camcDetail != e.camcDetail || q.camcChroma != e.camcChroma || q.camcNoise != e.camcNoise ||
                q.camcSat != e.camcSat || q.camcKnee != e.camcKnee || q.camcBlack != e.camcBlack || q.camcScan != e.camcScan || q.camcGamma != e.camcGamma || q.camcSmear != e.camcSmear ||
                q.camcTape != e.camcTape || q.camcComp != e.camcComp || q.camcJpeg != e.camcJpeg || q.camcGlitch != e.camcGlitch) fail("UI defaults differ from the engine defaults");
        }
        const int W = 1280, H = 144;           // HD-like width: the camcorder blur sizes are in pixels at 1920 width
        auto render = [&](const film::Params& p, const std::vector<float>& s) { std::vector<float> o((size_t)W * H * 4); film::renderFrame(p, s.data(), o.data(), W, H); return o; };
        auto lumaAt = [&](const std::vector<float>& o, int x, int y) { const float* q = &o[((size_t)y * W + x) * 4]; return 0.2126f * q[0] + 0.7152f * q[1] + 0.0722f * q[2]; };
        film::Params base; base.mode = film::MODE_CAMCORDER; base.srcSpace = film::SRC_LINEAR709; base.instanceSeed = 4; base.time = 3;
        film::Params clean = base; clean.camcSoft = 0; clean.camcDetail = 0; clean.camcChroma = 0; clean.camcNoise = 0; clean.camcScan = 0; clean.camcSmear = 0; clean.camcTape = 0; clean.camcComp = 0;
        {   // tone: scene-linear ramp 0 .. 8 across the frame (grey)
            std::vector<float> s((size_t)W * H * 4);
            for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) { float* q = &s[((size_t)y * W + x) * 4]; const float v = 8.0f * x / (W - 1) * (float)x / (W - 1); q[0] = q[1] = q[2] = v; q[3] = 1; }
            for (int st = 0; st < film::kNumCamc; ++st) {
                film::Params p = clean; p.camcStyle = st;
                const std::vector<float> o = render(p, s);
                float prev = -1; bool mono = true;
                for (int x = 0; x < W; ++x) { const float l = lumaAt(o, x, H / 2); mono &= l >= prev - 1e-6f; prev = l; }
                if (!mono) fail("camcorder tone is not monotonic");
                const float black = lumaAt(o, 0, H / 2), white = lumaAt(o, W - 1, H / 2);
                if (!(black > 0.01f && black < 0.06f)) fail("black pedestal out of range");
                if (!(white > 0.97f && white <= 1.0f + 1e-6f)) fail("white is not clipped near 1");
            }
        }
        {   // Gamma: Natural keeps the source tone (Rec.709 2.4 in -> same code value out, below the knee and with no black lift);
            //        Video gives the darker mids of the camera curve
            std::vector<float> g((size_t)W * H * 4);
            const float codes[4] = {0.1f, 0.3f, 0.5f, 0.7f};
            for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) { float* q = &g[((size_t)y * W + x) * 4]; q[0] = q[1] = q[2] = codes[x * 4 / W]; q[3] = 1; }
            film::Params p = clean; p.srcSpace = film::SRC_REC709; p.camcBlack = 0; p.camcKnee = 0; p.camcGamma = 1;
            const std::vector<float> nat = render(p, g);
            p.camcGamma = 0;
            const std::vector<float> vid = render(p, g);
            double md = 0; bool darker = true;
            for (int k = 0; k < 4; ++k) {
                const int x = W * k / 4 + W / 8;
                md = std::max(md, (double)std::fabs(lumaAt(nat, x, H / 2) - codes[k]));
                if (k > 0) darker &= lumaAt(vid, x, H / 2) < lumaAt(nat, x, H / 2) - 0.01f;
            }
            if (md > 2e-4) fail("Gamma = Natural does not keep the source tone");
            if (!darker) fail("Gamma = Video is not darker in the mids than Natural");
        }
        // a test picture: dark left half, bright right half, a red / cyan colour edge and thin bright lines
        std::vector<float> s((size_t)W * H * 4);
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            float* q = &s[((size_t)y * W + x) * 4];
            float r = x < W / 2 ? 0.05f : 0.5f, g = r, b = r;
            if (y > H / 2) { r = x < W / 2 ? 0.6f : 0.03f; g = 0.08f; b = x < W / 2 ? 0.03f : 0.5f; }
            if (y < H / 4 && x % 160 == 0) r = g = b = 2.0f;
            q[0] = r; q[1] = g; q[2] = b; q[3] = 1;
        }
        {   // the film controls do nothing in Camcorder mode
            film::Params a = base, b = base;
            b.negStock = 18; b.grainStrength = 2; b.halStrength = 2; b.bloomEnable = true; b.weaveStyle = 1; b.breathStyle = 2; b.dustStyle = 4; b.fineDetail = 0.5f; b.printStyle = 3;
            if (render(a, s) != render(b, s)) fail("film settings change the Camcorder result");
        }
        {   // noise: a new pattern every frame; without noise the frames are identical
            film::Params a = base, b = base; b.time = 4;
            if (render(a, s) == render(b, s)) fail("noise does not change between frames");
            a.camcNoise = 0; b.camcNoise = 0;
            if (render(a, s) != render(b, s)) fail("frames differ without noise");
        }
        {   // chroma bleed: width of the red -> cyan transition on a row in the lower half
            auto width = [&](float bleed) {
                film::Params p = clean; p.camcChroma = bleed; p.camcStyle = 2;
                const std::vector<float> o = render(p, s);
                int n = 0; const int y = H * 3 / 4;
                const float r0 = o[((size_t)y * W + 8) * 4], r1 = o[((size_t)y * W + W - 8) * 4];
                for (int x = 0; x < W; ++x) { const float r = o[((size_t)y * W + x) * 4]; const float t = (r - r1) / (r0 - r1); n += t > 0.1f && t < 0.9f; }
                return n; };
            const int w0 = width(0.0f), w2 = width(2.0f);
            if (!(w2 > w0 + 4)) fail("chroma bleed does not widen the colour edge");
        }
        {   // edge enhancement: overshoot on the bright side of the step (upper half, away from the lines)
            auto peak = [&](float detail) {
                film::Params p = clean; p.camcDetail = detail; p.camcStyle = 3;
                const std::vector<float> o = render(p, s);
                float m = 0; for (int x = W / 2; x < W / 2 + 16; ++x) m = std::max(m, lumaAt(o, x, H * 3 / 8));
                return m - lumaAt(o, W * 3 / 4, H * 3 / 8); };
            if (!(peak(2.0f) > peak(0.0f) + 0.01f)) fail("Detail does not add an edge overshoot");
        }
        // the format raster (1.5.0.1): 720 x 480 for 4:3 to 16:9, fewer lines in a wider frame, fewer pixels in a narrower one
        {
            film::Params p = base; p.camcStyle = 1;
            auto is = [&](int fw, int fh, int w, int h) { const film::CamcCfg c = film::makeCamc(p, fw, fh); return c.w == w && c.h == h; };
            bool r = is(3840, 2160, 720, 480) && is(1440, 1080, 720, 480) && is(1920, 804, 720, 357) && is(1080, 1920, 304, 480) && is(320, 180, 320, 180);
            p.camcStyle = 3; r &= is(3840, 2160, 1440, 1080) && is(1920, 1080, 1440, 1080);
            p.camcRaster = false; r &= is(3840, 2160, 3840, 2160);
            if (!r) fail("format raster size");
        }
        // Bw x Bh frame on the MiniDV raster itself (one pixel of the frame = one of the raster): the effects can be read directly
        const int Bw = 720, Bh = 480;
        auto renderB = [&](const film::Params& p, const std::vector<float>& in) { std::vector<float> o((size_t)Bw * Bh * 4); film::renderFrame(p, in.data(), o.data(), Bw, Bh); return o; };
        auto lumaB = [&](const std::vector<float>& o, int x, int y) { const float* q = &o[((size_t)y * Bw + x) * 4]; return 0.2126f * q[0] + 0.7152f * q[1] + 0.0722f * q[2]; };
        std::vector<float> pic((size_t)Bw * Bh * 4);      // diagonal edges, a texture and a small very bright lamp
        for (int y = 0; y < Bh; ++y) for (int x = 0; x < Bw; ++x) {
            float v = (x + 2 * y) % 160 < 80 ? 0.06f : 0.35f; v *= 1.0f + 0.4f * std::sin(x * 0.9f) * std::sin(y * 0.7f);
            if (std::abs(x - 500) < 5 && std::abs(y - 100) < 5) v = 40.0f;
            float* q = &pic[((size_t)y * Bw + x) * 4]; q[0] = v; q[1] = v * 0.8f; q[2] = v * 0.6f; q[3] = 1;
        }
        {   // Interlace 1: every second line equals the one above it
            film::Params p = clean; p.camcScan = 1.0f;
            const std::vector<float> o = renderB(p, pic), c = renderB(clean, pic);
            double same = 0, diff = 0;
            for (int y = 1; y < Bh; y += 2) for (int x = 0; x < Bw; ++x) { same = std::max(same, (double)std::fabs(lumaB(o, x, y) - lumaB(o, x, y - 1))); diff = std::max(diff, (double)std::fabs(lumaB(c, x, y) - lumaB(c, x, y - 1))); }
            if (same > 1e-5 || diff < 0.05) fail("Interlace does not double the lines");
        }
        {   // CCD smear: the lamp's column gets lighter far from the lamp, its neighbours do not
            film::Params p = clean; p.camcSmear = 1;
            const std::vector<float> o = renderB(p, pic), c = renderB(clean, pic);
            double in = 0, out = 0; for (int y = 200; y < Bh; ++y) { in += lumaB(o, 500, y) - lumaB(c, 500, y); out += std::fabs(lumaB(o, 520, y) - lumaB(c, 520, y)); }
            if (in / 280 < 0.01 || out > 1e-6) fail("CCD smear column");
        }
        {   // JPEG Damage: more error with more damage, and steps at the 8-pixel block edges; the ramp of the quantiser is continuous
            auto err = [&](float j, double& edge) {
                film::Params p = clean; p.camcJpeg = j;
                const std::vector<float> o = renderB(p, pic), c = renderB(clean, pic);
                double e = 0, a = 0, b = 0; size_t na = 0, nb = 0;
                for (int y = 0; y < Bh; ++y) for (int x = 1; x < Bw; ++x) {
                    const double d0 = lumaB(o, x, y) - lumaB(c, x, y), d1 = lumaB(o, x - 1, y) - lumaB(c, x - 1, y);
                    e += d0 * d0; if (x % 8 == 0) { a += std::fabs(d0 - d1); ++na; } else { b += std::fabs(d0 - d1); ++nb; }
                }
                edge = (a / na) / (b / nb + 1e-12); return std::sqrt(e / (Bw * Bh)); };
            double e1 = 0, e3 = 0, e6 = 0; const double r1 = err(0.1f, e1), r3 = err(0.3f, e3), r6 = err(0.6f, e6);
            if (!(r1 < r3 && r3 < r6 && r6 > 0.01)) fail("JPEG Damage does not grow");
            if (!(e6 > 1.2)) fail("JPEG Damage has no block edges");
            float prev = film::camcQuant(-3.0f), jump = 0; for (int i = 1; i <= 60000; ++i) { const float v = film::camcQuant(-3.0f + i * 1e-4f); jump = std::max(jump, v - prev); if (v < prev) fail("quantiser falls"); prev = v; }
            if (jump > 2e-3f || film::camcQuant(2.3f) != 2.0f || film::camcQuant(2.7f) != 3.0f) fail("quantiser ramp");
        }
        {   // the compression basis is orthonormal: with tiny steps the block comes back unchanged
            film::Plane a((size_t)Bw * Bh), b; for (size_t i = 0; i < a.size(); ++i) a[i] = pic[i * 4] > 1 ? 1 : pic[i * 4]; b = a;
            const float* tb = film::camcTables().data(); for (int y = 0; y < 16; y += 8) for (int x = 0; x < Bw; x += 8) film::camcBlock(a.data(), Bw, Bh, x, y, 8, tb, tb + film::CAMC_TQY, 1e-5f, 0.0f);
            double d = 0; for (size_t i = 0; i < (size_t)Bw * 16; ++i) d = std::max(d, (double)std::fabs(a[i] - b[i])); if (d > 1e-4) fail("DCT round trip");
        }
        {   // Broken Blocks: only some blocks change, they stay 3 frames and then change; 0 = none
            film::Params p = clean; p.camcGlitch = 0.4f; p.time = 3;
            const std::vector<float> o = renderB(p, pic), c = renderB(clean, pic);
            size_t ch = 0; for (int y = 8; y < Bh; y += 16) for (int x = 8; x < Bw; x += 16) ch += std::fabs(lumaB(o, x, y) - lumaB(c, x, y)) > 1e-4f;
            if (ch < 2 || ch > 45 * 30 / 2) fail("Broken Blocks share");
            film::Params q = p; q.time = 5; if (renderB(q, pic) != o) fail("Broken Blocks do not hold");
            q.time = 6; if (renderB(q, pic) == o) fail("Broken Blocks do not move on");
        }
        {   // OpenFX frames start with the bottom row: the same picture, upside down in memory (head switching stays at the bottom)
            film::Params p = base; p.camcStyle = 2; p.camcTape = 2; p.camcJpeg = 0.3f; p.camcGlitch = 0.5f;
            auto flip = [&](const std::vector<float>& a) { std::vector<float> b(a.size()); for (int y = 0; y < Bh; ++y) std::copy(a.begin() + (long)y * Bw * 4, a.begin() + (long)(y + 1) * Bw * 4, b.begin() + (long)(Bh - 1 - y) * Bw * 4); return b; };
            film::Params q = p; q.bottomUp = true;
            if (renderB(q, flip(pic)) != flip(renderB(p, pic))) fail("bottom-up frames");
        }
        {   // Tape Wear: analogue styles shift lines, 0 leaves the picture as it is
            film::Params p = clean; p.camcStyle = 2; film::Params q = p; q.camcTape = 1;
            const std::vector<float> L = film::camcLines(q, film::makeCamc(q, Bw, Bh)); float mx = 0; for (int y = 0; y < Bh - 20; ++y) mx = std::max(mx, std::fabs(L[(size_t)y * CAMC_LINE_N]));
            if (!(mx > 0.2f && mx < 2.0f) || renderB(p, pic) == renderB(q, pic)) fail("Tape Wear");
        }
        {   // LUT generator in Camcorder mode: tone and colour only, equal to rendering the colour on its own
            film::Params p = base; p.srcSpace = film::SRC_REC709; p.camcSat = 1.3f; p.camExposure = 0.4f;
            std::vector<float> lut;
            const int N = 9;
            if (!film::makeLut(p, N, lut)) fail("makeLut failed");
            else {
                double maxd = 0;
                const int pick[][3] = {{0, 0, 0}, {4, 4, 4}, {8, 2, 1}, {1, 7, 3}, {8, 8, 8}};
                for (const auto& e : pick) {
                    float px[4] = {e[0] / 8.0f, e[1] / 8.0f, e[2] / 8.0f, 1.0f}, out[4];
                    film::renderFrame(film::lutParams(p), px, out, 1, 1);
                    const float* q = &lut[((size_t)e[2] * N * N + (size_t)e[1] * N + e[0]) * 3];
                    for (int k = 0; k < 3; ++k) maxd = std::max(maxd, (double)std::fabs(q[k] - std::min(1.0f, std::max(0.0f, out[k]))));
                }
                if (maxd > 1e-5) fail("Camcorder LUT differs from the engine");
            }
        }
        std::printf("Camcorder mode: menu + 15 controls, Gamma (Natural keeps the tone, Video darker mids), tone (black lift, white clip, monotonic) for 4 styles, film settings ignored, noise per frame, chroma bleed, Detail overshoot, format raster, interlace, CCD smear, JPEG Damage, Broken Blocks, Tape Wear, LUT %s\n", ok ? "OK" : "FAIL");
        if (!ok) { std::printf("%s", why.c_str()); ++fails; }
    }
    // ---- 21) film stock table (1.2.0 adds 22 stocks): menu = table, valid presets, B&W stays neutral, orthochromatic film is red-blind
    {
        bool ok = true;
        std::string menu;
        for (size_t i = 0; i < film::kNumDefs; ++i) if (!std::strcmp(film::kDefs[i].name, "stockMenu")) menu = film::kDefs[i].opts;
        std::vector<std::string> shown, items;   // the sorted menu, and the same names in the engine's order
        { size_t a0 = 0; for (;;) { size_t b0 = menu.find('|', a0); shown.push_back(menu.substr(a0, b0 - a0)); if (b0 == std::string::npos) break; a0 = b0 + 1; } }
        items.assign(shown.size(), std::string());
        if ((int)shown.size() == film::kStockMenuCount) for (int i = 0; i < film::kStockMenuCount; ++i) items[(size_t)film::kStockMenuOrder[i]] = shown[(size_t)i];
        ok &= (int)items.size() == film::kNumStocks && film::kNumStocks == 67;
        for (int i = 0; ok && i < film::kNumStocks; ++i) if (items[(size_t)i] != film::kStocks[i].name) { std::printf("  menu/table mismatch at %d\n", i); ok = false; }
        ok &= items[44] == "Fuji Neopan 400" && items[45] == "Kodak Vision3 200T";       // old indices unchanged, new ones appended
        for (int i = 0; i < film::kNumStocks; ++i) {
            const film::Stock& st = film::kStocks[i];
            for (int r = 0; r < 3; ++r) if (std::fabs(st.mix[r * 3] + st.mix[r * 3 + 1] + st.mix[r * 3 + 2] - 1.0f) > 1e-5f) { std::printf("  %s: mix row %d does not sum to 1\n", st.name, r); ok = false; }
            if (std::fabs(st.monoW[0] + st.monoW[1] + st.monoW[2] - 1.0f) > 1e-5f) { std::printf("  %s: mono weights do not sum to 1\n", st.name); ok = false; }
        }
        // render every new stock on colour patches (Negative mode): finite output; B&W stocks give R = G = B
        const int W = 64, H = 8;
        std::vector<float> src((size_t)W * H * 4), dst(src.size());
        for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
            float* q = &src[((size_t)y * W + x) * 4];
            const int k = x / 16;      // red, green, blue, grey patches
            const float lv = 0.05f + 0.8f * (float)y / (H - 1);
            q[0] = (k == 0 || k == 3) ? lv : lv * 0.15f; q[1] = (k == 1 || k == 3) ? lv : lv * 0.15f; q[2] = (k == 2 || k == 3) ? lv : lv * 0.15f; q[3] = 1;
        }
        auto patch = [&](int k) { double s0 = 0; for (int y = 0; y < H; ++y) for (int x = k * 16 + 4; x < k * 16 + 12; ++x) { const float* q = &dst[((size_t)y * W + x) * 4]; s0 += q[0] + q[1] + q[2]; } return s0; };
        double redPan = 0, redOrtho = 0, greyPan = 0, greyOrtho = 0;
        for (int i = 45; i < film::kNumStocks; ++i) {
            Params p; p.mode = film::MODE_NEG_ONLY; p.srcSpace = SRC_REC709; p.negStock = i; p.grainEnable = false; p.halEnable = false; p.instanceSeed = 5;   // Full mode adds the print stock's tint
            renderFrame(p, src.data(), dst.data(), W, H);
            bool fin = true, grey = true;
            for (size_t k = 0; k < dst.size(); k += 4) {
                for (int c = 0; c < 3; ++c) fin &= std::isfinite(dst[k + c]);      // Negative mode is unclamped (out-of-gamut colours < 0)
                if (film::kStocks[i].mono) grey &= std::fabs(dst[k] - dst[k + 1]) < 1e-4f && std::fabs(dst[k + 1] - dst[k + 2]) < 1e-4f;
            }
            {   // the full pipeline (with the print) stays in the display range
                Params f = p; f.mode = film::MODE_FULL;
                std::vector<float> full(dst.size());
                renderFrame(f, src.data(), full.data(), W, H);
                for (size_t k = 0; k < full.size(); k += 4) for (int c = 0; c < 3; ++c) fin &= std::isfinite(full[k + c]) && full[k + c] >= 0.0f && full[k + c] <= 1.0f;
            }
            if (!fin || !grey) { std::printf("  %s: %s\n", film::kStocks[i].name, fin ? "B&W not neutral" : "output not finite / out of range"); ok = false; }
            if (!std::strcmp(film::kStocks[i].name, "Ilford Delta 400")) { redPan = patch(0); greyPan = patch(3); }
            if (!std::strcmp(film::kStocks[i].name, "Ilford Ortho Plus 80")) { redOrtho = patch(0); greyOrtho = patch(3); }
        }
        // saturation compression (Reala Ace): neutrals untouched, the more saturated a colour the stronger the muting;
        // other stocks have it off, so they render exactly as before
        {
            const float g0 = film::satCompFactor(0.4f, 0.4f, 0.4f, 0.5f), lo = film::satCompFactor(0.5f, 0.4f, 0.35f, 0.5f), hi = film::satCompFactor(0.9f, 0.1f, 0.05f, 0.5f);
            const bool sc = g0 == 1.0f && lo < 1.0f && hi < lo && film::satCompFactor(0.9f, 0.1f, 0.05f, 0.0f) == 1.0f;
            int others = 0; for (int i = 0; i < film::kNumStocks; ++i) others += film::kStocks[i].satComp > 0.0f;
            if (!sc || others != 2 || std::strcmp(film::kStocks[65].name, "Fuji Reala Ace") != 0) { std::printf("  saturation compression: factors %g %g %g, stocks using it %d\n", g0, lo, hi, others); ok = false; }
        }
        // Classic Neg: grey shadows lean cyan-green (R lowest), grey highlights lean magenta (G lowest)
        {
            const int Wc = 2; std::vector<float> gs((size_t)Wc * 4), go(gs.size());
            const float lv[2] = {0.02f, 0.7f};
            for (int x = 0; x < Wc; ++x) { gs[x * 4] = gs[x * 4 + 1] = gs[x * 4 + 2] = lv[x]; gs[x * 4 + 3] = 1; }
            Params p; p.mode = film::MODE_NEG_ONLY; p.srcSpace = SRC_REC709; p.negStock = 66; p.grainEnable = false; p.halEnable = false;
            renderFrame(p, gs.data(), go.data(), Wc, 1);
            const bool shadowCyanGreen = go[0] < go[1] && go[0] < go[2], highMagenta = go[5] < go[4] && go[5] < go[6];
            if (!shadowCyanGreen || !highMagenta || std::strcmp(film::kStocks[66].name, "Fuji Classic Neg") != 0) {
                std::printf("  Classic Neg split toning: shadow %g %g %g, highlight %g %g %g\n", go[0], go[1], go[2], go[4], go[5], go[6]); ok = false; }
        }
        const double rp = redPan / greyPan, ro = redOrtho / greyOrtho;
        ok &= ro < rp * 0.6;
        std::printf("stock table: %d stocks, red/grey Delta 400 %.3f vs Ortho Plus 80 %.3f  %s\n", film::kNumStocks, rp, ro, ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }

    // ---- 22) quality review fixes (1.2.0)
    {
        bool ok = true;
        // a) grain radius: the 3-pass fractional box has exactly the requested variance, continuous in sigma
        double prevR = -1;
        for (float sg = 0.05f; sg < 40.0f; sg *= 1.07f) {
            const float R = film::grainRadiusReal(sg, 1.0f);
            const double r = std::floor(R), f = R - r;
            const double v = 3.0 * (r * (r + 1.0) * (2.0 * r + 1.0) / 3.0 + 2.0 * f * (r + 1.0) * (r + 1.0)) / (2.0 * r + 1.0 + 2.0 * f);
            if (std::fabs(v - (double)sg * sg) > 1e-3 * sg * sg || R <= prevR) { std::printf("  grain radius sigma %g -> %g (variance %g)\n", sg, R, v); ok = false; break; }
            prevR = R;
        }
        // b) grain keeps its size relative to the frame: neighbour correlation at 1080p (1 px) ~ at 4K over 2 px
        auto corrAt = [&](int GW, int lag) {
            const int GH = 96; std::vector<float> flat((size_t)GW * GH * 4, 0.4f), o(flat.size());
            for (size_t i = 0; i < (size_t)GW * GH; ++i) flat[4 * i + 3] = 1.0f;
            film::Params p; p.mode = film::MODE_HG_ONLY; p.srcSpace = film::SRC_REC709; p.halEnable = false; p.instanceSeed = 91; p.time = 5; p.grainSat = 0.0f;
            p.grainSize = 2.0f;
            film::renderFrame(p, flat.data(), o.data(), GW, GH);
            double m = 0, v = 0, c = 0; const size_t n = (size_t)GW * GH; size_t cn = 0;
            for (size_t i = 0; i < n; ++i) m += o[4 * i + 1];
            m /= n;
            for (int y = 0; y < GH; ++y) for (int x = 0; x < GW; ++x) { double q = o[4 * ((size_t)y * GW + x) + 1] - m; v += q * q; if (x + lag < GW) { c += q * (o[4 * ((size_t)y * GW + x + lag) + 1] - m); ++cn; } }
            return (c / cn) / (v / n); };
        const double c1080 = corrAt(1920, 1), c4k = corrAt(3840, 2);
        ok &= std::fabs(c1080 - c4k) < 0.08;
        // c) saturated colours: the negative never goes below zero (Negative mode >= encoded 0) and bright ones roll off to white
        {
            const int S = 161, NP = 4; const float pc[NP][3] = {{0.6f,0.1f,0.08f},{0.15f,0.3f,0.08f},{0.01f,0.01f,1},{1,0.01f,0.01f}};
            std::vector<float> src((size_t)S * NP * 4);
            for (int q = 0; q < NP; ++q) { float l = 0.2126f*pc[q][0] + 0.7152f*pc[q][1] + 0.0722f*pc[q][2];
                for (int x = 0; x < S; ++x) { float g = 0.18f / l * std::exp2(-2.0f + 10.0f * x / (S - 1)); float* d = &src[((size_t)q*S + x)*4]; for (int c = 0; c < 3; ++c) d[c] = pc[q][c] * g; d[3] = 1; } }
            std::vector<float> o(src.size());
            const float zero = film::lin2di(0.0f);
            int negs = 0, stuck = 0;
            for (int st = 0; st < film::kNumStocks; ++st) {
                Params p; p.mode = film::MODE_NEG_ONLY; p.srcSpace = film::SRC_LINEAR709; p.negStock = st; p.grainEnable = false; p.halEnable = false;
                renderFrame(p, src.data(), o.data(), S, NP);
                for (size_t k = 0; k < o.size(); k += 4) for (int c = 0; c < 3; ++c) negs += o[k + c] < zero - 1e-5f;
                p.mode = film::MODE_FULL; renderFrame(p, src.data(), o.data(), S, NP);
                for (int q = 0; q < NP; ++q) { const float* d = &o[((size_t)q*S + S - 1)*4]; if (std::min(d[0], std::min(d[1], d[2])) < 0.8f) ++stuck; }   // +8 stops
            }
            if (negs || stuck) { std::printf("  negative channels %d, saturated highlights not rolled off %d\n", negs, stuck); ok = false; }
        }
        // d) Cross-Process grey ramp: its blue used to collapse above +7 stops (0.955 -> 0.085); a dip of 0.003 just below white
        //    remains (the stock's own saturation pulls blue down there), far below one 8-bit step
        float xpDip = 0;
        {
            const int W = 1281; std::vector<float> src((size_t)W * 4), o(src.size());
            for (int x = 0; x < W; ++x) { float v = 0.18f * std::exp2(-10.0f + 20.0f * x / (W - 1)); src[x*4] = src[x*4+1] = src[x*4+2] = v; src[x*4+3] = 1; }
            Params p; p.srcSpace = film::SRC_LINEAR709; p.negStock = 4; p.grainEnable = false; p.halEnable = false;
            renderFrame(p, src.data(), o.data(), W, 1);
            for (int c = 0; c < 3; ++c) { float peak = o[c]; for (int x = 1; x < W; ++x) { peak = std::max(peak, o[x*4+c]); xpDip = std::max(xpDip, peak - o[x*4+c]); } }
            ok &= xpDip < 0.005f;
        }
        // e) Lab Contrast / Color Density: no slope break at mid grey (slope ratio across +-1/16 stop)
        auto slopeRatio = [&](int stock, float lc, float cd) {
            const int W = 5; std::vector<float> src((size_t)W * 4), o(src.size()); const float h = 1.0f / 16.0f;
            for (int x = 0; x < W; ++x) { float v = 0.18f * std::exp2((x - 2) * h); src[x*4] = src[x*4+1] = src[x*4+2] = v; src[x*4+3] = 1; }
            Params p; p.srcSpace = film::SRC_LINEAR709; p.negStock = stock; p.grainEnable = false; p.halEnable = false; p.labContrast = lc; p.colorDensity = cd;
            renderFrame(p, src.data(), o.data(), W, 1);
            auto Y = [&](int x) { return 0.2126f*o[x*4] + 0.7152f*o[x*4+1] + 0.0722f*o[x*4+2]; };
            return (Y(3) - Y(2)) / (Y(2) - Y(1)); };
        // (the print curve alone gives 1.009 here; Cross-Process flips its cast through grey, so Density bends it over ~1/4 stop)
        const float r1 = slopeRatio(19, 1, 0), r2 = slopeRatio(19, -1, 0), r3 = slopeRatio(7, 0, 1), r4 = slopeRatio(20, 0, -1), r5 = slopeRatio(4, 0, 1);
        ok &= std::fabs(r1 - 1) < 0.03f && std::fabs(r2 - 1) < 0.03f && std::fabs(r3 - 1) < 0.02f && std::fabs(r4 - 1) < 0.02f && std::fabs(r5 - 1) < 0.15f;
        std::printf("review fixes: exact grain radius, grain size 1080p %.3f vs 4K %.3f, no negative / stuck saturated colours (67 stocks), Cross-Process largest dip %.4f, slope ratio at mid grey %.3f %.3f %.3f %.3f (Cross-Process %.3f) %s\n",
                    c1080, c4k, xpDip, r1, r2, r3, r4, r5, ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }

    // ---- 23) grain keeps the exposure (mean displayed light) and its texture follows the negative density (1.2.0)
    {
        bool ok = true;
        const int W = 1920, H = 192;             // tall enough that the blur's edge rows do not bias the mean (48 rows: +0.09 stop)
        double worst = 0; const char* worstName = "";
        struct Cfg { const char* name; int stock, gauge, iso, mode; float str, gb, streak; } cfgs[] = {
            {"Portra 160 Strength 3", 7, 2, 1, 0, 3.0f, 0.0f, 0.0f}, {"Vision3 500T 8mm Strength 2", 16, 0, 1, 0, 2.0f, 0.0f, 0.0f},
            {"Phoenix 200 high ISO Strength 3", 57, 2, 2, 0, 3.0f, 0.0f, 0.0f}, {"Tri-X Strength 2, Bright grains 0.6", 19, 1, 1, 0, 2.0f, 0.6f, 0.0f},
            {"Portra 160 8mm, Negative mode", 7, 0, 2, 1, 3.0f, 0.0f, 0.0f}};
        for (auto& cf : cfgs) for (int st = -4; st <= 2; st += 2) {
            std::vector<float> src((size_t)W * H * 4), g(src.size()), n(src.size());
            const float v = 0.18f * std::exp2((float)st);
            for (size_t i = 0; i < (size_t)W * H; ++i) { src[i*4] = src[i*4+1] = src[i*4+2] = v; src[i*4+3] = 1; }
            double lg = 0, ln = 0;
            for (int f = 0; f < 2; ++f) {
                Params p; p.srcSpace = film::SRC_LINEAR709; p.negStock = cf.stock; p.grainGauge = cf.gauge; p.grainIso = cf.iso; p.mode = cf.mode;
                p.grainStrength = cf.str; p.granuleBright = cf.gb; p.grainStreaks = cf.streak; p.halEnable = false; p.time = 3 + f; p.instanceSeed = 7;
                renderFrame(p, src.data(), g.data(), W, H);
                p.grainEnable = false; renderFrame(p, src.data(), n.data(), W, H);
                for (size_t i = 0; i < (size_t)W * H; ++i) for (int c = 0; c < 3; ++c) {
                    auto lin = [&](float e) { return cf.mode == 1 ? (double)film::di2lin(e) : std::pow((double)std::max(e, 0.0f), 2.4); };
                    lg += lin(g[i*4+c]); ln += lin(n[i*4+c]); }
            }
            const double d = std::fabs(std::log2(lg / ln));
            if (d > worst) { worst = d; worstName = cf.name; }
        }
        ok &= worst < 0.05;                      // was up to +1.1 stops in the shadows (Phoenix, high ISO, Strength 3)
        // texture: neighbour correlation over 4 px at 4K, Size 2: clumpier in the shadows (thin negative) than in the highlights
        auto lag4 = [&](int stops) {
            const int W4 = 3840, H4 = 32; std::vector<float> src((size_t)W4 * H4 * 4), o(src.size());
            const float v = 0.18f * std::exp2((float)stops);
            for (size_t i = 0; i < (size_t)W4 * H4; ++i) { src[i*4] = src[i*4+1] = src[i*4+2] = v; src[i*4+3] = 1; }
            Params p; p.srcSpace = film::SRC_LINEAR709; p.negStock = 7; p.grainSize = 2.0f; p.grainSat = 0.0f; p.halEnable = false; p.instanceSeed = 3;
            renderFrame(p, src.data(), o.data(), W4, H4);
            double m = 0; for (size_t i = 0; i < (size_t)W4 * H4; ++i) m += o[i*4+1];
            m /= (double)W4 * H4;
            double c = 0, v2 = 0;
            for (int y = 0; y < H4; ++y) for (int x = 0; x + 4 < W4; ++x) { double a = o[((size_t)y*W4+x)*4+1] - m, b = o[((size_t)y*W4+x+4)*4+1] - m; c += a * b; v2 += a * a; }
            return c / v2; };
        const double sh = lag4(-4), mid = lag4(0), hi = lag4(4);
        ok &= sh > mid + 0.05 && mid > hi + 0.05;
        std::printf("grain exposure: worst mean-light shift %.3f stops (%s); texture lag-4 correlation shadows %.2f > mid %.2f > highlights %.2f %s\n",
                    worst, worstName, sh, mid, hi, ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }

    // 1.4.1 halation: a flat area of any brightness gets no light added (the glow is only around bright areas), and the source is the
    // light that reaches the base: a red light halates much more than a blue one of the same luma, a neutral one as before
    {
        bool ok = true;
        auto render = [&](float r, float g, float b, float bgv, bool wide, std::vector<float>& o, int W, int H) {
            std::vector<float> s((size_t)W * H * 4);
            for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
                float* p = &s[4 * ((size_t)y * W + x)]; const bool in = wide || (x >= W / 2 - 6 && x < W / 2 + 6);
                p[0] = in ? r : bgv; p[1] = in ? g : bgv; p[2] = in ? b : bgv; p[3] = 1.0f; }
            film::Params p; p.mode = film::MODE_HG_ONLY; p.srcSpace = film::SRC_LINEAR709; p.grainEnable = false; p.bloomEnable = false; p.dustStyle = 0;
            o.resize(s.size()); film::renderFrame(p, s.data(), o.data(), W, H); };
        double worstFlat = 0;
        for (float v : {0.3f, 0.5f, 0.7f, 0.85f, 1.0f, 2.0f}) {
            std::vector<float> o; render(v, v, v, v, true, o, 256, 32);
            const float* q = &o[4 * ((size_t)16 * 256 + 128)];
            for (int k = 0; k < 3; ++k) worstFlat = std::max(worstFlat, (double)std::fabs(film::srcDecode(film::SRC_LINEAR709, q[k]) - v));
        }
        ok &= worstFlat < 1e-4;
        // a 12 px bright bar: added red light 4 px beside it, for a red and a blue light with the same luma (and a white one)
        auto beside = [&](float r, float g, float b) { std::vector<float> o; render(r, g, b, 0.02f, false, o, 512, 16);
            return (double)film::srcDecode(film::SRC_LINEAR709, o[4 * ((size_t)8 * 512 + 256 + 6 + 3)]) - 0.02; };
        const float Lr = 0.2126f, Lb = 0.0722f, Y = 0.6f;
        const double red = beside(Y / Lr, 0.0f, 0.0f), blue = beside(0.0f, 0.0f, Y / Lb), white = beside(Y, Y, Y);
        ok &= red > 3.0 * std::max(blue, 1e-6) && white > 0.0;
        std::printf("halation (1.4.1): flat areas unchanged (worst %.1e), red light %.4f vs blue %.4f vs white %.4f beside a bar %s\n", worstFlat, red, blue, white, ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }

    // Bleach Bypass grain styles (1.4.0): the ISO profile is not used, the grain gets stronger, more neutral and crisper with the
    // share of silver kept, and more of it sits in the dense (bright) parts; the mean stays put
    {
        auto stats = [&](float bleach, int iso, float level, double& sd, double& chroma, double& corr1, double& mean) {
            const int GW = 768, GH = 96; std::vector<float> flat((size_t)GW * GH * 4, level), o((size_t)GW * GH * 4);
            for (size_t i = 0; i < (size_t)GW * GH; ++i) flat[4 * i + 3] = 1.0f;
            film::Params p; p.mode = film::MODE_HG_ONLY; p.srcSpace = film::SRC_REC709; p.halEnable = false; p.instanceSeed = 93; p.time = 3;
            p.grainStrength = 2.0f; p.grainBleach = bleach; p.grainIso = iso; p.grainSize = 2.0f;
            film::renderFrame(p, flat.data(), o.data(), GW, GH);
            const size_t n = (size_t)GW * GH; double m = 0, v = 0, c = 0, ch = 0, ml = 0; size_t cn = 0;
            for (size_t i = 0; i < n; ++i) { m += o[4 * i + 1]; ml += std::pow(std::max(o[4 * i + 1], 0.0f), 2.4); }   // mean light (gamma 2.4 out)
            m /= n; ml /= n;
            for (int y = 0; y < GH; ++y) for (int x = 0; x < GW; ++x) {
                const size_t i = (size_t)y * GW + x; const double a = o[4 * i + 1] - m; v += a * a;
                const double dr = o[4 * i] - o[4 * i + 1], db = o[4 * i + 2] - o[4 * i + 1]; ch += dr * dr + db * db;
                if (x + 1 < GW) { c += a * (o[4 * (i + 1) + 1] - m); ++cn; } }
            sd = std::sqrt(v / n); chroma = std::sqrt(ch / n); corr1 = (c / cn) / (v / n); mean = ml; };
        double s0, c0, k0, m0, s3, c3, k3, m3, sf, cf, kf, mf, si, ci, ki, mi, sd, cd, kd, md, sb, cb, kb, mb;
        stats(0.0f, 1, 0.4f, s0, c0, k0, m0);
        stats(0.3f, 1, 0.4f, s3, c3, k3, m3);
        stats(1.0f, 1, 0.4f, sf, cf, kf, mf);
        stats(1.0f, 0, 0.4f, si, ci, ki, mi);          // ISO 50 chosen before: no effect on the bleach grain
        stats(0.0f, 1, 0.08f, sd, cd, kd, md);         // dark / bright: silver adds more where the film is dense
        stats(1.0f, 1, 0.08f, sb, cb, kb, mb);
        double s0b, c0b, k0b, m0b, sfb, cfb, kfb, mfb;
        stats(0.0f, 1, 0.8f, s0b, c0b, k0b, m0b);
        stats(1.0f, 1, 0.8f, sfb, cfb, kfb, mfb);
        bool ok = s0 < s3 && s3 < sf && c3 < c0 && cf < c3 && cf < 0.35 * c0 && kf < k0;
        const bool okIso = std::fabs(si - sf) < 1e-9 && std::fabs(ci - cf) < 1e-9, okDen = (sfb / s0b) > (sb / sd);
        const bool okMean = std::fabs(mf - m0) < 0.01 * m0 && std::fabs(mfb - m0b) < 0.01 * m0b;
        if (!(ok && okIso && okDen && okMean)) std::printf("  bleach grain: base %d iso %d density %d mean %.5f %.5f / %.5f %.5f\n", ok, okIso, okDen, m0, mf, m0b, mfb);
        ok &= okIso && okDen && okMean;
        std::printf("Bleach Bypass grain: grain sd %.4f -> %.4f (30%%) -> %.4f (Full), colour %.4f -> %.4f -> %.4f, neighbour corr %.2f -> %.2f, "
                    "silver gain dark x%.2f / bright x%.2f, ISO ignored, mean kept %s\n", s0, s3, sf, c0, c3, cf, k0, kf, sb / sd, sfb / s0b, ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // Grain Model = Density (1.5.0, physical engine): grain on the developed negative. Measured on flat fields in Negative mode
    // as the scan's grain (the negative's density grain) and that divided by the local gamma (against the picture's own contrast,
    // as when a thin negative is printed up): the Exposure model is the same at every exposure; with Density a dye stock
    // (Portra 400, XP2 Super) has finer grain over-exposed and coarser (against its contrast) under-exposed, a silver stock
    // (Tri-X) coarser grain over-exposed (Ilford / Harman XP2 Super datasheet); at the grey both models give the same grain; the
    // mean stays; black-and-white keeps neutral grain; the Look-based engine and Halation & Grain Only ignore the setting.
    {
        auto flat = [&](const film::Params& base, float stops, double& sd, double& meanLin, double& chroma) {
            const int GW = 384, GH = 96; const size_t n = (size_t)GW * GH; std::vector<float> src(n * 4), o(n * 4);
            const float lin = 0.18f * std::exp2(stops);
            for (size_t i = 0; i < n; ++i) { src[4 * i] = src[4 * i + 1] = src[4 * i + 2] = lin; src[4 * i + 3] = 1.0f; }
            film::Params p = base; p.srcSpace = film::SRC_LINEAR709; p.halEnable = false;
            film::renderFrame(p, src.data(), o.data(), GW, GH);
            double m = 0, ml = 0, v = 0, ch = 0;
            for (size_t i = 0; i < n; ++i) { const double y = film::di2lin(o[4 * i + 1]); m += std::log2(std::max(y, 1e-9)); ml += y; }
            m /= n; ml /= n;
            for (size_t i = 0; i < n; ++i) { const double a = std::log2(std::max((double)film::di2lin(o[4 * i + 1]), 1e-9)) - m; v += a * a;
                const double dr = o[4 * i] - o[4 * i + 1], db = o[4 * i + 2] - o[4 * i + 1]; ch += dr * dr + db * db; }
            sd = std::sqrt(v / n); meanLin = ml; chroma = std::sqrt(ch / n); };
        // grain / local gamma at an exposure (gamma from the grain-free means half a stop either side)
        auto rel = [&](film::Params p, float stops) {
            double sd, m, c, m1, m2, s1, c1; flat(p, stops, sd, m, c);
            film::Params q = p; q.grainEnable = false;
            flat(q, stops - 0.25f, s1, m1, c1); flat(q, stops + 0.25f, s1, m2, c1);
            return sd / ((std::log2(m2) - std::log2(m1)) / 0.5); };
        auto stockIdx = [](const char* nm) { for (int i = 0; i < film::kNumStocks; ++i) if (!std::strcmp(film::kStocks[i].name, nm)) return i; return -1; };
        film::Params b; b.engineMode = 1; b.mode = film::MODE_NEG_ONLY; b.instanceSeed = 31; b.time = 2; b.grainStrength = 1.0f;
        bool ok = true;
        film::Params e = b, d = b; e.grainModel = 0; d.grainModel = 1;
        e.negStock = d.negStock = stockIdx("Kodak Portra 400");                                        // Portra 400 (dye, no granularity chart)
        const double e0 = rel(e, 0.0f), e3 = rel(e, 3.0f), eu = rel(e, -4.0f);
        const double d0 = rel(d, 0.0f), d3 = rel(d, 3.0f), du = rel(d, -4.0f);
        ok &= std::fabs(e3 / e0 - 1.0) < 0.05 && std::fabs(eu / e0 - 1.0) < 0.05;          // Exposure: the same everywhere
        ok &= std::fabs(d0 / e0 - 1.0) < 0.12;                                              // same grain at the grey
        ok &= du > 1.1 * d0;                                                               // dye: coarser under (against its contrast)
        auto absSd = [&](const film::Params& p, float stops) { double sd, m, c; flat(p, stops, sd, m, c); return sd; };
        const double a0 = absSd(d, 0.0f), a3 = absSd(d, 3.0f);
        film::Params x = d; x.negStock = stockIdx("Ilford XP2 Super 400");                                // XP2 Super: chromogenic black-and-white
        const double x0 = absSd(x, 0.0f), x3 = absSd(x, 3.0f);
        film::Params t = d; t.negStock = stockIdx("Kodak Tri-X 400");                                // Tri-X: silver
        const double t0 = absSd(t, 0.0f), t2 = absSd(t, 2.0f);
        ok &= a3 < 0.95 * a0 && x3 < 0.95 * x0 && t2 > 1.1 * t0;
        double sd, me, ce, md, cd, ct;
        flat(e, 0.0f, sd, me, ce); flat(d, 0.0f, sd, md, cd);
        film::Params q = e; q.grainEnable = false; double mq, cq; flat(q, 0.0f, sd, mq, cq);
        ok &= std::fabs(md / mq - 1.0) < 0.01;                                              // the mean stays (1 %)
        flat(t, 0.0f, sd, me, ct); ok &= ct < 1e-6;                                         // black-and-white: neutral grain
        // the Look-based engine and Halation & Grain Only ignore the Grain Model
        bool same = true;
        for (int m = 0; m < 2; ++m) {
            film::Params l = b; l.engineMode = 0; l.mode = m ? film::MODE_HG_ONLY : film::MODE_FULL; l.negStock = 16;
            l.grainModel = 0; film::Params l1 = l; l1.grainModel = 1;
            const int GW = 64, GH = 32; std::vector<float> src((size_t)GW * GH * 4, 0.3f), o0(src.size()), o1(src.size());
            film::renderFrame(l, src.data(), o0.data(), GW, GH); film::renderFrame(l1, src.data(), o1.data(), GW, GH);
            for (size_t i = 0; i < o0.size(); ++i) same &= o0[i] == o1[i];
        }
        ok &= same;
        // Density is the default (parameter and engine)
        for (size_t i = 0; i < film::kNumDefs; ++i) if (!std::strcmp(film::kDefs[i].name, "grainModel")) ok &= film::kDefs[i].def == 1 && film::Params().grainModel == 1;
        std::printf("density grain (1.5.0): grain / gamma, Portra 400 Exposure %.3f / %.3f / %.3f (-4 / 0 / +3 stops), Density %.3f / %.3f / %.3f; "
                    "negative grain at 0 -> +3 stops: Portra %.3f -> %.3f, XP2 %.3f -> %.3f, Tri-X %.3f -> %.3f (+2); mean %+.2f %%; Look-based unchanged %s\n",
                    eu, e0, e3, du, d0, d3, a0, a3, x0, x3, t0, t2, 100.0 * (md / mq - 1.0), ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // Datasheet granularity (kMeasuredGrain): with the default grain settings the negative of a charted stock has the sheet's diffuse
    // rms granularity (sigma D x 1000 through a 48 um aperture, 35mm gauge, 3840 pixels wide) in each layer: at the grey against
    // the values read off the charts, at other exposures against the table; Strength scales it, the mean transmission stays.
    {
        std::map<std::string, double> v; for (size_t i = 0; i < film::kNumDefs; ++i) v[film::kDefs[i].name] = film::kDefs[i].def;
        film::Params P = film::paramsFrom([&](const char* n) { return v.at(n); }, [&](const char* n) { return v.at(n) != 0; }, [&](const char* n) { return (int)v.at(n); }, 3.0, 77u);
        const int GW = 420, GH = 420; const size_t N = (size_t)GW * GH; const double umPx = 24890.0 / 3840.0, rad = 24.0 / umPx; const int m = (int)std::ceil(rad) + 1;
        const float sig = 0.5f * film::kGauge[2].grainSize * film::grainIsoSize(P) * 2.0f, mul[5] = {film::kGrainCoarse, film::kGrainFine, 1.0f, 1.0f, 1.0f};
        film::Plane T(N), f[5];
        for (int j = 0; j < 5; ++j) { f[j].resize(N); const float rr = film::grainRadiusReal(sig * mul[j], 1.0f); film::makeNoiseRad(f[j], T, GW, GH, 77u + j, 999u + 7u * j, 1.0f, rr, rr, 0.0f); }
        std::vector<double> ap; double as = 0;                                              // the aperture, pixels at its edge in part
        for (int y = -m; y <= m; ++y) for (int x = -m; x <= m; ++x) { int c = 0;
            for (int a = 0; a < 8; ++a) for (int b = 0; b < 8; ++b) { const double u = x + (a + 0.5) / 8 - 0.5, w = y + (b + 0.5) / 8 - 0.5; c += u * u + w * w <= rad * rad; }
            ap.push_back(c); as += c; }
        struct C { const char* name; double grey[3]; };
        static const C cs[] = {{"Kodak Vision3 500T", {6.3, 7.6, 19.4}}, {"Kodak Vision3 250D", {6.2, 6.2, 12.7}}, {"Kodak Vision3 200T", {5.9, 6.7, 14.9}}, {"Kodak Vision3 50D", {4.5, 4.5, 8.9}}, {"Cinestill 800T", {6.7, 8.7, 20.2}}};
        bool ok = true; double worst = 0, meanErr = 0, blue = 0, blue2 = 0;
        for (const C& c : cs) for (int st = -4; st <= 4; st += 4) {
            P.negStock = -1; for (int i = 0; i < film::kNumStocks; ++i) if (!std::strcmp(film::kStocks[i].name, c.name)) P.negStock = i;
            const film::Stock& sk = film::kStocks[P.negStock]; film::PhysNeg n = film::physicalNegSetup(P, sk); film::physicalNegSetupGrey(n);
            const int strengths = (&c == cs && st == 0) ? 2 : 1;
            for (int q = 0; q < strengths; ++q) {
                film::Params Q = P; Q.grainStrength = q ? 2.0f : 1.0f; const film::DensityGrain g = film::makeDensityGrain(Q, n, sk, sk.grainMul);
                if (!g.chart) { ok = false; break; }
                const float e = 0.18f * std::exp2((float)st); float d[3] = {e, e, e}; film::physicalNegLayers(n, d); film::physicalNegFinish(n, d);
                std::vector<float> o(3 * N); double tr[3] = {0, 0, 0};
                for (size_t i = 0; i < N; ++i) { float t[3] = {d[0], d[1], d[2]}; film::grainDensity<float>(g, t, f[0][i], f[1][i], f[2][i], f[3][i], f[4][i], 0.0f, 0.0f);
                    for (int k = 0; k < 3; ++k) { o[3 * i + k] = t[k]; tr[k] += std::pow(10.0, -t[k]); } }
                for (int k = 0; k < 3; ++k) {
                    double a = 0, b = 0; size_t cnt = 0;
                    for (int y = m; y < GH - m; y += 3) for (int x = m; x < GW - m; x += 3, ++cnt) { double w = 0; size_t i = 0;
                        for (int dy = -m; dy <= m; ++dy) for (int dx = -m; dx <= m; ++dx) w += ap[i++] * o[3 * ((size_t)(y + dy) * GW + x + dx) + k];
                        w /= as; a += w; b += w * w; }
                    const double rms = 1000.0 * std::sqrt(b / cnt - a / cnt * (a / cnt)) / (q ? 2.0 : 1.0);
                    const double want = st == 0 ? c.grey[k] : 1000.0 * film::grainChartAt(g.chart->sigma[k], d[k] - n.dMin[k]);
                    worst = std::max(worst, std::fabs(rms / want - 1.0)); meanErr = std::max(meanErr, std::fabs(-std::log10(tr[k] / N) - d[k]));
                    if (&c == cs && st == 0 && k == 2) (q ? blue2 : blue) = rms * (q ? 2.0 : 1.0);
                }
            }
        }
        ok &= worst < 0.06 && meanErr < 0.002;
        std::printf("datasheet granularity (48 um, 5 stocks, -4 / 0 / +4 stops, R G B): largest deviation %.1f %%, Vision3 500T blue at grey %.1f (Strength 2: %.1f), mean density %.4f %s\n", 100.0 * worst, blue, blue2, meanErr, ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // Film Sharpness (MTF) (1.5.0, physical engine): each layer's datasheet MTF, light scatter on the layer exposure and
    // the adjacency effect on its density. Measured on low-contrast sine gratings in Negative mode (the scan of the negative):
    // the response with / without, per frequency, against the fitted model of the stock's own chart (gen.py: the chart within a
    // few %), with the frame's pixels per micrometre from the gauge; uniform areas unchanged; an edge gets the adjacency
    // effect's dark / bright borders; a bigger gauge (more pixels per mm of film) softens a pixel-sized detail less.
    {
        bool ok = true;
        auto stockIdx = [](const char* nm) { for (int i = 0; i < film::kNumStocks; ++i) if (!std::strcmp(film::kStocks[i].name, nm)) return i; return -1; };
        film::Params b; b.engineMode = 1; b.srcSpace = film::SRC_LINEAR709; b.mode = film::MODE_NEG_ONLY; b.grainEnable = false; b.halEnable = false;
        b.dustStyle = 0; b.bloomEnable = false; b.weaveStyle = 0; b.fineDetail = 0.0f; b.coarseDetail = 0.0f; b.grainGauge = 0;   // 8mm: 0.33 px / um at 1920
        b.negStock = stockIdx("Kodak Vision3 500T");
        const film::MeasuredStock* ms = film::physicalMeasured("Kodak Vision3 500T");
        ok &= ms != nullptr && film::Params().physicalMtf == 1;
        const double kPi = 3.14159265358979323846;                        // (M_PI is not standard C++: MinGW -std=c++14 lacks it)
        const int W = 1920, H = 2;
        const double pxPerMm = W / film::kGaugeFrameMm[0];
        auto grating = [&](const film::Params& p, double f, int ch) {          // response amplitude of channel ch at f c/mm
            std::vector<float> src((size_t)W * H * 4), o(src.size());
            const double w = 2.0 * kPi * f / pxPerMm;
            for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
                const float v = (float)(0.18 * (1.0 + 0.04 * std::sin(w * x)));
                float* q = &src[((size_t)y * W + x) * 4]; q[0] = q[1] = q[2] = v; q[3] = 1.0f;
            }
            film::renderFrame(p, src.data(), o.data(), W, H);
            double sc = 0, cc = 0, n = 0, mean = 0;
            for (int x = 200; x < W - 200; ++x) { mean += o[(size_t)x * 4 + ch]; n += 1; }
            mean /= n;                                                         // (the window is not a whole number of periods)
            for (int x = 200; x < W - 200; ++x) { const double v = o[(size_t)x * 4 + ch] - mean; sc += v * std::sin(w * x); cc += v * std::cos(w * x); }
            return std::sqrt(sc * sc + cc * cc) * 2.0 / n;
        };
        auto model = [&](int c, double f) {                                   // gen.py mtf_layers: scatter, interimage, adjacency
            auto S = [&](int l) { const float* m = ms->mtf[l];
                return std::exp(-2.0 * kPi * kPi * std::pow(m[1] * 1e-3 * f, 2)) / (1.0 + std::pow(2.0 * kPi * m[0] * 1e-3 * f, 2)); };
            // interimage, small signals (gen.py interimage_small): x_c - m B(f) sum_{j != c} g_j (S_j - mean S), g_j the layer's
            // curve slope at the grey (density per stop), B the inhibitor's diffusion
            const double mean = (S(0) + S(1) + S(2)) / 3.0, B = std::exp(-2.0 * kPi * kPi * std::pow(film::kInterimageDiffusionUm * 1e-3 * f, 2));
            double X[3], tot = 0;
            for (int j = 0; j < 3; ++j) { X[j] = (ms->curve[j][41] - ms->curve[j][39]) / 0.5 * (S(j) - mean); tot += X[j]; }
            const float* m = ms->mtf[c];
            return (S(c) - ms->interimage * B * (tot - X[c])) * (1.0 + m[2] * (1.0 - std::exp(-2.0 * kPi * kPi * std::pow(m[3] * 1e-3 * f, 2))));
        };
        film::Params off = b; off.physicalMtf = 0;
        std::string rep;
        double worst = 0;
        for (double f : {5.0, 10.0, 20.0, 40.0})
            for (int c = 0; c < 3; ++c) {
                const double r = grating(b, f, c) / grating(off, f, c), m = model(c, f);
                worst = std::max(worst, std::fabs(r - m));
                if (c == 1) { char t[64]; std::snprintf(t, sizeof t, " %g: %.3f (model %.3f)", f, r, m); rep += t; }
            }
        ok &= worst < 0.04;
        // uniform field: unchanged
        double flat = 0;
        {
            std::vector<float> src((size_t)64 * 16 * 4), a(src.size()), e(src.size());
            for (size_t i = 0; i < src.size(); ++i) src[i] = (i % 4 == 3) ? 1.0f : 0.3f;
            film::renderFrame(b, src.data(), a.data(), 64, 16); film::renderFrame(off, src.data(), e.data(), 64, 16);
            for (size_t i = 0; i < a.size(); ++i) flat = std::max(flat, (double)std::fabs(a[i] - e[i]));
        }
        ok &= flat < 1e-5;
        // edge: the scan (Negative mode) is a positive; next to the edge the dark side gets darker and the bright side brighter
        float ed[4];
        {
            std::vector<float> src((size_t)W * H * 4), a(src.size()), e(src.size());
            for (int i = 0; i < W * H; ++i) { const float v = (i % W) < W / 2 ? 0.06f : 0.6f; src[4 * i] = src[4 * i + 1] = src[4 * i + 2] = v; src[4 * i + 3] = 1.0f; }
            film::renderFrame(b, src.data(), a.data(), W, H); film::renderFrame(off, src.data(), e.data(), W, H);
            const int x0 = W / 2, d = 12;                                    // 12 px = 36 um: inside the adjacency length, past the scatter
            ed[0] = a[4 * (x0 - d) + 1]; ed[1] = e[4 * (x0 - d) + 1]; ed[2] = a[4 * (x0 + d) + 1]; ed[3] = e[4 * (x0 + d) + 1];
            ok &= ed[0] < ed[1] - 0.002f && ed[2] > ed[3] + 0.002f;
            ok &= std::fabs(a[4 * 100 + 1] - e[4 * 100 + 1]) < 1e-5f && std::fabs(a[4 * (W - 100) + 1] - e[4 * (W - 100) + 1]) < 1e-5f;
        }
        // gauge: a detail of a fixed pixel size (6 px period) is softened less on 65mm than on 8mm
        double g8, g65;
        {
            const double f8 = pxPerMm / 6.0;                                  // c/mm on 8mm for a 6 px period
            film::Params p65 = b; p65.grainGauge = 4; film::Params o65 = off; o65.grainGauge = 4;
            g8 = grating(b, f8, 1) / grating(off, f8, 1);
            g65 = grating(p65, f8, 1) / grating(o65, f8, 1);                 // same pixel frequency (grating() takes c/mm on 8mm)
            ok &= g8 < g65 - 0.1 && g65 < 1.0 + 0.35;                              // at most the adjacency boost (k <= 0.35 here)
        }
        std::printf("film MTF (1.5.0): Vision3 500T on 8mm, green layer response%s; all layers within %.3f of the model; flat %.1e; "
                    "edge %.3f | %.3f (Off %.3f | %.3f); 6 px detail 8mm %.3f, 65mm %.3f %s\n",
                    rep.c_str(), worst, flat, ed[0], ed[2], ed[1], ed[3], g8, g65, ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // Interimage (1.5.0): DIR inhibition between layers following each layer's developed density (PhysicalFilm.h
    // physicalNegCurves). Neutral exposures keep the charted curves; colour gains most in the mid-tones, little in the toe;
    // with diffusion large areas gain more than fine colour detail, and the inhibitor crosses a colour edge.
    {
        using namespace film;
        bool ok = true;
        auto stockIdx = [](const char* nm) { for (int i = 0; i < kNumStocks; ++i) if (!std::strcmp(kStocks[i].name, nm)) return i; return -1; };
        // neutral ramps: identical with and without interimage, every datasheet stock
        double neutral = 0;
        for (int i = 0; i < kNumMeasuredStocks; ++i) {
            Params p; p.engineMode = 1;
            PhysNeg n = physicalNegSetup(p, kStocks[stockIdx(kMeasuredStocks[i].name)]), n0 = n; n0.ii = 0.0f;
            ok &= (n.ii != 0.0f) == (kMeasuredStocks[i].interimage > 0.0f) && (n.ii < 0.0f) == (kMeasuredStocks[i].reversal && n.ii != 0.0f);
            for (int k = -40; k <= 40; ++k) {
                float a[3], e[3];
                for (int c = 0; c < 3; ++c) a[c] = e[c] = 0.18f * std::exp2(k * 0.25f);
                physicalNegLayers(n, a); physicalNegLayers(n0, e);
                for (int c = 0; c < 3; ++c) neutral = std::max(neutral, (double)std::fabs(a[c] - e[c]));
            }
        }
        ok &= neutral < 1e-5;
        // colour gain by exposure level: density chroma (distance from the neutral of the same mean log exposure) with / without
        float gain[3]; const int lv[3] = {-6, 0, 4};
        Params p; p.engineMode = 1; p.negStock = stockIdx("Kodak Vision3 500T");
        const PhysNeg n = physicalNegSetup(p, kStocks[p.negStock]); PhysNeg n0 = n; n0.ii = 0.0f;
        for (int t = 0; t < 3; ++t) {
            float ch[2];
            for (int w = 0; w < 2; ++w) {
                const PhysNeg& m = w ? n : n0;
                float v[3] = {0.18f * std::exp2((float)lv[t]) * 1.6f, 0.18f * std::exp2((float)lv[t]) * 0.9f, 0.18f * std::exp2((float)lv[t]) * 0.55f};
                physicalNegExpose(m, v); physicalNegLog(m, v);
                const float s = (v[0] + v[1] + v[2]) / 3.0f;
                float x[3] = {v[0], v[1], v[2]}, F[3]; physicalNegField(m, x, F); physicalNegCurves(m, x, F);
                double q = 0; for (int c = 0; c < 3; ++c) q += std::pow(x[c] - physicalNegCurve(m, c, s), 2);
                ch[w] = (float)std::sqrt(q);
            }
            gain[t] = ch[1] / std::max(ch[0], 1e-6f);
        }
        ok &= gain[1] > 1.2f && gain[0] < gain[1] - 0.1f && gain[0] >= 1.0f && gain[2] >= 1.0f;
        // diffusion (8mm: 25 um = 8.3 px): red / cyan stripes of 4 px vs the same colours as large areas, film MTF off
        const int W = 1920, H = 2;
        Params b; b.engineMode = 1; b.srcSpace = SRC_LINEAR709; b.mode = MODE_NEG_ONLY; b.grainEnable = false; b.halEnable = false;
        b.dustStyle = 0; b.bloomEnable = false; b.weaveStyle = 0; b.fineDetail = 0.0f; b.coarseDetail = 0.0f; b.grainGauge = 0;
        b.negStock = p.negStock; b.physicalMtf = 0;
        Params b0 = b; b0.physicalDirSize = 0.0f;
        auto render = [&](const Params& q, int kind, std::vector<float>& o) {
            std::vector<float> src((size_t)W * H * 4); o.assign(src.size(), 0.0f);
            for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
                float* r = &src[((size_t)y * W + x) * 4];
                const bool red = kind == 0 ? ((x / 2) & 1) : kind == 1 ? x < W / 2 : x < W / 2;
                if (kind == 2 && !red) { r[0] = r[1] = r[2] = 0.18f; }
                else if (red) { r[0] = 0.40f; r[1] = 0.12f; r[2] = 0.10f; } else { r[0] = 0.08f; r[1] = 0.22f; r[2] = 0.26f; }
                r[3] = 1.0f;
            }
            renderFrame(q, src.data(), o.data(), W, H);
        };
        auto chroma = [&](const std::vector<float>& o, int x) { const float* r = &o[(size_t)x * 4]; return r[0] - 0.5f * (r[1] + r[2]); };
        std::vector<float> sA, sB, lA, lB, eA, eB;
        render(b, 0, sA); render(b0, 0, sB); render(b, 1, lA); render(b0, 1, lB); render(b, 2, eA); render(b0, 2, eB);
        double stripe = 0, stripe0 = 0;                      // red-minus-cyan swing of the stripes
        for (int x = 400; x < 1500; x += 4) { stripe += chroma(sA, x + 2) - chroma(sA, x); stripe0 += chroma(sB, x + 2) - chroma(sB, x); }
        const float large = chroma(lA, 300) - chroma(lA, 1600), large0 = chroma(lB, 300) - chroma(lB, 1600);
        const double fine = stripe / stripe0;
        ok &= std::fabs(large - large0) < 1e-4f && fine < 0.97;
        // colour edge red | grey: 8 px into the grey side the inhibitor from the red side shows; without diffusion none
        const float edge = chroma(eA, W / 2 + 8) - chroma(eA, W - 100), edge0 = chroma(eB, W / 2 + 8) - chroma(eB, W - 100);
        ok &= std::fabs(edge0) < 1e-5f && std::fabs(edge) > 1e-3f;
        std::printf("interimage (1.5.0): neutral ramps max change %.1e; Vision3 500T colour gain toe %.2f mid %.2f high %.2f; "
                    "4 px colour stripes keep %.2f of their undiffused colour, large areas %.4f vs %.4f; red | grey edge +8 px %.4f (%.1e) %s\n",
                    neutral, gain[0], gain[1], gain[2], fine, large, large0, edge, edge0, ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // NaN / infinite input pixels (a broken upstream node or file): no crash (a NaN used to index the datasheet curve tables
    // far out of range), and the bad pixel does not spread along the blurs' running sums into a streak.
    {
        const int W = 96, H = 48;
        bool ok = true; int bad = 0; double worst = 0;
        for (int variant = 0; variant < 8; ++variant) {
            film::Params p; p.instanceSeed = 3; p.time = 2; p.engineMode = variant & 1; p.negStock = (variant & 2) ? 8 : 20;
            p.mode = (variant >> 1) == 3 ? film::MODE_HG_ONLY : ((variant >> 2) ? film::MODE_NEG_ONLY : film::MODE_FULL);
            p.bloomEnable = true; p.auraStrength = 0.5f; p.fineDetail = 0.4f; p.coarseDetail = 0.3f; p.physicalDir = 0.6f;
            std::vector<float> src((size_t)W * H * 4), clean, dirty((size_t)W * H * 4), a((size_t)W * H * 4), b((size_t)W * H * 4);
            for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) {
                float* q = &src[((size_t)y * W + x) * 4];
                const float v = (x > 30 && x < 50 && y > 10 && y < 30) ? 4.0f : 0.1f + 0.002f * x;
                for (int c = 0; c < 3; ++c) q[c] = film::srcEncode(p.srcSpace, v * (1.0f - 0.2f * c));
                q[3] = 1.0f;
            }
            clean = src;
            const float nanv = std::numeric_limits<float>::quiet_NaN(), inf = std::numeric_limits<float>::infinity();
            const int px[3][2] = {{10, 5}, {70, 20}, {40, 40}};
            for (int k = 0; k < 3; ++k) { float* q = &src[((size_t)px[k][1] * W + px[k][0]) * 4]; q[0] = k == 0 ? nanv : (k == 1 ? inf : -inf); q[1] = k == 0 ? nanv : inf; q[2] = k == 0 ? nanv : -inf; }   // 0: NaN, 1 / 2: infinities
            for (int k = 0; k < 3; ++k) { float* q = &clean[((size_t)px[k][1] * W + px[k][0]) * 4]; q[0] = q[1] = q[2] = 0.0f; }
            film::renderFrame(p, src.data(), a.data(), W, H);
            film::renderFrame(p, clean.data(), b.data(), W, H);
            for (size_t i = 0; i < a.size(); ++i) {
                if (!std::isfinite(a[i])) { ++bad; continue; }
                const size_t pix = i / 4; const int x = (int)(pix % W), y = (int)(pix / W);
                bool nearBad = false;      // pixels within the blur reach of the clamped (huge) infinite pixels may differ
                for (int k = 0; k < 3; ++k) nearBad |= std::abs(x - px[k][0]) < 30 && std::abs(y - px[k][1]) < 30 && k != 0;
                if (!nearBad) worst = std::max(worst, (double)std::fabs(a[i] - b[i]));
            }
        }
        ok = bad == 0 && worst < 1e-5;
        std::printf("NaN / Inf input pixels: %d non-finite outputs, NaN pixel = black pixel (max diff %.1e) %s\n", bad, worst, ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // Windows file names: the Save To path is UTF-8 (OpenFX) and is converted to UTF-16 for _wfopen; the home folder back to UTF-8
    {
        bool ok = true;
        const std::string ko = "C:\\Users\\\xEC\x86\xA1\xEC\x9D\xB8\xEC\x84\xAD\\LUT \xF0\x9F\x8E\x9E.cube";   // Korean name + an emoji (surrogate pair)
        std::u16string w;
        ok &= film::utf8ToUtf16(ko, w) && film::utf16ToUtf8(w) == ko;
        ok &= ko.size() == 32 && w.size() == 24;          // 3 Korean letters: 3 bytes -> 1 unit each; emoji: 4 bytes -> 2 units
        ok &= w[9] == (char16_t)0xC1A1;                    // U+C1A1
        ok &= !film::utf8ToUtf16(std::string("\xC0\xAF"), w) && !film::utf8ToUtf16(std::string("\xED\xA0\x80"), w) && !film::utf8ToUtf16(std::string("abc\xE2\x82"), w);
        // the file is written through the same path on every system
        const std::string path = "openfilm_test_\xED\x95\x9C\xEA\xB8\x80.cube";
        ok &= film::writeTextFile(path, "x\n");
        { FILE* f = film::openFileUtf8(path, "rb"); ok &= f != nullptr; if (f) std::fclose(f); }
        std::remove(path.c_str());
        std::printf("UTF-8 file names (Korean folder names on Windows): %s\n", ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // default Look: a new instance starts on Vision3 500T; the parameter defaults stay the 1.4.1 ones (older projects keep their values)
    {
        bool ok = true;
        auto findDef = [](const char* n) -> const film::ParamDef* { for (size_t i = 0; i < film::kNumDefs; ++i) if (!std::strcmp(film::kDefs[i].name, n)) return &film::kDefs[i]; return nullptr; };
        auto option = [&](const char* n, int idx) { const film::ParamDef* d = findDef(n); std::string all = d && d->opts ? d->opts : "", out; int k = 0;
            for (size_t st = 0;; ++k) { const size_t e = all.find('|', st); if (k == idx) { out = all.substr(st, e == std::string::npos ? std::string::npos : e - st); break; } if (e == std::string::npos) break; st = e + 1; }
            return out; };
        ok &= option("lookPreset", film::kDefaultLook) == "Vision3 500T";
        int stock = -1, engine = -1;
        for (const film::LookSet* q = film::kLooks[film::kDefaultLook]; q->name; ++q) { if (!std::strcmp(q->name, "negStock")) stock = (int)q->v; if (!std::strcmp(q->name, "engineMode")) engine = (int)q->v; }
        ok &= stock >= 0 && stock < film::kNumStocks && !std::strcmp(film::kStocks[stock].name, "Kodak Vision3 500T") && engine == 1;
        ok &= option("stockMenu", film::engineToMenu(film::kStockMenuOrder, film::kStockMenuCount, stock)) == "Kodak Vision3 500T";
        // the saved defaults are unchanged: Look Custom, Stock Neutral, Film Engine Physical density
        ok &= findDef("lookPreset")->def == 0 && findDef("stockMenu")->def == 0 && findDef("engineMode")->def == 1;
        // new-instance test: every value at its default -> true; one changed value or a keyframed parameter -> false
        auto atDef = [](const film::ParamDef& d, double& v) { v = d.def; return true; };
        ok &= film::allAtDefaults(atDef);
        for (const char* n : {"camExposure", "useGpu", "srcMenu", "stockMenu", "weaveStyle", "dustEnable"}) {
            const film::ParamDef* changed = findDef(n);
            ok &= !film::allAtDefaults([&](const film::ParamDef& d, double& v) { v = &d == changed ? d.def + (d.type == film::PT_B ? (d.def ? -1 : 1) : 1) : d.def; return true; });
            ok &= !film::allAtDefaults([&](const film::ParamDef& d, double& v) { v = d.def; return &d != changed; });
        }
        // a value set by the Look is a change: an instance on the default Look is not taken as new again
        ok &= !film::allAtDefaults([&](const film::ParamDef& d, double& v) { v = d.def;
            for (const film::LookSet* q = film::kLooks[film::kDefaultLook]; q->name; ++q) if (!std::strcmp(film::lookParamName(q->name), d.name)) v = film::lookParamValue(q->name, q->v);
            if (!std::strcmp(d.name, "lookPreset")) v = film::kDefaultLook;
            return true; });
        std::printf("default Look: new instance on Vision3 500T, saved defaults unchanged %s\n", ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // exposure (root-polynomial): neutrals stay neutral, exposure proportional to light, out-of-gamut / black / huge inputs
    // finite and never negative light
    {
        bool ok = true;
        float worstNeutral = 0.0f, worstScale = 0.0f;
        for (int i = 0; i < film::kNumMeasuredStocks; ++i) {
            const film::MeasuredStock& m = film::kMeasuredStocks[i];
            int si = -1; for (int s = 0; s < film::kNumStocks; ++s) if (!std::strcmp(film::kStocks[s].name, m.name)) si = s;
            film::Params p; p.engineMode = 1; p.negStock = si;
            const film::PhysNeg n = film::physicalNegSetup(p, film::kStocks[si]);
            for (float g : {0.0005f, 0.18f, 1.0f, 40.0f}) {
                float v[3] = {g, g, g}; film::physicalNegExpose(n, v);
                for (int c = 0; c < 3; ++c) worstNeutral = std::max(worstNeutral, std::fabs(v[c] / g - 1.0f));
            }
            const float cols[5][3] = {{0.8f, 0.1f, 0.05f}, {0.05f, 0.5f, 0.1f}, {0.02f, 0.05f, 0.6f}, {0.9f, 0.7f, 0.02f}, {0.3f, 0.02f, 0.4f}};
            for (const auto& col : cols) {
                float a[3] = {col[0], col[1], col[2]}, b[3] = {col[0] * 8.0f, col[1] * 8.0f, col[2] * 8.0f};
                film::physicalNegExpose(n, a); film::physicalNegExpose(n, b);
                for (int c = 0; c < 3; ++c) worstScale = std::max(worstScale, std::fabs(b[c] - 8.0f * a[c]) / std::max(8.0f * a[c], 1e-3f));
            }
            const float odd[5][3] = {{1.0f, -0.3f, 0.0f}, {-0.2f, -0.1f, 2.0f}, {0.0f, 0.0f, 0.0f}, {-1.0f, -1.0f, -1.0f}, {65504.0f, 0.0f, 1.0f}};
            for (const auto& col : odd) {
                float v[3] = {col[0], col[1], col[2]}; film::physicalNegExpose(n, v);
                for (int c = 0; c < 3; ++c) ok &= std::isfinite(v[c]) && v[c] >= 0.0f;
            }
        }
        ok &= worstNeutral < 1e-5f && worstScale < 1e-5f;
        std::printf("exposure (root-polynomial): neutrals max %.1e, x8 light max %.1e, odd inputs finite %s\n", worstNeutral, worstScale, ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    std::printf(fails ? "FAILED (%d)\n" : "ALL OK\n", fails);
    return fails ? 1 : 0;
}

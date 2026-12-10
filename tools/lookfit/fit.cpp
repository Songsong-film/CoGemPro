// CoGem Pro 1.4.0: fits the physical engine's controls to what a Look's Lab / Print settings did in the Look-based engine.
//   For each Look: target = physical picture of its stock + (Look-based picture with its Lab / Print controls - the same without them),
//   measured on a ColorChecker and a grey ramp in CIELAB. Nelder-Mead over exposure, contrast, printer lights, preflash and bleach
//   bypass with a small penalty that keeps the values near their defaults (the controls overlap: equal lights act like exposure).
//   build: g++ -std=c++14 -O2 -pthread -I../../src fit.cpp -o fit      run: ./fit        (every Look: physical vs Look-based)
//                                                                       ./fit fit    (also fits the original Looks, 16..23)
#include "FilmEngine.h"
#include "ParamTable.h"
#include "ParamRead.h"
#include <cstdio>
#include <map>
#include <string>
#include <functional>
using namespace film;
// ColorChecker 24, scene-linear Rec.709 (average of the BabelColor measurements)
static const float cc[24][3] = {
    {0.172494f, 0.083743f, 0.057571f},
    {0.548178f, 0.298453f, 0.216945f},
    {0.110267f, 0.196753f, 0.335872f},
    {0.103826f, 0.150239f, 0.052111f},
    {0.224416f, 0.217724f, 0.430201f},
    {0.123156f, 0.519044f, 0.404412f},
    {0.716891f, 0.198953f, 0.027130f},
    {0.064991f, 0.106239f, 0.392506f},
    {0.541763f, 0.088282f, 0.120261f},
    {0.104213f, 0.043815f, 0.139564f},
    {0.354648f, 0.507848f, 0.048225f},
    {0.780513f, 0.354005f, 0.021496f},
    {0.023406f, 0.049153f, 0.291647f},
    {0.065246f, 0.301891f, 0.064494f},
    {0.429371f, 0.031884f, 0.040169f},
    {0.856848f, 0.575321f, 0.007837f},
    {0.503179f, 0.088870f, 0.305488f},
    {-0.028576f, 0.248956f, 0.383000f},
    {0.916407f, 0.915396f, 0.870475f},
    {0.581967f, 0.591080f, 0.583908f},
    {0.355247f, 0.360932f, 0.358935f},
    {0.187579f, 0.192347f, 0.191732f},
    {0.087071f, 0.090062f, 0.090828f},
    {0.032070f, 0.031931f, 0.032586f}};
static const int NR = 21, NP = 24 + NR;
static const int PW = 12;                                   // patch size
static std::vector<float> srcImg; static int IW, IH;

static void buildImage() {
    IW = 10 * PW; IH = 5 * PW; srcImg.assign((size_t)IW * IH * 4, 0.0f);
    for (int p = 0; p < NP; ++p) {
        float v[3];
        if (p < 24) for (int k = 0; k < 3; ++k) v[k] = cc[p][k] < 0.0f ? 0.0f : cc[p][k];
        else { float s = -7.0f + 11.0f * (p - 24) / (NR - 1); for (int k = 0; k < 3; ++k) v[k] = 0.18f * std::exp2(s); }
        const int px = (p % 10) * PW, py = (p / 10) * PW;
        for (int y = 0; y < PW; ++y) for (int x = 0; x < PW; ++x) { float* o = &srcImg[4 * ((size_t)(py + y) * IW + px + x)]; for (int k = 0; k < 3; ++k) o[k] = v[k]; o[3] = 1.0f; }
    }
}
static const ParamDef* defOf(const std::string& n) { for (size_t i = 0; i < kNumDefs; ++i) if (n == kDefs[i].name) return &kDefs[i]; return nullptr; }
typedef std::map<std::string, double> Ov;
static Params makeParams(const Ov& ov) {
    auto gd = [&](const char* n) { auto it = ov.find(n); if (it != ov.end()) return it->second; const ParamDef* d = defOf(n); return d ? d->def : 0.0; };
    Params P = paramsFrom([&](const char* n) { return gd(n); }, [&](const char* n) { return gd(n) != 0.0; }, [&](const char* n) { return (int)std::lround(gd(n)); }, 0.0, 1u);
    P.srcSpace = SRC_LINEAR709; P.halEnable = false; P.bloomEnable = false; P.grainEnable = false; P.dustStyle = 0; P.hairStyle = 0; P.scratchStyle = 0;
    P.auraStrength = 0; P.weaveStyle = 0; P.breathStyle = 0; P.fineDetail = 0; P.coarseDetail = 0;
    return P;
}
struct Lab { double L, a, b; };
static Lab toLab(float r, float g, float b) {
    auto lin = [](float v) { v = v < 0 ? 0 : (v > 1 ? 1 : v); return (double)std::pow(v, 2.4f); };
    const double R = lin(r), G = lin(g), B = lin(b);
    const double X = 0.4124564 * R + 0.3575761 * G + 0.1804375 * B, Y = 0.2126729 * R + 0.7151522 * G + 0.0721750 * B, Z = 0.0193339 * R + 0.1191920 * G + 0.9503041 * B;
    auto f = [](double t) { return t > 216.0 / 24389.0 ? std::cbrt(t) : (24389.0 / 27.0 * t + 16.0) / 116.0; };
    const double fx = f(X / 0.95047), fy = f(Y), fz = f(Z / 1.08883);
    return {116.0 * fy - 16.0, 500.0 * (fx - fy), 200.0 * (fy - fz)};
}
static std::vector<Lab> render(const Ov& ov) {
    const Params P = makeParams(ov); std::vector<float> o(srcImg.size());
    renderFrame(P, srcImg.data(), o.data(), IW, IH);
    std::vector<Lab> r(NP);
    for (int p = 0; p < NP; ++p) { const int px = (p % 10) * PW + PW / 2, py = (p / 10) * PW + PW / 2; const float* q = &o[4 * ((size_t)py * IW + px)]; r[p] = toLab(q[0], q[1], q[2]); }
    return r;
}
static double dE(const std::vector<Lab>& a, const std::vector<Lab>& b, double* ramp = nullptr, double* chart = nullptr) {
    double s = 0, sr = 0, sc = 0;
    for (int p = 0; p < NP; ++p) { const double d = std::sqrt((a[p].L - b[p].L) * (a[p].L - b[p].L) + (a[p].a - b[p].a) * (a[p].a - b[p].a) + (a[p].b - b[p].b) * (a[p].b - b[p].b)); s += d; (p < 24 ? sc : sr) += d; }
    if (ramp) *ramp = sr / NR; if (chart) *chart = sc / 24;
    return s / NP;
}
struct Var { const char* name; double lo, hi, start, step; };
static std::vector<Var> vars = {
    {"physicalExposure", -1.5, 1.5, 0, 0.3}, {"physicalNegContrast", 0.6, 1.4, 1, 0.1}, {"physicalPrintExposure", -2, 2, 0, 0.3}, {"physicalPrintContrast", 0.6, 1.4, 1, 0.1},
    {"pLightR", -12, 12, 0, 2}, {"pLightG", -12, 12, 0, 2}, {"pLightB", -12, 12, 0, 2}, {"physicalPreflash", 0, 10, 0, 1.5}, {"physicalPrintBleach", 0, 1, 0, 0.2}, {"physicalNegBleach", 0, 1, 0, 0.2}};
static Ov lookOv(int idx) { Ov ov; for (const LookSet* s = kLooks[idx]; s && s->name; ++s) ov[s->name] = s->v; return ov; }
static Ov withTheta(Ov base, const std::vector<double>& th) {
    base["engineMode"] = 1;
    for (size_t i = 0; i < vars.size(); ++i) base[vars[i].name] = std::min(std::max(th[i], vars[i].lo), vars[i].hi);
    return base;
}
static double REG = 2.0;
static double reg(const std::vector<double>& th) { double s = 0; for (size_t i = 0; i < vars.size(); ++i) { const double r = (std::min(std::max(th[i], vars[i].lo), vars[i].hi) - vars[i].start) / (0.5 * (vars[i].hi - vars[i].lo)); s += r * r; } return REG * s / vars.size(); }
static std::vector<double> nelder(const Ov& base, const std::vector<Lab>& target, double& best, std::vector<double> x0) {
    const int n = (int)vars.size();
    std::vector<std::vector<double>> sx(n + 1, x0); std::vector<double> f(n + 1);
    for (int i = 0; i < n; ++i) sx[i + 1][i] += vars[i].step;
    auto ev = [&](const std::vector<double>& th) { return dE(render(withTheta(base, th)), target) + reg(th); };
    for (int i = 0; i <= n; ++i) f[i] = ev(sx[i]);
    for (int it = 0; it < 900; ++it) {
        std::vector<int> o(n + 1); for (int i = 0; i <= n; ++i) o[i] = i;
        std::sort(o.begin(), o.end(), [&](int a, int b) { return f[a] < f[b]; });
        std::vector<std::vector<double>> s2; std::vector<double> f2; for (int i : o) { s2.push_back(sx[i]); f2.push_back(f[i]); } sx = s2; f = f2;
        if (f[n] - f[0] < 1e-5) break;
        std::vector<double> c(n, 0.0); for (int i = 0; i < n; ++i) for (int k = 0; k < n; ++k) c[k] += sx[i][k] / n;
        auto pt = [&](double t) { std::vector<double> p(n); for (int k = 0; k < n; ++k) p[k] = c[k] + t * (sx[n][k] - c[k]); return p; };
        auto clampv = [&](std::vector<double> p) { for (int k = 0; k < n; ++k) p[k] = std::min(std::max(p[k], vars[k].lo), vars[k].hi); return p; };
        std::vector<double> xr = clampv(pt(-1)); double fr = ev(xr);
        if (fr < f[0]) { std::vector<double> xe = clampv(pt(-2)); double fe = ev(xe); if (fe < fr) { sx[n] = xe; f[n] = fe; } else { sx[n] = xr; f[n] = fr; } }
        else if (fr < f[n - 1]) { sx[n] = xr; f[n] = fr; }
        else { std::vector<double> xc = clampv(pt(fr < f[n] ? -0.5 : 0.5)); double fc = ev(xc);
               if (fc < std::min(fr, f[n])) { sx[n] = xc; f[n] = fc; }
               else for (int i = 1; i <= n; ++i) { for (int k = 0; k < n; ++k) sx[i][k] = sx[0][k] + 0.5 * (sx[i][k] - sx[0][k]); f[i] = ev(sx[i]); } }
    }
    int b = 0; for (int i = 1; i <= n; ++i) if (f[i] < f[b]) b = i;
    best = f[b]; return sx[b];
}
int main(int argc, char** argv) {
    buildImage();
    const bool fit = argc > 1 && std::string(argv[1]) == "fit";
    for (int idx = 1; idx < kNumLooks; ++idx) {
        Ov base = lookOv(idx);
        // the original Looks had these Push/Pull values before 1.4.0 (they now set 0, as Push/Pull is a development control in the physical engine)
        static const double origPush[8] = {0.4, -0.3, -0.4, 0.0, -0.2, 0.6, 0.2, 0.4};
        if (idx >= 16) base["pushPull"] = origPush[idx - 16];
        // the Look-based picture is the target: without the physical values the Look now carries (printer lights also act in the Look-based Lab)
        Ov lb = base; lb["engineMode"] = 0; lb.erase("printerInvert"); for (const Var& v : vars) lb.erase(v.name);
        // the Look's grading = the look-based picture with its lab / print controls minus the one without them; the target is that change
        // on top of the physical engine's own picture of the stock (the engines differ by themselves, which is not the Look)
        Ov nl = lb; for (const char* n : {"neutralize", "richness", "vibrance", "colorDensity", "labContrast", "pushPull", "defog", "splitIntensity", "splitHue", "splitHi", "splitSh", "splitPivot", "splitDead", "printSystem", "printStyle"}) nl.erase(n);
        std::vector<double> th0; for (const Var& v : vars) th0.push_back(v.start);
        Ov pb = base; for (const char* n : {"neutralize", "richness", "vibrance", "colorDensity", "labContrast", "pushPull", "defog", "splitIntensity", "splitHue", "splitHi", "splitSh", "splitPivot", "splitDead"}) pb.erase(n);
        const std::vector<Lab> LB = render(lb), LN = render(nl), P0 = render(withTheta(pb, th0));
        std::vector<Lab> target(NP);
        for (int p = 0; p < NP; ++p) target[p] = {P0[p].L + (LB[p].L - LN[p].L), P0[p].a + (LB[p].a - LN[p].a), P0[p].b + (LB[p].b - LN[p].b)};
        base = pb;
        double r0, c0; const double e0 = dE(render(withTheta(base, th0)), target, &r0, &c0);
        std::printf("look %2d: grading not applied  dE %.2f (chart %.2f, ramp %.2f)", idx, e0, c0, r0);
        if (fit && idx >= 16) {
            double best = 0; std::vector<double> th = nelder(base, target, best, th0);
            th = nelder(base, target, best, th);
            double r1, c1; dE(render(withTheta(base, th)), target, &r1, &c1);
            for (double& v : th) v = std::round(v * 100.0) / 100.0;                  // what goes into the Look: two decimals
            double r2, c2; const double e2 = dE(render(withTheta(base, th)), target, &r2, &c2);
            std::printf("  -> fitted dE %.2f (chart %.2f, ramp %.2f), rounded %.2f\n    ", best, c1, r1, e2);
            for (size_t i = 0; i < vars.size(); ++i) std::printf("{\"%s\", %g}, ", vars[i].name, std::min(std::max(th[i], vars[i].lo), vars[i].hi));
        }
        std::printf("\n");
    }
}

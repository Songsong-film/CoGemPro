// CoGem Pro - tests the built plug-in (CoGemPro.ofx) through the OpenFX C API with a mock host (mock_host.h): parameters, Look
// presets, the switch to Custom, greyed-out / hidden controls, CPU rendering and the LUT Generator.
//   bash tests/run_plugin_tests.sh <openfx SDK> <CoGemPro.ofx>
#include <cmath>
#include <fstream>
#include <sstream>
#include "mock_host.h"
#include "../../src/FilmEngine.h"
#include "../../src/LutExport.h"
#include "../../src/ParamTable.h"
#include "../../src/ParamRead.h"
#include "../../src/UiState.h"
using namespace mock;

static int fails = 0;
static void report(const char* what, bool ok) { std::printf("%s %s\n", what, ok ? "OK" : "FAIL"); if (!ok) ++fails; }
static bool near(double a, double b) { return std::fabs(a - b) < 1e-9; }
static bool isValue(const film::ParamDef& d) { return d.type == film::PT_D || d.type == film::PT_B || d.type == film::PT_C; }

static film::UiInputs inputs() {
    film::UiInputs in; in.mode = (int)value("mode"); in.engineMode = (int)value("engineMode"); in.printStock = (int)value("physicalPrintStock");
    in.printSystem = (int)value("printSystem"); in.stockMenu = (int)value("stockMenu"); in.grainAutoTime = value("grainAutoTime") != 0; in.dustEnable = value("dustEnable") != 0;
    return in;
}
// every control is greyed out / hidden as the rules say
static bool uiMatches() {
    const film::UiInputs in = inputs();
    for (size_t i = 0; i < film::kNumDefs; ++i) {
        const film::ParamDef& d = film::kDefs[i]; if (!isValue(d)) continue;
        const film::ParamUi u = film::paramUi(d, in); const Param& p = *host().inst->find(d.name);
        if (p.enabled() != u.enabled || p.secret() != u.secret) { std::printf("  %s: enabled %d (want %d), hidden %d (want %d), mode %d engine %d\n", d.name, p.enabled(), u.enabled, p.secret(), u.secret, in.mode, in.engineMode); return false; }
    }
    return true;
}
// the parameters hold this Look's values (except: a parameter that must have kept its own value)
static bool hasLook(int l, const char* except = "") {
    if ((int)value("lookPreset") != l) { std::printf("  Look menu %d, want %d\n", (int)value("lookPreset"), l); return false; }
    for (const film::LookSet* s = film::kLooks[l]; s->name; ++s) {
        const char* n = film::lookParamName(s->name); if (!std::strcmp(n, except)) continue;
        if (!near(value(n), film::lookParamValue(s->name, s->v))) { std::printf("  Look %d: %s = %g, want %g\n", l, n, value(n), film::lookParamValue(s->name, s->v)); return false; }
    }
    return true;
}

static void testParams() {
    bool ok = create();
    for (size_t i = 0; i < film::kNumDefs; ++i) {
        const film::ParamDef& d = film::kDefs[i]; Param* p = host().ctx.find(d.name);
        const char* type = d.type == film::PT_D ? kOfxParamTypeDouble : d.type == film::PT_B ? kOfxParamTypeBoolean : d.type == film::PT_C ? kOfxParamTypeChoice : d.type == film::PT_S ? kOfxParamTypeString : kOfxParamTypePushButton;
        if (!p || p->type != type) { std::printf("  %s is missing or has the wrong type\n", d.name); ok = false; continue; }
        const PropVal* def = p->props.find(kOfxParamPropDefault, 0);
        if (isValue(d)) ok &= def && near(d.type == film::PT_D ? def->d : def->i, d.def);
        if (d.type == film::PT_C) { int n = 1; for (const char* c = d.opts; *c; ++c) n += *c == '|'; ok &= (int)p->props.m[kOfxParamPropChoiceOption].size() == n && d.def < n; }
        if (d.type != film::PT_D && d.type != film::PT_P) ok &= p->props.getInt(kOfxParamPropAnimates, 1) == 0;       // only sliders can be keyframed
        const PropVal* par = p->props.find(kOfxParamPropParent, 0);
        if (d.group) ok &= par && par->s == d.group;
    }
    for (const film::GroupDef& g : film::kGroups) { Param* p = host().ctx.find(g.id); ok &= p && p->type == kOfxParamTypeGroup && p->props.getInt(kOfxParamPropGroupOpen, 1) == 0; }
    report("parameters: every table entry defined with its type, default, options and group; all groups closed", ok);
}

static void testInstances() {
    bool ok = create() && hasLook(film::kDefaultLook) && uiMatches();
    report("new instance: starts on the default Look", ok);
    ok = create({{"camExposure", 1.0}}) && value("lookPreset") == 0 && value("stockMenu") == 0 && value("camExposure") == 1.0 && uiMatches();
    ok &= create({}, {"halStrength"}) && value("lookPreset") == 0 && value("stockMenu") == 0;                          // a keyframe is a change too
    ok &= create({{"lookPreset", 3}, {"grainStrength", 0.123}, {"mode", film::MODE_CAMCORDER}}) && value("lookPreset") == 3 && value("grainStrength") == 0.123 && uiMatches();
    report("saved project: values kept, no Look applied, controls greyed out as saved", ok);
}

static void testLooks() {
    bool ok = create();
    for (int l = 1; l < film::kNumLooks; ++l) { userSet("lookPreset", l); ok &= hasLook(l) && uiMatches(); }
    report("Look menu: every Look writes all its values and updates the controls", ok);

    ok = create(); userSet("lookPreset", 3); param("halStrength").keys = 2; setRaw("halStrength", 1.77);
    userSet("lookPreset", 5); ok &= hasLook(5, "halStrength") && value("halStrength") == 1.77;
    report("Look menu: a slider with keyframes is left alone", ok);

    ok = create(); userSet("lookPreset", 8); userSet("grainStrength", 0.42);
    ok &= value("lookPreset") == 8;                                                                     // fine-tuning keeps the Look's name
    sendChanged(host().inst.get(), "lookPreset", kOfxChangeUserEdited); ok &= value("grainStrength") == 0.42;       // the host sends the same Look again (e.g. a keyframe was set)
    sendChanged(host().inst.get(), "lookPreset", kOfxChangeTime); ok &= value("grainStrength") == 0.42;
    setRaw("lookPreset", 2); sendChanged(host().inst.get(), "lookPreset", kOfxChangePluginEdited); ok &= value("grainStrength") == 0.42;
    report("Look menu: only a user's new pick applies a Look", ok);

    ok = create(); userSet("lookPreset", 8); const double halo = value("halStrength"); userSet("stockMenu", 20);
    ok &= value("lookPreset") == 0 && value("stockMenu") == 20 && value("halStrength") == halo && uiMatches();
    userSet("lookPreset", 8); ok &= hasLook(8);                                                          // the same Look can be picked again
    for (size_t i = 0; i < film::kNumDefs; ++i) {
        const film::ParamDef& d = film::kDefs[i]; if (!isValue(d) || !std::strcmp(d.name, "stockMenu") || !std::strcmp(d.name, "lookPreset")) continue;
        const double v = value(d.name); userSet(d.name, v); if (value("lookPreset") != 8) { std::printf("  %s turned the Look to %g\n", d.name, value("lookPreset")); ok = false; break; }
    }
    report("Custom: only a change of Stock turns the Look menu to Custom, and it changes nothing else", ok);

    // every value a Look leaves behind goes back to its default, except what the user changed by hand (or keyed)
    ok = true;
    for (int a = 1; a < film::kNumLooks && ok; ++a) for (int b = 1; b < film::kNumLooks && ok; ++b) {
        if (a == b) continue;
        ok &= create() && (userSet("lookPreset", a), userSet("lookPreset", b), hasLook(b));
        for (size_t i = 0; i < film::kNumDefs && ok; ++i) {
            const film::ParamDef& d = film::kDefs[i]; if (!isValue(d) || !std::strcmp(d.name, "lookPreset")) continue;
            bool inLook = false; for (const film::LookSet* s = film::kLooks[b]; s->name; ++s) inLook |= !std::strcmp(film::lookParamName(s->name), d.name);
            if (!inLook && !near(value(d.name), d.def)) { std::printf("  Look %d -> %d left %s = %g\n", a, b, d.name, value(d.name)); ok = false; }
        }
    }
    ok &= create(); userSet("lookPreset", 19); userSet("camExposure", 0.7); param("bloomStrength").keys = 2;     // Golden Haze, then Portra 400
    const double bloom = value("bloomStrength"); userSet("lookPreset", 6);
    ok &= value("camExposure") == 0.7 && value("bloomStrength") == bloom && value("camTemperature") == 0 && value("bloomEnable") == 0;
    ok &= create(); userSet("lookPreset", 19); userSet("stockMenu", 20); userSet("lookPreset", 6); ok &= hasLook(6) && value("camTemperature") == 0;   // also by way of Custom
    ok &= create({{"camExposure", 0.7}}); userSet("lookPreset", 6); userSet("lookPreset", 7); ok &= value("camExposure") == 0.7;                      // film Looks keep the user's exposure
    report("Look menu: nothing of the previous Look stays, the user's own changes do", ok);

    ok = create(); userSet("lookPreset", film::kNumLooks - 1); userPush("lookNext"); ok &= hasLook(1);
    userPush("lookPrev"); ok &= hasLook(film::kNumLooks - 1); userPush("lookPrev"); ok &= hasLook(film::kNumLooks - 2);
    userSet("stockMenu", 4); ok &= value("lookPreset") == 0; userPush("lookNext"); ok &= hasLook(1);
    report("Previous / Next Look: step, wrap around, skip Custom", ok);
}

static void testUi() {
    bool ok = create(); int n = 0;
    for (int m = 0; ok && m < 5; ++m) for (int e = 0; e < 2; ++e) for (int ps = 0; ps < 6; ++ps) for (int sy = 0; sy < 7; ++sy) for (int st : {0, 5}) for (int du = 0; du < 2; ++du) for (int at = 0; ok && at < 2; ++at, ++n) {
        setRaw("engineMode", e); setRaw("physicalPrintStock", ps); setRaw("printSystem", sy); setRaw("stockMenu", st); setRaw("dustEnable", du); setRaw("grainAutoTime", at);
        userSet("mode", m); ok &= uiMatches();
    }
    // one menu at a time, and an edit that changes nothing writes nothing to the host
    ok &= create();
    for (const char* k : {"engineMode", "physicalPrintStock", "printSystem", "stockMenu", "grainAutoTime", "dustEnable", "mode"}) for (int v : {1, 0}) { userSet(k, v); ok &= uiMatches(); }
    host().resetCounts(); userSet("mode", value("mode")); ok &= host().nPropSet == 0;
    char t[96]; std::snprintf(t, sizeof t, "controls greyed out / hidden by the menus (%d combinations)", n); report(t, ok);
}

static void testRender() {
    const int W = 192, H = 108; double worst = 0; bool ok = create(); setRaw("useGpu", 0);
    std::vector<float> in((size_t)W * H * 4), want(in.size());
    for (int y = 0; y < H; ++y) for (int x = 0; x < W; ++x) { float* q = &in[((size_t)y * W + x) * 4]; q[0] = (float)x / W; q[1] = (float)y / H; q[2] = (x / 12 + y / 12) % 2 ? 0.7f : 0.2f; q[3] = 1; }
    struct Set { const char* n; double v; };
    const std::vector<std::vector<Set>> cases = {{}, {{"lookPreset", 8}}, {{"mode", film::MODE_HG_ONLY}}, {{"mode", film::MODE_CAMCORDER}}, {{"mode", film::MODE_FULL}, {"engineMode", 0}, {"stockMenu", 30}, {"dustEnable", 1}, {"srcMenu", 3}}};
    const uint32_t seed = film::hash32((uint32_t)(int64_t)(0.0 * 131.0) ^ film::hash32((uint32_t)(int64_t)(100.0 * 7919.0)));       // as in render(): from the clip's frame range
    for (const auto& c : cases) {
        for (const Set& s : c) userSet(s.n, s.v);
        for (int pad : {0, 20}) {                                                                       // tightly packed rows, and rows with padding
            const size_t row = (size_t)W * 4 + (size_t)pad; Host& h = host();
            h.src.W = h.dst.W = W; h.src.H = h.dst.H = H; h.src.pad = h.dst.pad = pad; h.src.px.assign(row * H, -7.f); h.dst.px.assign(row * H, -7.f);
            for (int y = 0; y < H; ++y) std::copy(&in[(size_t)y * W * 4], &in[(size_t)y * W * 4] + W * 4, &h.src.px[(size_t)y * row]);
            ok &= render(12, W, H);
            film::Params P = film::paramsFrom([](const char* n) { return value(n); }, [](const char* n) { return value(n) != 0; }, [](const char* n) { return (int)value(n); }, 12, seed);
            P.bottomUp = true;
            film::renderFrame(P, in.data(), want.data(), W, H);
            for (int y = 0; y < H; ++y) {
                for (int k = 0; k < W * 4; ++k) worst = std::max(worst, (double)std::fabs(h.dst.px[(size_t)y * row + k] - want[(size_t)y * W * 4 + k]));
                for (int k = 0; k < pad; ++k) ok &= h.dst.px[(size_t)y * row + W * 4 + k] == -7.f;       // the padding is not touched
            }
        }
    }
    char t[128]; std::snprintf(t, sizeof t, "render: CPU frames equal the engine's for %d settings, packed and padded rows (max diff %.1e)", (int)cases.size(), worst);
    report(t, ok && worst < 1e-4);
}

static void testLut() {
    const char* dir = std::getenv("TEST_TMP"); const std::string path = std::string(dir ? dir : "/tmp") + "/룩 테스트";
    bool ok = create(); userSet("lookPreset", 6); setRaw("lutSize", 0); param("lutPath").s = path; userPush("lutGenerate");
    std::ifstream f(path + ".cube"); std::stringstream ss; ss << f.rdbuf(); const std::string text = ss.str();
    ok &= text.find("LUT_3D_SIZE 17") != std::string::npos && text.find("TITLE \"CoGem Pro Portra_400\"") != std::string::npos;
    ok &= param("lutStatus").s.find("Saved ") == 0;
    param("lutPath").s = "/no/such/folder/x.cube"; userPush("lutGenerate"); ok &= param("lutStatus").s.find("Could not write") == 0;
    std::remove((path + ".cube").c_str());
    report("LUT Generator: writes the .cube file, reports success and failure", ok);
}

int main(int argc, char** argv) {
    if (argc < 2 || !load(argv[1])) { std::printf("usage: test_plugin <CoGemPro.ofx>\n"); return 1; }
    testParams();
    for (bool notify : {true, false}) {
        host().notifyPluginEdits = notify;
        std::printf("-- host %s the plug-in's own edits\n", notify ? "reports" : "does not report");
        testInstances(); testLooks(); testUi();
    }
    host().notifyPluginEdits = true;
    testRender(); testLut();
    unload();
    std::printf(fails ? "PLUGIN TESTS FAILED (%d)\n" : "PLUGIN TESTS OK\n", fails);
    return fails ? 1 : 0;
}

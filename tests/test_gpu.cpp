// GPU path check WITHOUT a GPU: the OpenCL C kernels (src/gpu/film_kernels.cl) are compiled as C++ and run through an
// emulated compute device behind the same Device interface the OpenCL backend implements. The real host orchestration
// (GpuEngine.h) drives them, and the result is compared with the CPU engine.
//   g++ -std=c++14 -O2 -pthread tests/test_gpu.cpp -o tg && ./tg
#include <cstdio>
#include <cstring>
#include "gpu_emulation.h"          // kernels as C++ + EmuDevice (must come first)
#include "../src/FilmEngine.h"
#include "../src/GpuEngine.h"
#include "../src/GpuBackends.h"

static void makeScene(std::vector<float>& img, int W, int H, int srcSpace) {
    img.assign((size_t)W * H * 4, 0.f);
    for (int y = 0; y < H; ++y)
        for (int x = 0; x < W; ++x) {
            float v[3] = {0.12f, 0.12f, 0.12f};
            bool display = y < H * 2 / 5;
            if (y < H / 5) { float t = (float)x / (W - 1); v[0] = v[1] = v[2] = t; }
            else if (display) {
                int p = x * 6 / W; static const float c[6][3] = {{0.8f,0.2f,0.2f},{0.2f,0.7f,0.2f},{0.2f,0.3f,0.85f},{0.85f,0.65f,0.5f},{0.5f,0.5f,0.5f},{0.9f,0.8f,0.1f}};
                for (int k = 0; k < 3; ++k) v[k] = c[p][k];
            } else { bool win = (x > W / 3 && x < W / 2 && y > H * 3 / 5 && y < H * 4 / 5); v[0] = v[1] = v[2] = win ? 6.0f : 0.05f; }
            float* p = &img[((size_t)y * W + x) * 4];
            for (int k = 0; k < 3; ++k) p[k] = film::srcEncode(srcSpace, display ? film::g24_dec(v[k]) : v[k]);
            p[3] = 0.5f + 0.5f * (float)x / W;
        }
}

int main() {
    using film::Params;
    struct Case { std::string name; Params p; };
    std::vector<Case> cases;
    auto add = [&](const std::string& n, Params p) { Case c; c.name = n; c.p = p; cases.push_back(c); };

    { Params p; p.instanceSeed = 11; p.time = 4; add("default full, DWG/DI", p); }
    { Params p; p.instanceSeed = 31; p.time = 7; p.bloomEnable = true; p.bloomGauge = 1; p.bloomStrength = 1.4f; p.hairStyle = 3; p.scratchStyle = 3; p.dustStyle = 2;
      p.halRemjet = 1; p.grainIso = 2; p.breathStyle = 2; p.weaveStyle = 4; p.damageGauge = 0; add("bloom + hair + scratches + remjet + ISO500", p); }
    { Params p; p.srcSpace = film::SRC_LOGC4; p.instanceSeed = 3; p.time = 9; p.weaveStyle = 2; p.dustStyle = 3; p.auraStrength = 0.6f; p.breathStyle = 1;
      p.grainStreaks = 0.5f; p.fineDetail = 0.5f; p.coarseDetail = -0.4f; p.grainSat = 0.8f; p.granuleBright = 0.3f; p.grainDesq = 1.5f; add("full, everything on, LogC4", p); }
    { Params p; p.mode = film::MODE_HG_ONLY; p.srcSpace = film::SRC_SLOG3; p.instanceSeed = 5; p.time = 2; p.halStrength = 1.5f; p.auraStrength = 0.4f; p.weaveStyle = 3;
      p.dustStyle = 4; p.fineDetail = 0.3f; add("Halation & Grain Only, S-Log3", p); }
    { Params p; p.mode = film::MODE_HG_ONLY; p.srcSpace = film::SRC_REC709; p.halEnable = false; p.grainEnable = false; add("H&G Only, all off (identity)", p); }
    { Params p; p.mode = film::MODE_NEG_ONLY; p.srcSpace = film::SRC_LOG3G10; p.negStock = 4; p.instanceSeed = 8; p.pushPull = 1.0f; p.richness = 0.4f; add("Negative Only, cross-process, RWG", p); }
    { Params p; p.mode = film::MODE_PRINT_ONLY; p.printStyle = 0; p.display = film::DISP_SRGB; add("Print Only, Full print, sRGB", p); }
    { Params p; p.srcSpace = film::SRC_ACESCCT; p.printSystem = 1; p.teleRolloff = 0.8f; p.telePrintColor = 0.5f; p.display = film::DISP_P3D65; p.instanceSeed = 2; add("Telecine curve, P3, ACEScct", p); }
    { Params p; p.srcSpace = film::SRC_LOGC3; p.display = film::DISP_REC2020_PQ; p.hdrUnroll = 0.7f; p.printStyle = 2; p.instanceSeed = 4; add("Extended print, PQ + unroll, LogC3", p); }
    { Params p; p.negStock = 5; p.neutralize = 0.5f; p.defog = 0.3f; p.labContrast = 0.4f; p.vibrance = -0.4f; p.colorDensity = 0.5f; p.splitIntensity = 0.7f; p.splitHue = 30;
      p.pLight[0] = 4; p.pLight[1] = -3; p.printerInvert = false; p.instanceSeed = 6; add("bleach + lab + split tone", p); }
    { Params p; p.srcSpace = film::SRC_VLOG; p.instanceSeed = 21; add("V-Log (V-Gamut), full", p); }
    { Params p; p.srcSpace = film::SRC_CLOG3; p.instanceSeed = 22; p.display = film::DISP_SRGB; add("C-Log3 (Cinema Gamut), sRGB", p); }
    { Params p; p.srcSpace = film::SRC_FLOG2; p.instanceSeed = 23; add("F-Log2 (F-Gamut), full", p); }
    { Params p; p.srcSpace = film::SRC_APPLELOG; p.instanceSeed = 24; add("Apple Log, full", p); }
    { Params p; p.srcSpace = film::SRC_BMDFILM5; p.instanceSeed = 25; add("BMD Film Gen5, full", p); }
    { Params p; p.srcSpace = film::SRC_SLOG2; p.instanceSeed = 27; add("S-Log2 (S-Gamut), full", p); }
    { Params p; p.srcSpace = film::SRC_NLOG; p.instanceSeed = 28; p.display = film::DISP_SRGB; add("N-Log (Rec.2020), sRGB", p); }
    { Params p; p.srcSpace = film::SRC_DLOG; p.instanceSeed = 29; add("D-Log (D-Gamut), full", p); }
    { Params p; p.srcSpace = film::SRC_LLOG; p.instanceSeed = 30; add("L-Log (Rec.2020), full", p); }
    { Params p; p.mode = film::MODE_NEG_ONLY; p.srcSpace = film::SRC_CLOG; p.instanceSeed = 31; add("Canon Log v1, Negative", p); }
    { Params p; p.mode = film::MODE_HG_ONLY; p.srcSpace = film::SRC_CLOG2; p.instanceSeed = 26; add("H&G Only on C-Log2 (engine level)", p); }
    { Params p; p.srcSpace = film::SRC_SLOG3_SG3; p.instanceSeed = 27; add("S-Log3 (S-Gamut3), full", p); }
    { Params p; p.srcSpace = film::SRC_SRGB; p.instanceSeed = 28; add("sRGB source, full", p); }
    { Params p; p.srcSpace = film::SRC_ACESCG; p.instanceSeed = 29; add("ACEScg linear source, full", p); }
    { Params p; p.negStock = 19; p.instanceSeed = 7; p.gSh = 1.4f; p.gMid = 0.8f; p.gHi = 0.4f; add("Tri-X (mono weights) + grain tone", p); }
    { Params p; p.negStock = 20; p.display = film::DISP_SRGB; p.instanceSeed = 9; add("Velvia 50 (colour matrix), sRGB", p); }
    // Physical density engine: exercise several distinct stock families and all processing modes.
    { Params p; p.engineMode = 1; p.negStock = 7; p.physicalPrintStock = 0; p.physicalExposure = 0.35f; p.physicalNegContrast = 1.12f; p.physicalPrintExposure = -0.15f; p.instanceSeed = 101; add("Physical Portra 160 + 2383", p); }
    { Params p; p.engineMode = 1; p.negStock = 19; p.physicalPrintStock = 0; p.instanceSeed = 102; add("Physical Tri-X mono", p); }
    { Params p; p.engineMode = 1; p.negStock = 20; p.physicalPrintStock = 1; p.display = film::DISP_SRGB; p.instanceSeed = 103; add("Physical Velvia 50 + neutral scan", p); }
    { Params p; p.engineMode = 1; p.negStock = 66; p.physicalPrintStock = 0; p.pLight[0] = 3.0f; p.pLight[2] = -2.0f; p.instanceSeed = 104; add("Physical Fuji Classic Neg + printer lights", p); }
    { Params p; p.engineMode = 1; p.negStock = 9; p.dustStyle = 5; p.hairStyle = 3; p.scratchStyle = 2; p.grainStreaks = 0.6f; p.grainStrength = 1.4f;
      p.printerInvert = false; p.pLight[1] = -4.0f; p.physicalPrintContrast = 1.3f; p.halStrength = 1.2f; p.instanceSeed = 107; p.time = 6; add("Physical grain + dust + halation (1.3.2 order)", p); }
    { Params p; p.engineMode = 1; p.negStock = 6; p.physicalDir = 0.8f; p.physicalDirSize = 100.0f; p.physicalNegBleach = 0.5f;
      p.physicalPreflash = 4.0f; p.physicalPrintBleach = 0.6f; p.pushPull = 0.7f; p.instanceSeed = 108; p.time = 2; add("Physical 1.4 DIR + bleach + preflash + push", p); }
    { Params p; p.engineMode = 1; p.negStock = 10; p.physicalDir = 1.0f; p.physicalDirSize = 0.0f; p.physicalNegBleach = 1.0f; p.mode = film::MODE_NEG_ONLY;
      p.pushPull = -1.0f; p.instanceSeed = 109; add("Physical 1.4 DIR + bleach, Negative mode", p); }
    { Params p; p.engineMode = 1; p.physicalPrintStock = 1; p.physicalDir = 0.5f; p.physicalPreflash = 6.0f; p.physicalPrintBleach = 1.0f;
      p.instanceSeed = 110; add("Physical 1.4 scan (preflash / print bleach unused)", p); }
    { Params p; p.engineMode = 1; p.mode = film::MODE_NEG_ONLY; p.negStock = 60; p.instanceSeed = 105; add("Physical Ortho Plus negative only", p); }
    { Params p; p.engineMode = 1; p.mode = film::MODE_PRINT_ONLY; p.negStock = 8; p.physicalPrintStock = 0; p.instanceSeed = 106; add("Physical print only", p); }
    // print / output options: Physical Linear, Cineon, 3513DI, Endura; Look-based Linear, Cineon, the three print films
    { Params p; p.engineMode = 1; p.negStock = 7; p.physicalPrintStock = 2; p.display = film::DISP_P3D65; p.pLight[1] = 2.0f; p.instanceSeed = 120; add("Physical Portra 160 Linear, P3", p); }
    { Params p; p.engineMode = 1; p.negStock = 3; p.physicalPrintStock = 3; p.pLight[0] = -2.0f; p.instanceSeed = 121; add("Physical Vintage Cineon", p); }
    { Params p; p.engineMode = 1; p.negStock = 19; p.physicalPrintStock = 3; p.mode = film::MODE_PRINT_ONLY; p.instanceSeed = 122; add("Physical Tri-X Cineon, Print mode", p); }
    { Params p; p.engineMode = 1; p.negStock = 8; p.physicalPrintStock = 4; p.physicalPreflash = 3.0f; p.physicalPrintBleach = 0.4f; p.instanceSeed = 123; add("Physical 3513DI + preflash + bleach", p); }
    { Params p; p.engineMode = 1; p.negStock = 0; p.physicalPrintStock = 5; p.physicalPrintContrast = 0.8f; p.display = film::DISP_REC2020_PQ; p.hdrUnroll = 0.5f; p.instanceSeed = 124; add("Physical Endura paper, PQ", p); }
    { Params p; p.printSystem = 2; p.negStock = 7; p.display = film::DISP_REC2020_PQ; p.instanceSeed = 125; add("Look Linear, Rec.2020", p); }
    { Params p; p.printSystem = 3; p.negStock = 46; p.instanceSeed = 126; add("Look Cineon Film Log", p); }
    { Params p; p.printSystem = 4; p.negStock = 20; p.pLight[2] = 3.0f; p.instanceSeed = 127; add("Look Kodak 2383", p); }
    { Params p; p.printSystem = 5; p.negStock = 0; p.grainStrength = 2.0f; p.instanceSeed = 128; add("Look Fujifilm 3513DI + grain", p); }
    { Params p; p.printSystem = 6; p.negStock = 66; p.mode = film::MODE_PRINT_ONLY; p.instanceSeed = 129; add("Look Endura, Print mode", p); }
    for (int stock = 0; stock < film::kNumStocks; ++stock) {
        Params p; p.engineMode = 1; p.negStock = stock; p.physicalPrintStock = stock % 6;
        p.physicalExposure = (stock % 5 - 2) * 0.12f; p.physicalNegContrast = 0.85f + (stock % 4) * 0.1f;
        p.physicalPrintExposure = (stock % 3 - 1) * 0.08f; p.instanceSeed = 200u + (uint32_t)stock;
        add("Physical stock #" + std::to_string(stock), p);
    }


    { Params p; p.negStock = 18; p.srcSpace = film::SRC_LOGC3; p.instanceSeed = 12; add("Cinestill 800T (halation x2.2)", p); }
    { Params p; p.negStock = 46; p.instanceSeed = 32; add("Kodachrome 64 (1.2.0 stock)", p); }
    { Params p; p.negStock = 60; p.instanceSeed = 33; add("Ilford Ortho Plus 80 (orthochromatic)", p); }
    { Params p; p.negStock = 65; p.srcSpace = film::SRC_LOGC4; p.instanceSeed = 35; add("Fuji Reala Ace (saturation compression)", p); }
    { Params p; p.negStock = 66; p.instanceSeed = 36; add("Fuji Classic Neg (split toning)", p); }
    { Params p; p.negStock = 20; p.camExposure = 3.0f; p.instanceSeed = 37; add("Velvia 50 +3 (chroma floor)", p); }
    { Params p; p.negStock = 4; p.labContrast = 1.0f; p.colorDensity = 1.0f; p.instanceSeed = 38; add("Cross-Process, Lab Contrast / Density 1", p); }
    { Params p; p.negStock = 7; p.labContrast = -1.0f; p.colorDensity = -1.0f; p.srcSpace = film::SRC_SLOG3; p.instanceSeed = 39; add("Portra 160, Lab Contrast / Density -1", p); }
    { Params p; p.negStock = 57; p.grainStrength = 3.0f; p.grainIso = 2; p.grainGauge = 0; p.labContrast = 0.5f; p.pLight[0] = 5.0f; p.instanceSeed = 40; add("grain: mean shift, 8mm high ISO x3 + lab", p); }
    { Params p; p.negStock = 19; p.grainStrength = 2.0f; p.granuleBright = 0.6f; p.grainStreaks = 0.5f; p.printSystem = 1; p.instanceSeed = 41; add("grain: bright grains + streaks, Tele", p); }
    { Params p; p.mode = film::MODE_NEG_ONLY; p.negStock = 7; p.grainStrength = 3.0f; p.grainSize = 2.5f; p.instanceSeed = 42; add("grain: Negative mode, Size 2.5", p); }
    { Params p; p.negStock = 57; p.srcSpace = film::SRC_SLOG3; p.instanceSeed = 34; add("Harman Phoenix 200 (halation x2.4)", p); }
    { Params p; p.halRemjet = 1; p.auraStrength = 1.2f; p.auraSize = 0.6f; p.bloomEnable = true; p.bloomStrength = 0.8f; p.instanceSeed = 13;
      add("No Remjet + aura + bloom", p); }
    // Camcorder mode: every style, the Output conversions, sliders at their ends and the noise / interlace switched off
    for (int st = 0; st < film::kNumCamc; ++st) {
        Params p; p.mode = film::MODE_CAMCORDER; p.camcStyle = st; p.instanceSeed = 60 + st; p.time = 3 + st; p.camExposure = 0.3f;
        p.display = st == 1 ? film::DISP_SRGB : (st == 2 ? film::DISP_REC2020_PQ : (st == 3 ? film::DISP_P3D65 : film::DISP_REC709));
        static const char* const names[] = {"Camcorder Hi8, Rec.709", "Camcorder MiniDV, sRGB", "Camcorder VHS-C, PQ", "Camcorder HDV, P3"};
        add(names[st], p);
    }
    { Params p; p.mode = film::MODE_CAMCORDER; p.camcStyle = 2; p.camcSoft = 2; p.camcDetail = 2; p.camcChroma = 2; p.camcNoise = 3; p.camcSat = 2;
      p.camcKnee = 1; p.camcBlack = 3; p.camcScan = 1; p.camcGamma = 1; p.instanceSeed = 70; p.srcSpace = film::SRC_LOGC3; add("Camcorder sliders at max, Natural gamma (VHS-C, LogC3)", p); }
    { Params p; p.mode = film::MODE_CAMCORDER; p.camcSoft = 0; p.camcDetail = 0; p.camcChroma = 0; p.camcNoise = 0; p.camcScan = 0; p.camcKnee = 0;
      p.breathStyle = 2; p.weaveStyle = 1; p.grainStrength = 2.0f; p.camcSmear = 0; p.camcTape = 0; p.camcComp = 0; p.instanceSeed = 71; add("Camcorder effects off (film settings ignored)", p); }
    // 1.5.0.1: JPEG Damage and Broken Blocks, the lost blocks of digital tape, no format raster
    { Params p; p.mode = film::MODE_CAMCORDER; p.camcStyle = 1; p.camcJpeg = 0.5f; p.camcGlitch = 0.7f; p.camcTape = 4; p.bottomUp = true; p.instanceSeed = 72; p.time = 9; add("Camcorder JPEG Damage + Broken Blocks + lost blocks (MiniDV)", p); }
    { Params p; p.mode = film::MODE_CAMCORDER; p.camcStyle = 0; p.camcJpeg = 1; p.camcTape = 4; p.camcSmear = 3; p.srcSpace = film::SRC_SLOG3; p.instanceSeed = 73; add("Camcorder JPEG Damage 1, Tape Wear 4, Smear 3 (Hi8, S-Log3)", p); }
    { Params p; p.mode = film::MODE_CAMCORDER; p.camcRaster = false; p.instanceSeed = 74; add("Camcorder without the format raster", p); }
    { Params p; p.printStyle = 3; p.pTone = 0.4f; p.pColor = 0.1f; p.pNeutral = 0.1f; p.pBlack = 0.2f; p.camExposure = 0.7f; add("custom print + exposure", p); }
    { Params p; p.instanceSeed = 43; p.time = 2; p.halGauge = 3; p.grainGauge = 3; p.grainIso = 2; p.bloomEnable = true; p.bloomGauge = 3; p.damageGauge = 3; p.dustStyle = 5; p.hairStyle = 2; add("full-frame 35 everywhere, very heavy dust", p); }
    { Params p; p.instanceSeed = 44; p.time = 4; p.grainSoft = 0.9f; p.grainStrength = 1.5f; add("grain Softness 0.9", p); }
    { Params p; p.instanceSeed = 45; p.time = 4; p.grainSoft = 0.1f; p.grainSize = 2.0f; p.grainDesq = 1.3f; add("grain Softness 0.1 + Size 2", p); }
    { Params p; p.instanceSeed = 41; p.time = 3; p.grainSize = 3.5f; p.grainStrength = 1.5f; add("grain Size 3.5x", p); }
    { Params p; p.instanceSeed = 42; p.time = 5; p.grainGauge = 0; p.grainIso = 2; p.grainSize = 0.4f; p.grainSat = 0.9f; p.grainDesq = 1.4f; add("grain Size 0.4x, 8mm ISO500, desq", p); }
    { Params p; p.instanceSeed = 46; p.time = 6; p.grainBleach = 0.3f; p.negStock = 5; p.grainStrength = 1.5f; add("grain Bleach Bypass 30% (Bleach Bypass stock)", p); }
    { Params p; p.instanceSeed = 47; p.time = 7; p.grainBleach = 1.0f; p.grainGauge = 0; p.grainStrength = 2.0f; p.engineMode = 1; p.negStock = 16; add("grain Bleach Bypass Full, 8mm, physical 500T", p); }
    { Params p; p.instanceSeed = 48; p.time = 8; p.grainBleach = 0.6f; p.mode = film::MODE_HG_ONLY; p.grainSat = 0.9f; add("grain Bleach Bypass 60%, Halation & Grain Only", p); }
    auto stockIdx = [](const char* nm) { for (int i = 0; i < film::kNumStocks; ++i) if (!std::strcmp(film::kStocks[i].name, nm)) return i; return 0; };
    // 1.5.0: Grain Model = Density (grain on the developed negative): colour (dye), silver and chromogenic black-and-white,
    // reversal, streaks / bright grains / tone weights, Bleach Bypass, Negative mode and the scan output
    { Params p; p.engineMode = 1; p.grainModel = 1; p.negStock = 16; p.grainStrength = 1.6f; p.instanceSeed = 120; p.time = 3; add("density grain, Vision3 500T, 2383", p); }
    { Params p; p.engineMode = 1; p.negStock = stockIdx("Kodak Vision3 50D"); p.grainStreaks = 0.6f; p.gHi = 0.5f; p.chan[2] = 1.4f; p.pushPull = 1.0f; p.grainGauge = 0; p.physicalPrintStock = 3;
      p.instanceSeed = 132; p.time = 4; add("datasheet granularity, 50D, 8mm, streaks + push, Cineon", p); }
    { Params p; p.engineMode = 1; p.negStock = stockIdx("Cinestill 800T"); p.mode = film::MODE_NEG_ONLY; p.camExposure = -2.0f; p.instanceSeed = 133; add("datasheet granularity, Cinestill 800T, under-exposed, Negative mode", p); }
    { Params p; p.engineMode = 1; p.grainModel = 1; p.negStock = stockIdx("Fuji Provia 100F"); p.grainStreaks = 0.5f; p.granuleBright = 0.4f; p.gSh = 1.6f; p.gHi = 0.3f;
      p.chan[0] = 1.5f; p.instanceSeed = 121; p.time = 4; add("density grain, Provia (reversal), streaks + bright + tones", p); }
    // 1.6.0 Grain menu: Dark Granules, Roughness, Smooth tone style, Dust Strength > 1 and Dark Dust Mix (hair and scratches stay at full strength)
    { Params p; p.negStock = 19; p.granuleBright = -0.3f; p.granuleDark = 0.5f; p.grainRough = 0.6f; p.grainToneStyle = 1; p.gSh = 1.5f; p.gHi = 0.4f;
      p.dustStyle = 4; p.dustStrength = 1.7f; p.dustDark = 0.6f; p.hairStyle = 2; p.instanceSeed = 130; p.time = 5; add("1.6.0 grain: dark granules + roughness + smooth tones + dust (exposure grain)", p); }
    { Params p; p.engineMode = 1; p.grainModel = 1; p.negStock = 16; p.granuleBright = 0.4f; p.granuleDark = -0.5f; p.grainRough = -0.7f; p.grainToneStyle = 1; p.grainStreaks = 0.4f;
      p.dustStyle = 3; p.dustStrength = 0.5f; p.dustDark = 1.0f; p.scratchStyle = 2; p.instanceSeed = 131; p.time = 6; add("1.6.0 grain: same, density grain", p); }
    { Params p; p.engineMode = 1; p.grainModel = 1; p.negStock = stockIdx("Kodak Tri-X 400"); p.grainSat = 0.9f; p.instanceSeed = 122; add("density grain, silver B&W", p); }
    // after 1.5.0: push / pull from the datasheet's own development-time curves (between and at the charted steps), slides, 3513DI
    { Params p; p.engineMode = 1; p.negStock = stockIdx("Kodak Tri-X 400"); p.pushPull = 1.4f; p.grainBleach = 0.3f; p.instanceSeed = 140; add("measured push +1.4, Tri-X", p); }
    { Params p; p.engineMode = 1; p.negStock = stockIdx("Kodak Portra 800"); p.pushPull = -0.6f; p.physicalPrintStock = 4; p.instanceSeed = 141; add("measured pull -0.6, Portra 800, 3513DI", p); }
    { Params p; p.engineMode = 1; p.negStock = stockIdx("Kodak Portra 800"); p.pushPull = 2.0f; p.mode = film::MODE_NEG_ONLY; p.physicalNegContrast = 1.1f; p.instanceSeed = 142; add("measured push +2, Portra 800, Negative mode", p); }
    { Params p; p.engineMode = 1; p.negStock = stockIdx("Fuji Velvia 50"); p.pushPull = 0.7f; p.physicalPrintStock = 0; p.instanceSeed = 143; add("Velvia 50 (dye amounts), generic push", p); }
    { Params p; p.engineMode = 1; p.grainModel = 1; p.negStock = stockIdx("Ilford XP2 Super 400"); p.instanceSeed = 123; p.mode = film::MODE_NEG_ONLY; add("density grain, XP2 (dye B&W), Negative mode", p); }
    { Params p; p.engineMode = 1; p.grainModel = 1; p.negStock = stockIdx("Kodak Portra 400"); p.physicalPrintStock = 1; p.grainGauge = 0; p.instanceSeed = 124; add("density grain, Portra 400, scan, 8mm", p); }
    { Params p; p.engineMode = 1; p.grainModel = 1; p.negStock = 16; p.grainBleach = 1.0f; p.physicalDir = 0.6f; p.physicalNegBleach = 0.5f; p.instanceSeed = 125; add("density grain, Bleach Bypass + DIR", p); }
    // 1.5.0: Film Sharpness (MTF): per-layer scatter + adjacency effect; 8mm makes the blurs several pixels wide at test size
    { Params p; p.engineMode = 1; p.grainGauge = 0; p.negStock = stockIdx("Kodak Vision3 500T"); p.instanceSeed = 126; add("film MTF, Vision3 500T, 8mm", p); }
    { Params p; p.engineMode = 1; p.grainGauge = 0; p.negStock = stockIdx("Fuji Provia 100F"); p.physicalDir = 0.7f; p.physicalDirSize = 60.0f; p.mode = film::MODE_NEG_ONLY;
      p.instanceSeed = 127; add("film MTF + DIR, Provia (s 150 um), Negative mode, 8mm", p); }
    { Params p; p.engineMode = 1; p.grainGauge = 1; p.negStock = stockIdx("Kodak Tri-X 400"); p.grainModel = 1; p.instanceSeed = 128; add("film MTF, Tri-X, 16mm, density grain", p); }
    { Params p; p.engineMode = 1; p.grainGauge = 0; p.negStock = 3; p.instanceSeed = 129; add("film MTF, preset stock (generic MTF), 8mm", p); }
    { Params p; p.engineMode = 1; p.physicalMtf = 0; p.grainGauge = 0; p.negStock = 16; p.instanceSeed = 130; add("film MTF Off, 8mm", p); }
    // 1.5.0: interimage with diffusion (field -> blur -> curves) without the MTF, per pixel (diffusion 0), a preset stock
    { Params p; p.engineMode = 1; p.physicalMtf = 0; p.grainGauge = 0; p.negStock = stockIdx("Kodak Portra 400"); p.physicalDirSize = 150.0f; p.instanceSeed = 131; add("interimage diffusion, MTF Off, Portra 400, 8mm", p); }
    { Params p; p.engineMode = 1; p.negStock = stockIdx("Kodak Vision3 50D"); p.physicalDirSize = 0.0f; p.physicalDir = 0.4f; p.instanceSeed = 132; add("interimage per pixel + MTF, Vision3 50D", p); }
    { Params p; p.engineMode = 1; p.grainGauge = 0; p.negStock = 3; p.physicalDir = 1.0f; p.physicalDirSize = 80.0f; p.instanceSeed = 133; add("interimage (DIR Couplers), preset stock, 8mm", p); }
    { Params p; p.engineMode = 1; p.grainGauge = 0; p.negStock = stockIdx("Kodak Ektachrome E100"); p.physicalMtf = 0; p.mode = film::MODE_NEG_ONLY; p.instanceSeed = 134; add("interimage, reversal E100, 8mm", p); }

    // review fixes (after 1.5.0): the Look-based print films ignore the Physical engine's Print Contrast (the GPU used to apply it), and a slide
    // film's Cineon output (density falls with exposure) rises on both
    { Params p; p.engineMode = 0; p.printSystem = 4; p.physicalPrintContrast = 1.4f; p.instanceSeed = 140; add("Look-based 2383 with Physical Print Contrast 1.4 (ignored)", p); }
    { Params p; p.engineMode = 1; p.physicalPrintStock = 3; p.negStock = stockIdx("Kodak Ektachrome E100"); p.pLight[0] = 2.0f; p.instanceSeed = 141; add("Physical slide film, Cineon output", p); }

    int fails = 0;
    emu::EmuDevice dev;
    { std::string l; bool ok = film::gpu::selfTest(dev, l); std::printf("backend self-test on emulated device: %s", l.c_str()); if (!ok) ++fails; }
    for (size_t i = 0; i < film::gpu::kNumKernels; ++i)
        if (!dev.hasKernel(film::gpu::kKernelNames[i])) { std::printf("kernel missing in emulation: %s\n", film::gpu::kKernelNames[i]); ++fails; }

    // small image: every case; larger image: first cases and the grain Size cases (multi-segment blur kernels, fractional box radius)
    // third pass: the small image again with every blur on the sliding-window kernels (radii above firBoxMax() use them)
    const int sizes[3][2] = {{192, 108}, {1280, 720}, {192, 108}};
    for (int si = 0; si < 3; ++si)
    for (size_t ci = 0; ci < cases.size(); ++ci) {
        if (si == 1 && ci >= 4 && std::strncmp(cases[ci].name.c_str(), "grain S", 7) != 0 &&
            std::strncmp(cases[ci].name.c_str(), "Physical 1.4", 12) != 0) continue;   // large image: first cases, grain Size, physical 1.4.0
        film::gpu::Renderer::firBoxMax() = si == 2 ? -1 : 12;
        const int W = sizes[si][0], H = sizes[si][1];
        Params p = cases[ci].p;
        std::vector<float> src, cpu((size_t)W * H * 4), gpuOut((size_t)W * H * 4, -9.f);
        makeScene(src, W, H, p.mode == film::MODE_PRINT_ONLY ? film::SRC_DWG_DI : p.srcSpace);
        film::renderFrame(p, src.data(), cpu.data(), W, H);
        film::gpu::Renderer r(dev);
        if (!r.render(p, src.data(), gpuOut.data(), W, H)) { std::printf("[%s] GPU render failed\n", cases[ci].name.c_str()); ++fails; continue; }
        double maxd = 0, sum = 0;
        for (size_t k = 0; k < cpu.size(); ++k) { double d = std::fabs((double)cpu[k] - gpuOut[k]); if (!(d == d)) d = 1e9; maxd = std::max(maxd, d); sum += d; }
        bool good = maxd < 6e-3;
        std::printf("%-40s %dx%d%s  max diff %.2e  mean %.2e  %s\n", cases[ci].name.c_str(), W, H, si == 2 ? " sliding" : "", maxd, sum / cpu.size(), good ? "OK" : "FAIL");
        if (!good) ++fails;
    }
    film::gpu::Renderer::firBoxMax() = 12;
    {   // NaN / infinite input pixels: the GPU cleans them like the CPU (no NaN streaks along the blurs, no table index out of range)
        bool ok = true; double maxd = 0;
        for (int v = 0; v < 4; ++v) {
            Params p; p.instanceSeed = 77; p.time = 3; p.engineMode = v & 1; p.negStock = (v & 2) ? 20 : 8; p.bloomEnable = true; p.auraStrength = 0.4f;
            p.fineDetail = 0.3f; p.physicalDir = 0.5f;
            const int W = 160, H = 90;
            std::vector<float> src, cpu((size_t)W * H * 4), gpuOut((size_t)W * H * 4, -9.f);
            makeScene(src, W, H, p.srcSpace);
            for (int k = 0; k < 40; ++k) { float* q = &src[((size_t)((k * 37) % H) * W + (size_t)((k * 53) % W)) * 4]; q[k % 3] = (k & 1) ? NAN : (k & 2 ? INFINITY : -INFINITY); }
            film::renderFrame(p, src.data(), cpu.data(), W, H);
            film::gpu::Renderer r(dev);
            ok &= r.render(p, src.data(), gpuOut.data(), W, H);
            for (size_t k = 0; k < cpu.size(); ++k) { if (!std::isfinite(cpu[k]) || !std::isfinite(gpuOut[k])) { ok = false; break; } maxd = std::max(maxd, (double)std::fabs(cpu[k] - gpuOut[k])); }
        }
        ok &= maxd < 6e-3;
        std::printf("NaN / Inf input pixels: CPU and GPU finite, max diff %.2e  %s\n", maxd, ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    // buffer pool: a steady size reuses its buffers; after a size change the old size is given back within a few frames
    {
        film::gpu::Renderer r(dev); Params p; p.instanceSeed = 9;
        std::vector<float> a, b, o((size_t)320 * 180 * 4);
        makeScene(a, 320, 180, p.srcSpace); makeScene(b, 160, 90, p.srcSpace);
        bool ok = true;
        for (int i = 0; i < 3; ++i) ok = ok && r.render(p, a.data(), o.data(), 320, 180);
        const size_t big = r.pooledBytes();
        ok = ok && r.render(p, a.data(), o.data(), 320, 180) && r.pooledBytes() == big;           // steady: nothing new kept
        for (int i = 0; i < 6; ++i) ok = ok && r.render(p, b.data(), o.data(), 160, 90);
        const size_t small = r.pooledBytes();
        ok = ok && small > 0 && small * 2 < big;                                                  // 320x180 buffers released
        for (int i = 0; i < 2; ++i) { ok = ok && r.render(p, a.data(), o.data(), 320, 180) && r.render(p, b.data(), o.data(), 160, 90); }
        const size_t both = r.pooledBytes();
        ok = ok && both >= big;                                                                   // alternating sizes keep both (no churn)
        std::printf("buffer pool: 320x180 %zu B, after 6 frames at 160x90 %zu B, alternating %zu B  %s\n", big, small, both, ok ? "OK" : "FAIL");
        if (!ok) ++fails;
    }
    std::printf(fails ? "GPU PARITY FAILED (%d)\n" : "GPU PARITY ALL OK\n", fails);
    return fails ? 1 : 0;
}

// CoGem Pro - builds film::Params from named parameter accessors (host independent, unit-testable)
#pragma once
#include "Params.h"
#include "Color.h"        // SRC_COUNT
#include "ParamTable.h"   // the Source / Stock menu orders

namespace film {

inline float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
inline float clampSigned1(float v) { return v < -1.0f ? -1.0f : (v > 1.0f ? 1.0f : v); }
inline float clamp02(float v) { return v < 0.0f ? 0.0f : (v > 2.0f ? 2.0f : v); }

// Grain Style = 50D / 250D / 500T (grainIso). With the Bleach Bypass film stock (kStocks[5]) the Style menu shown is
// Bleach Bypass 10% .. Full (grainBbStyle 0..9) instead, and only that grain is used: the ISO profile is not.
static const int kStockBleachBypass = 5;
// Halation & Grain Only (no stock) has its own Style menu with both: 0..2 = 50D / 250D / 500T (replaces grainIso there), 3..12 = Bleach
// Bypass 10% .. Full.
inline bool grainUsesBleach(int mode, int negStock) { return mode != MODE_HG_ONLY && mode != MODE_CAMCORDER && negStock == kStockBleachBypass; }
inline float grainBleachFrom(int bbStyle) { return 0.1f * (float)((bbStyle < 0 ? 0 : (bbStyle > 9 ? 9 : bbStyle)) + 1); }
inline float grainBleachHg(int hgStyle) { return hgStyle >= 3 ? grainBleachFrom(hgStyle - 3) : 0.0f; }
// Dust: Enabled + the Style menu (0 Minimum, 1 Very Light .. 5 Very Heavy) -> the engine's dust style (0 off, 1 Very Light .. 5 Very Heavy,
// 6 Minimum)
inline int dustStyleFrom(bool enabled, int level) {
    if (!enabled) return 0;
    const int l = level < 0 ? 0 : (level > 5 ? 5 : level);
    return l == 0 ? 6 : l;
}

template <class GD, class GB, class GC>
inline Params paramsFrom(GD d, GB b, GC c, double time, uint32_t seed) {
    Params P;
    P.time = time; P.instanceSeed = seed;
    P.halRemjet = c("halRemjet");
    P.bloomEnable = b("bloomEnable"); P.bloomGauge = c("bloomGauge"); P.bloomStrength = (float)d("bloomStrength"); P.bloomRadius = (float)d("bloomRadius");
    P.damageGauge = c("damageGauge"); P.hairStyle = c("hairStyle"); P.scratchStyle = c("scratchStyle");
    P.mode = c("mode"); P.srcSpace = menuToEngine(kSrcMenuOrder, SRC_COUNT, c("srcMenu"));
    if (P.mode == MODE_HG_ONLY) P.srcSpace = 6;   // Halation & Grain Only: colour space is fixed to Rec.709 (gamma 2.4) = SRC_REC709
    P.display = c("display"); P.useGpu = b("useGpu");   // (these two were inside the comment above until 1.0.0, so Output and Use GPU did nothing)
    P.camExposure = (float)d("camExposure"); P.camTemp = (float)d("camTemperature"); P.camTint = (float)d("camTint");
    P.camcStyle = c("camcStyle"); P.camcSoft = (float)d("camcSoft"); P.camcDetail = (float)d("camcDetail"); P.camcChroma = (float)d("camcChroma");
    P.camcNoise = (float)d("camcNoise"); P.camcSat = (float)d("camcSat"); P.camcKnee = (float)d("camcKnee"); P.camcBlack = (float)d("camcBlack");
    P.camcScan = (float)d("camcScan"); P.camcGamma = c("camcGamma"); P.camcSmear = (float)d("camcSmear"); P.camcTape = (float)d("camcTape");
    P.camcComp = (float)d("camcComp"); P.camcJpeg = (float)d("camcJpeg"); P.camcGlitch = (float)d("camcGlitch");
    P.negStock = menuToEngine(kStockMenuOrder, kStockMenuCount, c("stockMenu")); P.engineMode = c("engineMode");
    {   // the Halation & Grain Only Style menu holds the ISO (0..2) or a Bleach Bypass amount (3..12; the ISO then stays as set)
        const int hg = c("grainHgStyle");
        P.grainIso = (P.mode == MODE_HG_ONLY && hg < 3) ? (hg < 0 ? 0 : hg) : c("grainIso");
    }
    P.grainBleach = grainUsesBleach(P.mode, P.negStock) ? grainBleachFrom(c("grainBbStyle")) :                  // the Bleach Bypass stock's grain
                    (P.mode == MODE_HG_ONLY ? grainBleachHg(c("grainHgStyle")) : 0.0f);                       // or chosen in H&G Only
    P.physicalPrintStock = c("physicalPrintStock");
    P.physicalExposure = (float)d("physicalExposure"); P.physicalNegContrast = (float)d("physicalNegContrast");
    P.physicalPrintExposure = (float)d("physicalPrintExposure"); P.physicalPrintContrast = (float)d("physicalPrintContrast");
    P.physicalMtf = c("physicalMtf");
    P.physicalDir = (float)d("physicalDir"); P.physicalDirSize = (float)d("physicalDirSize");
    P.physicalNegBleach = (float)d("physicalNegBleach"); P.physicalPrintBleach = (float)d("physicalPrintBleach");
    P.physicalPreflash = (float)d("physicalPreflash");
    P.gamutComp = (float)d("gamutComp");

    P.halEnable = b("halEnable"); P.halGauge = c("halGauge"); P.halRadius = (float)d("halRadius");
    P.halStrength = (float)d("halStrength"); P.halSat = (float)d("halSat");
    P.halSharp = clamp01(0.82f + 0.5f * (float)d("halSharpness"));       // Sharpness 0 = the calibrated default threshold
    P.halR = (float)d("halR"); P.halG = (float)d("halG"); P.halB = (float)d("halB");
    P.auraStrength = (float)d("auraStrength"); P.auraSize = (float)d("auraSize"); P.auraGreen = (float)d("auraGreen");

    P.grainEnable = b("grainEnable"); P.grainGauge = c("grainGauge"); P.grainStrength = (float)d("grainStrength");
    P.grainSat = clamp01(0.5f * (float)d("grainSaturation")); P.grainAutoTime = b("grainAutoTime"); P.grainTimeOffset = (float)d("grainTimeOffset");
    P.grainSoft = clamp01(0.5f + 0.5f * (float)d("grainSoftness")); P.grainStreaks = (float)d("grainStreaks");
    P.grainDesq = (float)d("grainDesq"); P.grainSize = (float)d("grainSize");
    P.grainModel = c("grainModel");
    P.gSh = clamp02(1.0f + (float)d("grainShadows")); P.gMid = clamp02(1.0f + (float)d("grainMidtones")); P.gHi = clamp02(0.8f * (1.0f + (float)d("grainHighlights")));
    P.grainToneStyle = c("grainToneStyle"); P.grainRough = clampSigned1((float)d("grainRoughness"));
    P.chan[0] = (float)d("chanR"); P.chan[1] = (float)d("chanG"); P.chan[2] = (float)d("chanB");
    P.granuleBright = clampSigned1((float)d("granuleBright")); P.granuleDark = clampSigned1((float)d("granuleDark"));
    P.dustDark = clamp01((float)d("dustDarkMix")); P.dustStyle = dustStyleFrom(b("dustEnable"), c("dustLevel")); P.dustStrength = (float)d("dustStrength");

    P.weaveStyle = c("weaveStyle"); P.weaveStrength = (float)d("weaveStrength");
    P.breathStyle = c("breathStyle"); P.breathStrength = (float)d("breathStrength");

    P.neutralize = (float)d("neutralize"); P.richness = (float)d("richness"); P.vibrance = (float)d("vibrance");
    P.colorDensity = (float)d("colorDensity"); P.labContrast = (float)d("labContrast"); P.pushPull = (float)d("pushPull");
    P.defog = (float)d("defog");
    P.splitIntensity = (float)d("splitIntensity"); P.splitHue = (float)d("splitHue"); P.splitHi = (float)d("splitHi");
    P.splitSh = (float)d("splitSh"); P.splitPivot = (float)d("splitPivot"); P.splitDead = (float)d("splitDead");
    P.printerInvert = b("printerInvert");
    P.pLight[0] = (float)d("pLightR"); P.pLight[1] = (float)d("pLightG"); P.pLight[2] = (float)d("pLightB");
    P.fineDetail = (float)d("fineDetail"); P.fineEdge = (float)d("fineEdge"); P.fineSize = (float)d("fineSize");
    P.coarseDetail = (float)d("coarseDetail"); P.coarseEdge = (float)d("coarseEdge"); P.coarseSize = (float)d("coarseSize");

    P.printSystem = c("printSystem"); P.printStyle = c("printStyle");
    P.pTone = (float)d("pTone"); P.pColor = (float)d("pColor"); P.pNeutral = (float)d("pNeutral"); P.pBlack = (float)d("pBlack");
    P.teleRolloff = (float)d("teleRolloff"); P.telePrintColor = (float)d("telePrintColor"); P.teleBlack = (float)d("teleBlack");
    P.hdrUnroll = (float)d("hdrUnroll");
    return P;
}

} // namespace film

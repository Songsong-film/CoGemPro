// CoGem Pro - parameter block shared by engine and OFX wrapper
#pragma once
#include <cstdint>

namespace film {

enum Mode { MODE_FULL = 0, MODE_NEG_ONLY = 1, MODE_PRINT_ONLY = 2, MODE_HG_ONLY = 3, MODE_CAMCORDER = 4 };

struct Params {
    // ---- global
    int   mode = MODE_FULL;
    int   srcSpace = 0;        // see Color.h SourceSpace
    int   display = 0;         // see Color.h DisplaySpace
    bool  useGpu = true;       // try the OpenCL path first, CPU is the automatic fallback
    double time = 0;           // frame number
    uint32_t instanceSeed = 0; // per-instance random start for grain / dust
    bool  bottomUp = false;    // the first row in memory is the bottom of the picture (OpenFX images); only Camcorder has an up and down

    // ---- camera
    float camExposure = 0, camTemp = 0, camTint = 0;

    // ---- camcorder (Mode = Camcorder): the format's raster, video tone, detail, chroma bleed, noise, tape, compression
    int   camcStyle = 1;       // 0 Hi8, 1 MiniDV, 2 VHS-C, 3 HDV (see kCamc in FilmEngine.h)
    float camcSoft = 1, camcDetail = 1, camcChroma = 1, camcNoise = 1, camcSat = 1;   // multipliers of the style's values
    float camcKnee = 0.5f;     // highlight compression (0 = little, 1 = strong); 0.5 = the style's knee
    float camcBlack = 1;       // black pedestal (multiplier of the style's lift)
    float camcScan = 0.5f;     // interlace: how much every second line repeats the one above it (field doubling)
    float camcSmear = 1;       // CCD smear: vertical streaks through bright lights
    float camcTape = 1;        // tape faults: line jitter, head switching, dropouts (MiniDV / HDV: lost blocks)
    float camcComp = 1;        // the format's own compression (MiniDV: DV, HDV: MPEG-2; the analogue tapes have none)
    float camcJpeg = 0;        // JPEG damage: block compression on top, 0 none .. 1 about quality 4
    float camcGlitch = 0;      // broken blocks (bit errors in the compressed picture), 0..1
    bool  camcRaster = true;   // false: full resolution, no format raster (LUT generator)
    int   camcGamma = 0;       // 0 Video (Rec.709 camera curve: darker mids, more contrast), 1 Natural (keeps the source tone)

    // ---- negative color & tone
    int   negStock = 0;
    int   engineMode = 0;       // 0 look-based, 1 shared density-domain physical film engine
    int   physicalPrintStock = 0;
    float physicalExposure = 0.0f;
    float physicalNegContrast = 1.0f;
    float physicalPrintExposure = 0.0f;
    float physicalPrintContrast = 1.0f;
    int   physicalMtf = 1;              // film sharpness: 0 off, 1 the stock's datasheet MTF (scatter + adjacency effect)
    float physicalDir = 0.0f;           // DIR couplers: interimage added to the stock's own (0..1; 1 = twice the stock's)
    float physicalDirSize = 25.0f;      // the interimage inhibitor's diffusion, um on the film (0 = none; = kInterimageDiffusionUm)
    float physicalNegBleach = 0.0f;     // negative bleach bypass (0..1)
    float physicalPrintBleach = 0.0f;   // print bleach bypass (0..1)
    float physicalPreflash = 0.0f;      // print preflash, percent of the grey printer exposure (0..10)
    float gamutComp = 0.5f;

    // ---- halation / aura
    bool  halEnable = true;
    int   halGauge = 2;        // 0 8mm, 1 16mm, 2 Super 35, 3 full-frame 35, 4 65mm
    float halRadius = 1, halStrength = 1, halSharp = 0.82f, halSat = 1;
    float halR = 1, halG = 1, halB = 1;
    float auraStrength = 0, auraSize = 1, auraGreen = 0.3f;
    int   halRemjet = 0;       // 0 standard, 1 "No Remjet" (no anti-halation layer)
    bool  bloomEnable = false; int bloomGauge = 2; float bloomStrength = 1, bloomRadius = 1;

    // ---- grain / dust
    bool  grainEnable = true;
    int   grainGauge = 2;
    float grainStrength = 1, grainSat = 0.5f;
    bool  grainAutoTime = true;
    float grainTimeOffset = 0;
    float grainSoft = 0.5f, grainStreaks = 0, grainDesq = 1;
    int   grainIso = 1;        // 0 ISO 50, 1 ISO 250, 2 ISO 500
    float grainBleach = 0;     // Bleach Bypass grain 0..1 (Bleach Bypass stock, Style 10% .. Full); > 0 replaces the ISO profile
    float grainSize = 1;       // manual grain size multiplier on top of Gauge / ISO / Softness (1 = unchanged)
    float gSh = 1, gMid = 1, gHi = 1;
    float chan[3] = {1, 1, 1};
    float granuleBright = 0, granuleDark = 0;   // scale of the brightening / darkening grains: x (1 + value), -1..1
    float grainRough = 0;      // -1..1: shifts the luma texture to the coarse (+) or the fine (-) field
    int   grainToneStyle = 0;  // 0 Simple (linear between shadows / mids / highlights), 1 Smooth (quadratic blend)
    int   grainModel = 1;      // 1.5.0, physical engine: 0 Exposure (grain on the exposure, up to 1.4.1), 1 Density (on the negative's density)
    int   dustStyle = 0;       // 0 off, 1 very light, 2 light, 3 normal, 4 heavy, 5 very heavy, 6 minimum (appended)
    int   hairStyle = 0, scratchStyle = 0;   // 0 off, 1 light, 2 normal, 3 heavy
    int   damageGauge = 2;     // film damage size / frequency by format: 8mm, 16mm, Super 35, full-frame 35, 65mm
    float dustStrength = 1;    // dust specks only (hair and scratches are always at full strength)
    float dustDark = 0;        // 0..1: share of the dust specks that are dark (0 = the default 25 %)

    // ---- gate weave / flicker
    int   weaveStyle = 0;      // 0 off, 1 35mm, 2 16mm, 3 8mm, 4 65mm
    float weaveStrength = 1;
    int   breathStyle = 0;     // film breath: 0 off, 1 8mm, 2 16mm, 3 35mm, 4 65mm
    float breathStrength = 1;

    // ---- lab
    float neutralize = 0, richness = 0, vibrance = 0, colorDensity = 0;
    float labContrast = 0, pushPull = 0, defog = 0;
    float splitIntensity = 0, splitHue = 200, splitHi = 1, splitSh = 1, splitPivot = 0, splitDead = 0.5f;
    bool  printerInvert = true;
    float pLight[3] = {0, 0, 0};
    float fineDetail = 0, fineEdge = 0.5f, fineSize = 1;
    float coarseDetail = 0, coarseEdge = 0.5f, coarseSize = 1;

    // ---- print
    int   printSystem = 0;     // 0 cinema, 1 simple telecine
    int   printStyle = 1;      // 0 full, 1 standard, 2 extended, 3 custom
    float pTone = -0.3f, pColor = 0.35f, pNeutral = 0.2f, pBlack = 0.7f;
    float teleRolloff = 0.5f, telePrintColor = 0, teleBlack = 0.3f;

    // ---- display
    float hdrUnroll = 0;
};

inline bool usesPhysicalFilm(const Params& p) {
    return p.engineMode == 1 && p.mode != MODE_HG_ONLY && p.mode != MODE_CAMCORDER;
}
// 1.5.0: the physical engine puts the grain on the developed negative's density (Grain Model = Density)
inline bool usesDensityGrain(const Params& p) { return usesPhysicalFilm(p) && p.grainModel == 1; }

} // namespace film

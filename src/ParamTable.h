// CoGem Pro - parameter table (drives UI creation, reading and looks)
#pragma once
#include <cstddef>
#include <cstring>

namespace film {

// PT_P: push button (an action, no value), PT_S: text; for PT_S the default text is in opts
enum PType { PT_D = 0, PT_B = 1, PT_C = 2, PT_P = 3, PT_S = 4 };

struct ParamDef {
    PType type;
    const char* name;
    const char* label;
    const char* group;   // group id, nullptr = top level
    double def, mn, mx;  // for choice: def = default index, mn/mx unused; for bool: def = 0/1
    const char* opts;    // choice options separated by '|'
    bool hidden = false; // kept so that saved projects load, but not shown (a newer parameter replaces it)
};

struct GroupDef { const char* id; const char* label; bool open; const char* parent = nullptr; };   // parent: sub-group of another group

// every group starts closed when the plug-in is added (1.3.2; before, Camcorder, Physical, Halation, Grain, Dust and the
// LUT Generator were open)
static const GroupDef kGroups[] = {
    {"grpCamera", "Camera", false}, {"grpNegative", "Negative", false}, {"grpPhysical", "Physical Film Engine", false},
    {"grpHalation", "Halation", false}, {"grpHalColor", "Color", false, "grpHalation"}, {"grpAura", "Aura & Remjet", false, "grpHalation"},
    {"grpBloom", "Bloom", false},
    {"grpGrain", "Grain", false},
    {"grpGrainSpatial", "Spatial Characteristics", false, "grpGrain"}, {"grpGrainTone", "Tonal Distribution", false, "grpGrain"},
    {"grpGrainChan", "Channel Mix", false, "grpGrain"}, {"grpGrainGranule", "Granule Brightness", false, "grpGrain"},
    {"grpDust", "Dust", false, "grpGrain"}, {"grpGrainDamage", "Film Damage", false, "grpGrain"}, {"grpGrainAdv", "Advanced", false, "grpGrain"},
    {"grpWeave", "Weave & Breath", false}, {"grpLab", "Lab", false},
    {"grpAcutance", "Acutance", false}, {"grpPrint", "Print", false}, {"grpCamc", "Camcorder", false}, {"grpDisplay", "Display", false},
    {"grpLut", "LUT Generator", false},
};

#define GAUGES "8mm|16mm|35mm|ff35mm|65mm"
// s = Super; ff35mm = full-frame 35 (36 x 24 mm)
#define HAL_STYLES "s8mm|s16mm|s35mm|ff35mm|65mm"
// old Grain Style (hidden since 1.4.0) = gauge x ISO (index = gauge * 3 + iso): 0..2 s8mm, 3..5 s16mm, 6..8 s35mm, 9..11 ff35mm, 12..14 65mm; ISO 50D / 250D / 500T
#define GRAIN_STYLES "s8mm 50D|s8mm 250D|s8mm 500T|s16mm 50D|s16mm 250D|s16mm 500T|s35mm 50D|s35mm 250D|s35mm 500T|ff35mm 50D|ff35mm 250D|ff35mm 500T|65mm 50D|65mm 250D|65mm 500T"
// Grain Style (1.4.0): the ISO profiles; with the Bleach Bypass film stock a second Style menu (Bleach Bypass 10% .. Full) takes
// its place. The format is the separate Gauge menu.
#define GRAIN_TYPES "50D|250D|500T"
// Halation & Grain Only has no film stock: its Style menu offers both (0..2 = 50D / 250D / 500T, 3..12 = Bleach Bypass 10% .. Full)
#define GRAIN_HG_STYLES "50D|250D|500T|Bleach Bypass 10%|Bleach Bypass 20%|Bleach Bypass 30%|Bleach Bypass 40%|Bleach Bypass 50%|Bleach Bypass 60%|Bleach Bypass 70%|Bleach Bypass 80%|Bleach Bypass 90%|Bleach Bypass Full"
#define GRAIN_BB_STYLES "Bleach Bypass 10%|Bleach Bypass 20%|Bleach Bypass 30%|Bleach Bypass 40%|Bleach Bypass 50%|Bleach Bypass 60%|Bleach Bypass 70%|Bleach Bypass 80%|Bleach Bypass 90%|Bleach Bypass Full"
// Shown menu only: the engine reads the hidden dustStyle (saved with the project), and on load this menu is set again from it
// (FilmEmulator constructor), so Minimum could be put first without changing what older projects show or render.
#define DUST_LEVELS "Minimum|Very Light|Light|Normal|Heavy|Very Heavy"
static const ParamDef kDefs[] = {
    // ---- top level
    {PT_C, "mode", "Mode", nullptr, 0, 0, 0, "Full|Negative|Print|Halation & Grain Only|Camcorder"},
    // Source: the shown menu is alphabetical; the hidden srcSpace keeps the old numbering (what the engine reads and projects store)
    {PT_C, "srcMenu", "Source", nullptr, 8, 0, 0,
     // label = input gamma / input gamut ("|" is the menu separator, so " / " is used)
     "ACEScct / ACES AP1|Apple Log / Rec.2020|ARRI LogC3 EI800 / ARRI Wide Gamut 3|ARRI LogC4 / ARRI Wide Gamut 4|BMDFilm Gen 5 / BMD Wide Gamut|Canon Log / Cinema Gamut|Canon Log 2 / Cinema Gamut|Canon Log 3 / Cinema Gamut|DaVinci Intermediate / DaVinci Wide Gamut|DJI D-Log / D-Gamut|Fujifilm F-Log / Rec.2020|Fujifilm F-Log2 / Rec.2020|Leica L-Log / Rec.2020|Linear / ACES AP1 (ACEScg)|Linear / Rec.709|Nikon N-Log / Rec.2020|Panasonic V-Log / V-Gamut|Rec.709 Gamma 2.4 / Rec.709|RED Log3G10 / REDWideGamut|Sony S-Log2 / S-Gamut|Sony S-Log3 / S-Gamut3|Sony S-Log3 / S-Gamut3.Cine|sRGB Gamma / Rec.709"},
    {PT_C, "srcSpace", "Source (old)", nullptr, 0, 0, 0,
     "DaVinci Intermediate / DaVinci Wide Gamut|ARRI LogC3 EI800 / ARRI Wide Gamut 3|ARRI LogC4 / ARRI Wide Gamut 4|Sony S-Log3 / S-Gamut3.Cine|RED Log3G10 / REDWideGamut|ACEScct / ACES AP1|Rec.709 Gamma 2.4 / Rec.709|Panasonic V-Log / V-Gamut|Canon Log 2 / Cinema Gamut|Canon Log 3 / Cinema Gamut|Fujifilm F-Log / Rec.2020|Fujifilm F-Log2 / Rec.2020|Apple Log / Rec.2020|BMDFilm Gen 5 / BMD Wide Gamut|Sony S-Log3 / S-Gamut3|Linear / Rec.709|Linear / ACES AP1 (ACEScg)|sRGB Gamma / Rec.709|Sony S-Log2 / S-Gamut|Nikon N-Log / Rec.2020|DJI D-Log / D-Gamut|Leica L-Log / Rec.2020|Canon Log / Cinema Gamut", true},
    {PT_B, "useGpu", "Use GPU", nullptr, 1, 0, 0, nullptr},
    {PT_C, "lookPreset", "Look", nullptr, 0, 0, 0, "Custom|Clean|Ideal 35mm|Full 35mm|16mm|8mm|Portra 400|Vision3 500T|Velvia 50|Cinestill 800T|Tri-X 400|Eterna 500T|HP5 Plus 400|Double-X 5222|Agfa Vista 200|Full Frame 35|Neon Dusk|Sun-Faded|Silver Ash|Golden Haze|Cold Steel|Pastel Pop|Clean White|Mint Pastel"},
    {PT_P, "lookPrev", "< Previous Look", nullptr, 0, 0, 0, nullptr},        // steps through the Look menu (Custom is skipped)
    {PT_P, "lookNext", "Next Look >", nullptr, 0, 0, 0, nullptr},

    // ---- camera
    {PT_D, "camExposure", "Exposure", "grpCamera", 0, -4, 4, nullptr},
    {PT_D, "camTemperature", "Temp (K)", "grpCamera", 0, -2000, 2000, nullptr},
    {PT_D, "camTint", "Tint", "grpCamera", 0, -100, 100, nullptr},

    // ---- negative colour & tone
    // Film Engine defaults to Physical density (Look-based up to 1.4.1), the same engine every Look uses. The menu order stays
    // 0 = Look-based, 1 = Physical density, so saved values keep their meaning
    {PT_C, "engineMode", "Film Engine", "grpNegative", 1, 0, 0, "Look-based|Physical density"},
    // Stock: the shown menu is Neutral .. B&W in the old order, then the other stocks alphabetically; the hidden negStock keeps the old
    // numbering (what the engine reads, the Looks write and saved projects store)
    {PT_C, "stockMenu", "Stock", "grpNegative", 0, 0, 0,
     "Neutral|Warm|Vivid|Vintage|Cross-Process|Bleach Bypass|B&W|Agfa APX 100|Agfa APX 400|Agfa Optima 200|Agfa Precisa CT100|Agfa Vista 200|Agfa Vista 400|Cinestill 50D|Cinestill 400D|Cinestill 800T|Fomapan 400|Fuji Acros 100|Fuji Astia 100F|Fuji C200|Fuji Classic Neg|Fuji Eterna 250D|Fuji Eterna 500T|Fuji Eterna Vivid|Fuji Neopan 400|Fuji Pro 160NS|Fuji Pro 400H|Fuji Provia 100F|Fuji Reala 100|Fuji Reala Ace|Fuji Superia 400|Fuji Velvia 50|Fuji Velvia 100|Harman Phoenix 200|Ilford Delta 100|Ilford Delta 400|Ilford Delta 3200|Ilford FP4 Plus 125|Ilford HP5 Plus 400|Ilford Ortho Plus 80|Ilford Pan F Plus 50|Ilford XP2 Super 400|Kentmere 400|Kodak ColorPlus 200|Kodak Double-X 5222|Kodak Ektachrome E100|Kodak Ektar 100|Kodak Gold 100|Kodak Gold 200|Kodak Kodachrome 64|Kodak Plus-X 125|Kodak Portra 160|Kodak Portra 400|Kodak Portra 800|Kodak Pro Image 100|Kodak T-Max 100|Kodak T-Max 400|Kodak T-Max P3200|Kodak Tri-X 400|Kodak Ultramax 400|Kodak Vision3 50D|Kodak Vision3 200T|Kodak Vision3 250D|Kodak Vision3 500T|Lomography Color 800|Lomography Metropolis|Rollei Retro 400S"},
    {PT_C, "negStock", "Stock (old)", "grpNegative", 0, 0, 0,
     "Neutral|Warm|Vivid|Vintage|Cross-Process|Bleach Bypass|B&W|Kodak Portra 160|Kodak Portra 400|Kodak Portra 800|Kodak Ektar 100|Kodak Gold 200|Kodak Ultramax 400|Kodak ColorPlus 200|Kodak Vision3 50D|Kodak Vision3 250D|Kodak Vision3 500T|Kodak Ektachrome E100|Cinestill 800T|Kodak Tri-X 400|Fuji Velvia 50|Fuji Provia 100F|Fuji Astia 100F|Fuji Superia 400|Fuji Pro 400H|Fuji C200|Fuji Eterna 500T|Fuji Eterna Vivid|Fuji Acros 100|Agfa Vista 200|Agfa Vista 400|Agfa Optima 200|Agfa Precisa CT100|Agfa APX 100|Agfa APX 400|Ilford HP5 Plus 400|Ilford FP4 Plus 125|Ilford Pan F Plus 50|Ilford Delta 100|Ilford Delta 3200|Kodak T-Max 100|Kodak T-Max 400|Kodak Plus-X 125|Kodak Double-X 5222|Fuji Neopan 400|Kodak Vision3 200T|Kodak Kodachrome 64|Kodak Pro Image 100|Kodak Gold 100|Fuji Pro 160NS|Fuji Reala 100|Fuji Velvia 100|Fuji Eterna 250D|Cinestill 50D|Cinestill 400D|Lomography Color 800|Lomography Metropolis|Harman Phoenix 200|Ilford Delta 400|Ilford XP2 Super 400|Ilford Ortho Plus 80|Kodak T-Max P3200|Fomapan 400|Kentmere 400|Rollei Retro 400S|Fuji Reala Ace|Fuji Classic Neg", true},
    {PT_D, "gamutComp", "Gamut Comp", "grpNegative", 0.5, 0, 1, nullptr},

    // ---- physical density-domain engine. Curves are explicitly identified as approximations until calibrated.
    {PT_C, "physicalPrintStock", "Print / Scan", "grpPhysical", 0, 0, 0, "Kodak 2383 print (datasheet)|Neutral positive scan|Linear|Cineon Film Log|Fujifilm 3513DI print (datasheet)|Kodak Endura Premier paper (datasheet)"},
    {PT_D, "physicalExposure", "Exposure Offset (stops)", "grpPhysical", 0.0, -5, 5, nullptr},
    {PT_D, "physicalNegContrast", "Negative Contrast", "grpPhysical", 1.0, 0.5, 1.5, nullptr},
    {PT_D, "physicalPrintExposure", "Printer Exposure (stops)", "grpPhysical", 0.0, -3, 3, nullptr},
    {PT_D, "physicalPrintContrast", "Print Contrast", "grpPhysical", 1.0, 0.5, 1.5, nullptr},
    // 1.4.0: development and printing effects (0 = off; with all of them off the picture is the 1.3.2 one)
    // film sharpness from the datasheet MTF charts: light scatter in each layer + the adjacency (edge) effect of development
    {PT_C, "physicalMtf", "Film Sharpness (MTF)", "grpPhysical", 1, 0, 0, "Off|Datasheet"},
    {PT_D, "physicalDir", "DIR Couplers", "grpPhysical", 0.0, 0, 1, nullptr},
    {PT_D, "physicalDirSize", "DIR Diffusion (um)", "grpPhysical", 25.0, 0, 150, nullptr},   // = kInterimageDiffusionUm
    {PT_D, "physicalNegBleach", "Negative Bleach Bypass", "grpPhysical", 0.0, 0, 1, nullptr},
    {PT_D, "physicalPreflash", "Print Preflash (%)", "grpPhysical", 0.0, 0, 10, nullptr},
    {PT_D, "physicalPrintBleach", "Print Bleach Bypass", "grpPhysical", 0.0, 0, 1, nullptr},

    // ---- halation
    {PT_B, "halEnable", "Enabled", "grpHalation", 1, 0, 0, nullptr},
    {PT_C, "halGauge", "Style", "grpHalation", 2, 0, 0, HAL_STYLES},
    {PT_D, "halRadius", "Radius", "grpHalation", 1.0, 0.25, 4, nullptr},
    {PT_D, "halStrength", "Strength", "grpHalation", 1.0, 0, 2, nullptr},
    {PT_D, "halSharpness", "Sharpness", "grpHalation", 0.0, -1, 1, nullptr},      // 0 = the calibrated default (halSharp 0.82)
    {PT_D, "halSharp", "Sharpness (old)", "grpHalation", 0.82, 0, 1, nullptr, true},
    {PT_D, "halSat", "Saturation", "grpHalColor", 1.0, 0, 2, nullptr},
    {PT_D, "halR", "Red", "grpHalColor", 1.0, 0, 3, nullptr},
    {PT_D, "halG", "Green", "grpHalColor", 1.0, 0, 3, nullptr},
    {PT_D, "halB", "Blue", "grpHalColor", 1.0, 0, 3, nullptr},
    {PT_C, "halRemjet", "Remjet", "grpAura", 0, 0, 0, "Standard|No Remjet"},
    {PT_D, "auraStrength", "Aura Strength", "grpAura", 0.0, 0, 2, nullptr},
    {PT_D, "auraSize", "Aura Size", "grpAura", 1.0, 0.25, 4, nullptr},
    {PT_D, "auraGreen", "Aura Green", "grpAura", 0.3, 0, 1, nullptr},

    // ---- bloom
    {PT_B, "bloomEnable", "Enable", "grpBloom", 0, 0, 0, nullptr},
    {PT_C, "bloomGauge", "Gauge", "grpBloom", 2, 0, 0, GAUGES},
    {PT_D, "bloomStrength", "Strength", "grpBloom", 1.0, 0, 2, nullptr},
    {PT_D, "bloomRadius", "Radius", "grpBloom", 1.0, 0.25, 4, nullptr},

    // ---- Grain: Enabled, Style, Gauge, Strength, Size, Saturation; the rest is in sub-groups (1.6.0 menu layout)
    {PT_B, "grainEnable", "Enabled", "grpGrain", 1, 0, 0, nullptr},
    {PT_C, "grainType", "Style", "grpGrain", 1, 0, 0, GRAIN_TYPES},               // writes grainIso (see changedParam); hidden with the Bleach Bypass stock
    {PT_C, "grainBbStyle", "Style", "grpGrain", 2, 0, 0, GRAIN_BB_STYLES},        // only shown (and used) with the Bleach Bypass stock
    {PT_C, "grainHgStyle", "Style", "grpGrain", 1, 0, 0, GRAIN_HG_STYLES},        // only shown (and used) in Halation & Grain Only
    {PT_C, "grainFormat", "Gauge", "grpGrain", 2, 0, 0, GAUGES},                  // writes grainGauge
    {PT_D, "grainStrength", "Strength", "grpGrain", 1.0, 0, 3, nullptr},
    {PT_D, "grainSize", "Size", "grpGrain", 1.0, 0.25, 4, nullptr},                // manual grain size multiplier (was under Advanced up to 1.5.x)
    {PT_D, "grainSaturation", "Saturation", "grpGrain", 1.0, 0, 2, nullptr},      // grainSat = Saturation / 2 (1 = the default colour amount 0.5)
    // ---- Spatial Characteristics
    {PT_D, "grainSoftness", "Softness", "grpGrainSpatial", 0.0, -1, 1, nullptr},  // 0 = the default softness (grainSoft 0.5)
    {PT_D, "grainRoughness", "Roughness", "grpGrainSpatial", 0.0, -1, 1, nullptr},   // + = coarser clumps (more of the coarse field), - = finer (grainRoughShare)
    {PT_D, "grainStreaks", "Streaks", "grpGrainSpatial", 0.0, 0, 1, nullptr},
    {PT_D, "grainDesq", "Desqueeze", "grpGrainSpatial", 1.0, 1, 2, nullptr},
    // ---- Tonal Distribution
    {PT_C, "grainToneStyle", "Style", "grpGrainTone", 0, 0, 0, "Simple|Smooth"},   // Simple: linear between the three tones; Smooth: quadratic blend
    {PT_D, "grainShadows", "Shadows", "grpGrainTone", 0.0, -1, 1, nullptr},       // grain amount x (1 + value)
    {PT_D, "grainMidtones", "Midtones", "grpGrainTone", 0.0, -1, 1, nullptr},     // grain amount x (1 + value)
    {PT_D, "grainHighlights", "Highlights", "grpGrainTone", 0.0, -1, 1, nullptr}, // grain amount x 0.8 x (1 + value)
    // ---- Channel Mix
    {PT_D, "chanR", "Red", "grpGrainChan", 1.0, 0, 3, nullptr},
    {PT_D, "chanG", "Green", "grpGrainChan", 1.0, 0, 3, nullptr},
    {PT_D, "chanB", "Blue", "grpGrainChan", 1.0, 0, 3, nullptr},
    // ---- Granule Brightness: scale of the grains that brighten / darken the picture (the two halves of the grain's distribution)
    {PT_D, "granuleBright", "Bright Granules", "grpGrainGranule", 0.0, -1, 1, nullptr},
    {PT_D, "granuleDark", "Dark Granules", "grpGrainGranule", 0.0, -1, 1, nullptr},
    // ---- Dust (sub-group of Grain); Style, Strength and Dark Dust Mix are greyed out while it is off
    {PT_B, "dustEnable", "Enabled", "grpDust", 0, 0, 0, nullptr},                 // writes dustStyle (see changedParam)
    {PT_C, "dustLevel", "Style", "grpDust", 3, 0, 0, DUST_LEVELS},
    {PT_D, "dustStrength", "Strength", "grpDust", 1.0, 0, 2, nullptr},
    {PT_D, "dustDarkMix", "Dark Dust Mix", "grpDust", 0.0, 0, 1, nullptr},         // share of the dust specks that are dark (0 = the default 25 %)
    // ---- Film Damage: hair and scratches (and the format the damage size follows)
    {PT_C, "hairStyle", "Hair", "grpGrainDamage", 0, 0, 0, "Off|Light|Normal|Heavy"},
    {PT_C, "scratchStyle", "Scratches", "grpGrainDamage", 0, 0, 0, "Off|Light|Normal|Heavy"},
    {PT_C, "damageGauge", "Damage Gauge", "grpGrainDamage", 2, 0, 0, GAUGES},
    // ---- Advanced
    // 1.5.0, physical engine only: where the grain forms. Exposure = noise on the exposure before the negative (up to 1.4.1);
    // Density = on the developed negative's density (the default)
    {PT_C, "grainModel", "Grain Model", "grpGrainAdv", 1, 0, 0, "Exposure|Density"},
    {PT_B, "grainAutoTime", "Automatic Time Offset", "grpGrainAdv", 1, 0, 0, nullptr},
    {PT_D, "grainTimeOffset", "Time Offset", "grpGrainAdv", 0, 0, 10000, nullptr},   // only shown when the automatic offset is off
    // ---- older parameters that the ones above replace. They stay (hidden) so saved projects and the Look presets keep working:
    //      grainGauge / grainIso / dustStyle are what the engine reads, the Style / Gauge menus above write them.
    {PT_C, "grainGauge", "Gauge (old)", "grpGrain", 2, 0, 0, GAUGES, true},
    {PT_C, "grainStyle", "Style (old)", "grpGrain", 7, 0, 0, GRAIN_STYLES, true},  // format x ISO in one menu (until 1.4.0)
    {PT_C, "grainIso", "ISO (old)", "grpGrain", 1, 0, 0, "ISO 50|ISO 250|ISO 500", true},
    {PT_C, "dustStyle", "Dust (old)", "grpDust", 0, 0, 0, "Off|Very light|Light|Normal|Heavy|Very heavy|Minimum", true},
    {PT_D, "grainSoft", "Softness (old)", "grpGrain", 0.5, 0, 1, nullptr, true},
    {PT_D, "grainSat", "Saturation (old)", "grpGrain", 0.5, 0, 1, nullptr, true},
    {PT_D, "gSh", "Shadows (old)", "grpGrain", 1.0, 0, 2, nullptr, true},
    {PT_D, "gMid", "Midtones (old)", "grpGrain", 1.0, 0, 2, nullptr, true},
    {PT_D, "gHi", "Highlights (old)", "grpGrain", 0.8, 0, 2, nullptr, true},

    // ---- gate weave & film breath
    {PT_C, "weaveStyle", "Weave", "grpWeave", 0, 0, 0, "Off|35mm|16mm|8mm|65mm"},
    {PT_D, "weaveStrength", "Weave Strength", "grpWeave", 1.0, 0, 2, nullptr},
    {PT_C, "breathStyle", "Breath", "grpWeave", 0, 0, 0, "Off|8mm|16mm|35mm|65mm"},
    {PT_D, "breathStrength", "Breath Strength", "grpWeave", 1.0, 0, 2, nullptr},

    // ---- lab
    {PT_D, "neutralize", "Neutralize", "grpLab", 0, 0, 1, nullptr},
    {PT_D, "richness", "Richness", "grpLab", 0, -1, 1, nullptr},
    {PT_D, "vibrance", "Vibrance", "grpLab", 0, -1, 1, nullptr},
    {PT_D, "colorDensity", "Color Density", "grpLab", 0, -1, 1, nullptr},
    {PT_D, "labContrast", "Contrast", "grpLab", 0, -1, 1, nullptr},
    {PT_D, "pushPull", "Push/Pull", "grpLab", 0, -2, 2, nullptr},
    {PT_D, "defog", "De-Fog", "grpLab", 0, 0, 1, nullptr},
    {PT_D, "splitIntensity", "Split Amount", "grpLab", 0, 0, 1, nullptr},
    {PT_D, "splitHue", "Split Hue", "grpLab", 200, 0, 360, nullptr},
    {PT_D, "splitHi", "Split Highs", "grpLab", 1, 0, 2, nullptr},
    {PT_D, "splitSh", "Split Shadows", "grpLab", 1, 0, 2, nullptr},
    {PT_D, "splitPivot", "Split Pivot", "grpLab", 0, -3, 3, nullptr},
    {PT_D, "splitDead", "Split Deadzone", "grpLab", 0.5, 0, 3, nullptr},
    {PT_B, "printerInvert", "Invert Lights", "grpLab", 1, 0, 0, nullptr},
    {PT_D, "pLightR", "Light Red", "grpLab", 0, -25, 25, nullptr},
    {PT_D, "pLightG", "Light Green", "grpLab", 0, -25, 25, nullptr},
    {PT_D, "pLightB", "Light Blue", "grpLab", 0, -25, 25, nullptr},

    // ---- acutance
    {PT_D, "fineDetail", "Fine Detail", "grpAcutance", 0, -1, 1, nullptr},
    {PT_D, "fineEdge", "Fine Edge", "grpAcutance", 0.5, 0, 1, nullptr},
    {PT_D, "fineSize", "Fine Size", "grpAcutance", 1, 0.5, 4, nullptr},
    {PT_D, "coarseDetail", "Coarse Detail", "grpAcutance", 0, -1, 1, nullptr},
    {PT_D, "coarseEdge", "Coarse Edge", "grpAcutance", 0.5, 0, 1, nullptr},
    {PT_D, "coarseSize", "Coarse Size", "grpAcutance", 1, 0.5, 4, nullptr},

    // ---- print
    {PT_C, "printSystem", "System", "grpPrint", 4, 0, 0, "Cinema|Telecine|Linear|Cineon Film Log|Kodak 2383 Print Film|Fujifilm 3513DI Print Film|Kodak Endura Premier Paper"},
    {PT_C, "printStyle", "Style", "grpPrint", 1, 0, 0, "Full|Standard|Extended|Custom"},
    {PT_D, "pTone", "Tone Curve", "grpPrint", -0.3, -1, 1, nullptr},
    {PT_D, "pColor", "Color", "grpPrint", 0.35, 0, 1, nullptr},
    {PT_D, "pNeutral", "Neutral Bal", "grpPrint", 0.2, 0, 1, nullptr},
    {PT_D, "pBlack", "Black Point", "grpPrint", 0.7, 0, 1, nullptr},
    {PT_D, "teleRolloff", "Rolloff", "grpPrint", 0.5, 0, 1, nullptr},
    {PT_D, "telePrintColor", "Print Color", "grpPrint", 0, 0, 1, nullptr},
    {PT_D, "teleBlack", "Tele Black", "grpPrint", 0.3, 0, 1, nullptr},

    // ---- Camcorder (used by Mode = Camcorder; Camera above still sets exposure and white balance)
    {PT_C, "camcStyle", "Style", "grpCamc", 1, 0, 0, "Hi8|MiniDV|VHS-C|HDV"},
    {PT_C, "camcGamma", "Gamma", "grpCamc", 0, 0, 0, "Video|Natural"},
    {PT_D, "camcSoft", "Softness", "grpCamc", 1, 0, 2, nullptr},
    {PT_D, "camcDetail", "Detail", "grpCamc", 1, 0, 2, nullptr},
    {PT_D, "camcChroma", "Chroma Bleed", "grpCamc", 1, 0, 2, nullptr},
    {PT_D, "camcNoise", "Noise", "grpCamc", 1, 0, 3, nullptr},
    {PT_D, "camcSat", "Saturation", "grpCamc", 1, 0, 2, nullptr},
    {PT_D, "camcKnee", "Highlight Clip", "grpCamc", 0.5, 0, 1, nullptr},
    {PT_D, "camcBlack", "Black Lift", "grpCamc", 1, 0, 3, nullptr},
    {PT_D, "camcScan", "Interlace", "grpCamc", 0.25, 0, 1, nullptr},

    // ---- display
    {PT_C, "display", "Output", "grpDisplay", 0, 0, 0, "Rec.709|sRGB|P3-D65|Rec.2020 PQ"},
    {PT_D, "hdrUnroll", "HDR Unroll", "grpDisplay", 0, 0, 1, nullptr},
    // ---- LUT generator: bakes the colour part of the current settings (negative, lab, print) into a .cube file
    {PT_C, "lutSize", "LUT Size", "grpLut", 1, 0, 0, "17 (fast)|33 (standard)|65 (precise)"},
    {PT_S, "lutPath", "Save To", "grpLut", 0, 0, 0, ""},                      // empty = Documents (or home) folder, named after the Look
    {PT_P, "lutGenerate", "Generate LUT", "grpLut", 0, 0, 0, nullptr},
    {PT_S, "lutStatus", "Result", "grpLut", 0, 0, 0, ""},                      // shows where the file went (read only)
};
static const size_t kNumDefs = sizeof(kDefs) / sizeof(kDefs[0]);

// "< Previous Look" / "Next Look >": the next entry of the Look menu in either direction; entry 0 (Custom) is skipped and the
// list wraps around (idx = the current entry, dir > 0 next, dir < 0 previous, n = number of entries).
inline int nextLookIndex(int idx, int dir, int n) {
    if (n < 2) return 0;
    return dir > 0 ? (idx >= n - 1 || idx < 1 ? 1 : idx + 1) : (idx <= 1 ? n - 1 : idx - 1);
}

// dustStyle values (what the engine reads and projects store). The numbers never change; the Dust Style menu shows them in
// the order Minimum, Very Light .. Very Heavy (see dustStyleFrom / dustLevelFrom). Looks name the amount, not a menu position.
enum DustStyleValue { DUST_OFF = 0, DUST_VERY_LIGHT = 1, DUST_LIGHT = 2, DUST_NORMAL = 3, DUST_HEAVY = 4, DUST_VERY_HEAVY = 5, DUST_MINIMUM = 6 };

// ---- looks (Look Preset menu): name, value pairs applied when the menu changes
// Every Look sets Weave, Breath, Dust, Hair and Scratches to Off (user request): the Look only sets the film, glow and grain, the
// damage and motion effects are left for the user to turn on.
// 1.4.0: every Look runs on the Physical density engine (it sets Film Engine to Physical density). The film Looks keep the stock, the
// printer-lights etc. as they are. The original Looks were built on Lab, Split Tone and Print controls that the physical engine does
// not use, so they set the physical controls instead (exposure, contrast, printer lights, preflash, bleach bypass; fitted to what
// their Lab / Print settings did to a ColorChecker and a grey ramp, see tools/lookfit): Push/Pull is 0 in them because in the physical
// engine it is a development control. Their Lab / Split Tone values stay in for the Look-based engine.
struct LookSet { const char* name; double v; };
static const LookSet kLookClean[] = {
    {"negStock", 0}, {"halEnable", 1}, {"halGauge", 4}, {"halStrength", 0.3}, {"auraStrength", 0},
    {"grainEnable", 1}, {"grainGauge", 4}, {"grainStrength", 0.35}, {"weaveStyle", 0},
    {"breathStyle", 0}, {"dustStyle", DUST_OFF}, {"hairStyle", 0}, {"scratchStyle", 0}, {"printSystem", 0}, {"printStyle", 2}, {"engineMode", 1}, {nullptr, 0}};
static const LookSet kLookIdeal35[] = {
    {"negStock", 0}, {"halEnable", 1}, {"halGauge", 2}, {"halStrength", 0.7}, {"auraStrength", 0},
    {"grainEnable", 1}, {"grainGauge", 2}, {"grainStrength", 0.6}, {"weaveStyle", 0},
    {"breathStyle", 0}, {"dustStyle", DUST_OFF}, {"hairStyle", 0}, {"scratchStyle", 0}, {"printSystem", 0}, {"printStyle", 1}, {"engineMode", 1}, {nullptr, 0}};
static const LookSet kLookFull35[] = {
    {"negStock", 1}, {"halEnable", 1}, {"halGauge", 2}, {"halStrength", 1.0}, {"auraStrength", 0},
    {"grainEnable", 1}, {"grainGauge", 2}, {"grainStrength", 1.0}, {"weaveStyle", 0},
    {"breathStyle", 0}, {"dustStyle", DUST_OFF}, {"hairStyle", 0}, {"scratchStyle", 0}, {"printSystem", 0}, {"printStyle", 0}, {"engineMode", 1}, {nullptr, 0}};
static const LookSet kLook16mm[] = {
    {"negStock", 1}, {"halEnable", 1}, {"halGauge", 1}, {"halStrength", 1.1}, {"auraStrength", 0},
    {"grainEnable", 1}, {"grainGauge", 1}, {"grainStrength", 1.0}, {"weaveStyle", 0},
    {"breathStyle", 0}, {"dustStyle", DUST_OFF}, {"hairStyle", 0}, {"scratchStyle", 0}, {"printSystem", 0}, {"printStyle", 0}, {"engineMode", 1}, {nullptr, 0}};
static const LookSet kLook8mm[] = {
    {"negStock", 3}, {"halEnable", 1}, {"halGauge", 0}, {"halStrength", 1.2}, {"auraStrength", 0.4},
    {"grainEnable", 1}, {"grainGauge", 0}, {"grainStrength", 1.0}, {"weaveStyle", 0},
    {"breathStyle", 0}, {"dustStyle", DUST_OFF}, {"hairStyle", 0}, {"scratchStyle", 0}, {"printSystem", 0}, {"printStyle", 0}, {"engineMode", 1}, {nullptr, 0}};
static const LookSet kLookPortra400[] = {
    {"negStock", 8}, {"halEnable", 1}, {"halGauge", 2}, {"halStrength", 0.8}, {"auraStrength", 0.0},
    {"grainEnable", 1}, {"grainGauge", 2}, {"grainStrength", 0.9}, {"weaveStyle", 0},
    {"breathStyle", 0}, {"dustStyle", DUST_OFF}, {"hairStyle", 0}, {"scratchStyle", 0}, {"printSystem", 0}, {"printStyle", 1}, {"engineMode", 1}, {nullptr, 0}};
static const LookSet kLookVision3500T[] = {
    {"negStock", 16}, {"halEnable", 1}, {"halGauge", 2}, {"halStrength", 1.0}, {"auraStrength", 0.0},
    {"grainEnable", 1}, {"grainGauge", 2}, {"grainStrength", 1.0}, {"weaveStyle", 0},
    {"breathStyle", 0}, {"dustStyle", DUST_OFF}, {"hairStyle", 0}, {"scratchStyle", 0}, {"printSystem", 0}, {"printStyle", 0}, {"engineMode", 1}, {nullptr, 0}};
static const LookSet kLookVelvia50[] = {
    {"negStock", 20}, {"halEnable", 1}, {"halGauge", 2}, {"halStrength", 0.6}, {"auraStrength", 0.0},
    {"grainEnable", 1}, {"grainGauge", 2}, {"grainStrength", 1.0}, {"weaveStyle", 0},
    {"breathStyle", 0}, {"dustStyle", DUST_OFF}, {"hairStyle", 0}, {"scratchStyle", 0}, {"printSystem", 0}, {"printStyle", 0}, {"engineMode", 1}, {nullptr, 0}};
static const LookSet kLookCinestill800T[] = {
    {"negStock", 18}, {"halEnable", 1}, {"halGauge", 2}, {"halStrength", 1.3}, {"auraStrength", 0.0},
    {"grainEnable", 1}, {"grainGauge", 2}, {"grainStrength", 1.0}, {"weaveStyle", 0},
    {"breathStyle", 0}, {"dustStyle", DUST_OFF}, {"hairStyle", 0}, {"scratchStyle", 0}, {"printSystem", 0}, {"printStyle", 1}, {"engineMode", 1}, {nullptr, 0}};
static const LookSet kLookTriX400[] = {
    {"negStock", 19}, {"halEnable", 1}, {"halGauge", 1}, {"halStrength", 0.6}, {"auraStrength", 0.0},
    {"grainEnable", 1}, {"grainGauge", 1}, {"grainStrength", 1.0}, {"weaveStyle", 0},
    {"breathStyle", 0}, {"dustStyle", DUST_OFF}, {"hairStyle", 0}, {"scratchStyle", 0}, {"printSystem", 0}, {"printStyle", 0}, {"engineMode", 1}, {nullptr, 0}};
static const LookSet kLookEterna500T[] = {
    {"negStock", 26}, {"halEnable", 1}, {"halGauge", 2}, {"halStrength", 0.9}, {"auraStrength", 0.0},
    {"grainEnable", 1}, {"grainGauge", 2}, {"grainStrength", 0.9}, {"weaveStyle", 0},
    {"breathStyle", 0}, {"dustStyle", DUST_OFF}, {"hairStyle", 0}, {"scratchStyle", 0}, {"printSystem", 0}, {"printStyle", 1}, {"engineMode", 1}, {nullptr, 0}};
static const LookSet kLookHP5[] = {
    {"negStock", 35}, {"halEnable", 1}, {"halGauge", 2}, {"halStrength", 0.7}, {"auraStrength", 0},
    {"grainEnable", 1}, {"grainGauge", 2}, {"grainIso", 2}, {"grainStrength", 1.0}, {"weaveStyle", 0}, {"breathStyle", 0},
    {"dustStyle", DUST_OFF}, {"hairStyle", 0}, {"scratchStyle", 0}, {"printSystem", 0}, {"printStyle", 0}, {"engineMode", 1}, {nullptr, 0}};
static const LookSet kLookDoubleX[] = {
    {"negStock", 43}, {"halEnable", 1}, {"halGauge", 1}, {"halStrength", 0.8}, {"auraStrength", 0},
    {"grainEnable", 1}, {"grainGauge", 1}, {"grainIso", 2}, {"grainStrength", 1.0}, {"weaveStyle", 0}, {"breathStyle", 0},
    {"dustStyle", DUST_OFF}, {"hairStyle", 0}, {"scratchStyle", 0}, {"printSystem", 0}, {"printStyle", 0}, {"engineMode", 1}, {nullptr, 0}};
static const LookSet kLookVista200[] = {
    {"negStock", 29}, {"halEnable", 1}, {"halGauge", 2}, {"halStrength", 0.9}, {"auraStrength", 0},
    {"grainEnable", 1}, {"grainGauge", 2}, {"grainIso", 1}, {"grainStrength", 1.0}, {"weaveStyle", 0}, {"breathStyle", 0},
    {"dustStyle", DUST_OFF}, {"hairStyle", 0}, {"scratchStyle", 0}, {"printSystem", 0}, {"printStyle", 1}, {"engineMode", 1}, {nullptr, 0}};
static const LookSet kLookFullFrame35[] = {
    {"negStock", 0}, {"halEnable", 1}, {"halGauge", 3}, {"halStrength", 0.8}, {"auraStrength", 0},
    {"grainEnable", 1}, {"grainGauge", 3}, {"grainIso", 1}, {"grainStrength", 0.8}, {"weaveStyle", 0},
    {"breathStyle", 0}, {"dustStyle", DUST_OFF}, {"hairStyle", 0}, {"scratchStyle", 0}, {"printSystem", 0}, {"printStyle", 1}, {"engineMode", 1}, {nullptr, 0}};
// ---- original looks (not modelled on a film stock). Each one sets everything it relies on, so switching between them is predictable.
// Neon Dusk: night city. Teal shadows, magenta highlights, saturated colour, pink halation and a wide bloom around lights.
static const LookSet kLookNeonDusk[] = {
    {"camExposure", 0.0}, {"camTemperature", -250}, {"camTint", 18}, {"negStock", 2},
    {"halEnable", 1}, {"halGauge", 2}, {"halStrength", 1.3}, {"halRadius", 1.2}, {"halSat", 1.0}, {"halR", 1.0}, {"halG", 0.35}, {"halB", 0.9},
    {"bloomEnable", 1}, {"bloomGauge", 2}, {"bloomStrength", 1.0}, {"bloomRadius", 1.3}, {"auraStrength", 0.5},
    {"grainEnable", 1}, {"grainGauge", 2}, {"grainIso", 2}, {"grainStrength", 0.8}, {"weaveStyle", 0}, {"breathStyle", 0},
    {"dustStyle", DUST_OFF}, {"hairStyle", 0}, {"scratchStyle", 0},
    {"neutralize", 0.0}, {"richness", 0.3}, {"vibrance", 0.3}, {"colorDensity", 0.1}, {"labContrast", 0.25}, {"pushPull", 0}, {"defog", 0.0},
    {"splitIntensity", 0.7}, {"splitHue", 160}, {"splitHi", 0.8}, {"splitSh", 1.0}, {"splitPivot", -1.0}, {"splitDead", 0.3},
    {"fineDetail", 0.2}, {"coarseDetail", 0.0}, {"printSystem", 0}, {"printStyle", 1}, {"engineMode", 1}, {"printerInvert", 1},
    {"physicalExposure", -0.11}, {"physicalNegContrast", 1}, {"physicalPrintExposure", -0.11}, {"physicalPrintContrast", 1.03}, {"pLightR", 0.48}, {"pLightG", -0.21}, {"pLightB", 0.36}, {"physicalPreflash", 0}, {"physicalPrintBleach", 0}, {"physicalNegBleach", 0}, {nullptr, 0}};
// Sun-Faded: a print left in the sun. Lifted, milky blacks, low contrast, muted warm colour, 16mm grain.
static const LookSet kLookSunFaded[] = {
    {"camExposure", 0.2}, {"camTemperature", 450}, {"camTint", 8}, {"negStock", 3},
    {"halEnable", 1}, {"halGauge", 1}, {"halStrength", 0.8}, {"halRadius", 1.0}, {"halSat", 1.0}, {"halR", 1.0}, {"halG", 1.0}, {"halB", 1.0},
    {"bloomEnable", 1}, {"bloomGauge", 1}, {"bloomStrength", 0.5}, {"bloomRadius", 1.5}, {"auraStrength", 0.2},
    {"grainEnable", 1}, {"grainGauge", 1}, {"grainIso", 1}, {"grainStrength", 0.9}, {"weaveStyle", 0}, {"breathStyle", 0},
    {"dustStyle", DUST_OFF}, {"hairStyle", 0}, {"scratchStyle", 0},
    {"neutralize", 0.0}, {"richness", -0.3}, {"vibrance", -0.1}, {"colorDensity", -0.25}, {"labContrast", -0.35}, {"pushPull", 0}, {"defog", 0.4},
    {"splitIntensity", 0.25}, {"splitHue", 205}, {"splitHi", 1.0}, {"splitSh", 1.0}, {"splitPivot", 0.0}, {"splitDead", 0.5},
    {"fineDetail", -0.2}, {"coarseDetail", 0.0}, {"printSystem", 0}, {"printStyle", 2}, {"engineMode", 1}, {"printerInvert", 1},
    {"physicalExposure", 0.47}, {"physicalNegContrast", 0.87}, {"physicalPrintExposure", 0.31}, {"physicalPrintContrast", 0.83}, {"pLightR", -0.79}, {"pLightG", -0.9}, {"pLightB", -0.81}, {"physicalPreflash", 0.17}, {"physicalPrintBleach", 0.03}, {"physicalNegBleach", 0.07}, {nullptr, 0}};
// Silver Ash: gritty and drained. Bleach-bypass colour, hard contrast, dense shadows, coarse grain.
static const LookSet kLookSilverAsh[] = {
    {"camExposure", -0.15}, {"camTemperature", 0}, {"camTint", 0}, {"negStock", 5},
    {"halEnable", 1}, {"halGauge", 2}, {"halStrength", 0.3}, {"halRadius", 1.0}, {"halSat", 0.6}, {"halR", 1.0}, {"halG", 1.0}, {"halB", 1.0},
    {"bloomEnable", 0}, {"auraStrength", 0.0},
    {"grainEnable", 1}, {"grainGauge", 1}, {"grainIso", 2}, {"grainStrength", 1.3}, {"weaveStyle", 0}, {"breathStyle", 0},
    {"dustStyle", DUST_OFF}, {"hairStyle", 0}, {"scratchStyle", 0},
    {"neutralize", 0.0}, {"richness", -0.15}, {"vibrance", 0.0}, {"colorDensity", 0.25}, {"labContrast", 0.45}, {"pushPull", 0}, {"defog", 0.0},
    {"splitIntensity", 0.2}, {"splitHue", 210}, {"splitHi", 0.8}, {"splitSh", 1.0}, {"splitPivot", 0.0}, {"splitDead", 0.5},
    {"fineDetail", 0.3}, {"coarseDetail", 0.4}, {"printSystem", 0}, {"printStyle", 0}, {"engineMode", 1}, {"printerInvert", 1},
    {"physicalExposure", -0.2}, {"physicalNegContrast", 1.16}, {"physicalPrintExposure", -0.21}, {"physicalPrintContrast", 1.05}, {"pLightR", 0.24}, {"pLightG", 0.25}, {"pLightB", 0.17}, {"physicalPreflash", 0.4}, {"physicalPrintBleach", 0}, {"physicalNegBleach", 0.09}, {nullptr, 0}};
// Golden Haze: dreamy golden hour. Warm light, soft glow, amber halation, gentle contrast, fine grain.
static const LookSet kLookGoldenHaze[] = {
    {"camExposure", 0.1}, {"camTemperature", 500}, {"camTint", 12}, {"negStock", 1},
    {"halEnable", 1}, {"halGauge", 1}, {"halStrength", 1.2}, {"halRadius", 1.4}, {"halSat", 1.1}, {"halR", 1.0}, {"halG", 0.8}, {"halB", 0.5},
    {"bloomEnable", 1}, {"bloomGauge", 1}, {"bloomStrength", 1.5}, {"bloomRadius", 1.8}, {"auraStrength", 0.6},
    {"grainEnable", 1}, {"grainGauge", 2}, {"grainIso", 0}, {"grainStrength", 0.5}, {"weaveStyle", 0}, {"breathStyle", 0},
    {"dustStyle", DUST_OFF}, {"hairStyle", 0}, {"scratchStyle", 0},
    {"neutralize", 0.0}, {"richness", 0.2}, {"vibrance", 0.2}, {"colorDensity", -0.1}, {"labContrast", -0.15}, {"pushPull", 0}, {"defog", 0.1},
    {"splitIntensity", 0.35}, {"splitHue", 215}, {"splitHi", 1.0}, {"splitSh", 0.8}, {"splitPivot", 0.0}, {"splitDead", 0.5},
    {"fineDetail", -0.15}, {"coarseDetail", 0.0}, {"printSystem", 0}, {"printStyle", 1}, {"engineMode", 1}, {"printerInvert", 1},
    {"physicalExposure", 0.08}, {"physicalNegContrast", 1.02}, {"physicalPrintExposure", 0.05}, {"physicalPrintContrast", 0.99}, {"pLightR", -0.14}, {"pLightG", -0.26}, {"pLightB", -0.34}, {"physicalPreflash", 0.01}, {"physicalPrintBleach", 0}, {"physicalNegBleach", 0}, {nullptr, 0}};
// Cold Steel: icy and clean. Cool, drained colour with a blue-cyan shade in the shadows, crisp contrast, a pale blue-white glow.
static const LookSet kLookColdSteel[] = {
    {"camExposure", -0.1}, {"camTemperature", -600}, {"camTint", -6}, {"negStock", 0},
    {"halEnable", 1}, {"halGauge", 2}, {"halStrength", 0.5}, {"halRadius", 0.9}, {"halSat", 0.0}, {"halR", 0.6}, {"halG", 0.9}, {"halB", 1.3},
    {"bloomEnable", 1}, {"bloomGauge", 4}, {"bloomStrength", 0.5}, {"bloomRadius", 0.8}, {"auraStrength", 0.0},
    {"grainEnable", 1}, {"grainGauge", 2}, {"grainIso", 1}, {"grainStrength", 0.7}, {"weaveStyle", 0}, {"breathStyle", 0},
    {"dustStyle", DUST_OFF}, {"hairStyle", 0}, {"scratchStyle", 0},
    {"neutralize", 0.1}, {"richness", -0.25}, {"vibrance", -0.2}, {"colorDensity", 0.15}, {"labContrast", 0.25}, {"pushPull", 0}, {"defog", 0.0},
    {"splitIntensity", 0.3}, {"splitHue", 195}, {"splitHi", 0.3}, {"splitSh", 1.2}, {"splitPivot", 0.0}, {"splitDead", 0.5},
    {"fineDetail", 0.3}, {"coarseDetail", 0.1}, {"printSystem", 0}, {"printStyle", 1}, {"engineMode", 1}, {"printerInvert", 1},
    {"physicalExposure", -0.11}, {"physicalNegContrast", 1.03}, {"physicalPrintExposure", -0.05}, {"physicalPrintContrast", 0.94}, {"pLightR", 0.43}, {"pLightG", 0.33}, {"pLightB", 0.27}, {"physicalPreflash", 0.27}, {"physicalPrintBleach", 0.07}, {"physicalNegBleach", 0.18}, {nullptr, 0}};
// Pastel Pop: bright, airy and sweet. Lifted exposure, light milky blacks, soft pastel colour with pink highlights and mint shadows.
static const LookSet kLookPastelPop[] = {
    {"camExposure", 0.35}, {"camTemperature", 120}, {"camTint", 12}, {"negStock", 2},
    {"halEnable", 1}, {"halGauge", 1}, {"halStrength", 0.6}, {"halRadius", 1.3}, {"halSat", 0.0}, {"halR", 1.0}, {"halG", 0.6}, {"halB", 0.85},
    {"bloomEnable", 1}, {"bloomGauge", 1}, {"bloomStrength", 1.0}, {"bloomRadius", 1.6}, {"auraStrength", 0.3},
    {"grainEnable", 1}, {"grainGauge", 2}, {"grainIso", 0}, {"grainStrength", 0.45}, {"weaveStyle", 0}, {"breathStyle", 0},
    {"dustStyle", DUST_OFF}, {"hairStyle", 0}, {"scratchStyle", 0},
    {"neutralize", 0.0}, {"richness", 0.35}, {"vibrance", 0.4}, {"colorDensity", -0.2}, {"labContrast", -0.2}, {"pushPull", 0}, {"defog", 0.2},
    {"splitIntensity", 0.3}, {"splitHue", 165}, {"splitHi", 1.0}, {"splitSh", 0.8}, {"splitPivot", 0.5}, {"splitDead", 0.5},
    {"fineDetail", -0.1}, {"coarseDetail", 0.0}, {"printSystem", 0}, {"printStyle", 2}, {"engineMode", 1}, {"printerInvert", 1},
    {"physicalExposure", 0.42}, {"physicalNegContrast", 0.92}, {"physicalPrintExposure", 0.34}, {"physicalPrintContrast", 0.83}, {"pLightR", -0.48}, {"pLightG", -0.74}, {"pLightB", -0.49}, {"physicalPreflash", 0.37}, {"physicalPrintBleach", 0.02}, {"physicalNegBleach", 0}, {nullptr, 0}};
// Clean White: white-based and tidy. Bright, neutral whites, gentle contrast, almost no grain or glow, fine and crisp.
static const LookSet kLookCleanWhite[] = {
    {"camExposure", 0.2}, {"camTemperature", -70}, {"camTint", 0}, {"negStock", 0},
    {"halEnable", 1}, {"halGauge", 3}, {"halStrength", 0.2}, {"halRadius", 1.0}, {"halSat", 0.0}, {"halR", 1.0}, {"halG", 1.0}, {"halB", 1.0},
    {"bloomEnable", 1}, {"bloomGauge", 3}, {"bloomStrength", 0.35}, {"bloomRadius", 1.2}, {"auraStrength", 0.0},
    {"grainEnable", 1}, {"grainGauge", 3}, {"grainIso", 0}, {"grainStrength", 0.25}, {"weaveStyle", 0}, {"breathStyle", 0},
    {"dustStyle", DUST_OFF}, {"hairStyle", 0}, {"scratchStyle", 0},
    {"neutralize", 0.15}, {"richness", -0.05}, {"vibrance", 0.0}, {"colorDensity", -0.1}, {"labContrast", -0.05}, {"pushPull", 0}, {"defog", 0.08},
    {"splitIntensity", 0.0}, {"splitHue", 200}, {"splitHi", 1.0}, {"splitSh", 1.0}, {"splitPivot", 0.0}, {"splitDead", 0.5},
    {"fineDetail", 0.1}, {"coarseDetail", 0.0}, {"printSystem", 0}, {"printStyle", 1}, {"engineMode", 1}, {"printerInvert", 1},
    {"physicalExposure", -0.04}, {"physicalNegContrast", 1}, {"physicalPrintExposure", -0.02}, {"physicalPrintContrast", 0.99}, {"pLightR", -0.01}, {"pLightG", -0.03}, {"pLightB", -0.02}, {"physicalPreflash", 0.15}, {"physicalPrintBleach", 0.03}, {"physicalNegBleach", 0}, {nullptr, 0}};
// Mint Pastel: soft pastel with a faint green tone. Airy, low contrast, light colour, a hint of mint in the shadows and the glow.
static const LookSet kLookMintPastel[] = {
    {"camExposure", 0.25}, {"camTemperature", -80}, {"camTint", -10}, {"negStock", 0},
    {"halEnable", 1}, {"halGauge", 2}, {"halStrength", 0.35}, {"halRadius", 1.2}, {"halSat", 0.0}, {"halR", 0.8}, {"halG", 1.0}, {"halB", 0.85},
    {"bloomEnable", 1}, {"bloomGauge", 2}, {"bloomStrength", 0.7}, {"bloomRadius", 1.4}, {"auraStrength", 0.15},
    {"grainEnable", 1}, {"grainGauge", 2}, {"grainIso", 0}, {"grainStrength", 0.4}, {"weaveStyle", 0}, {"breathStyle", 0},
    {"dustStyle", DUST_OFF}, {"hairStyle", 0}, {"scratchStyle", 0},
    {"neutralize", 0.0}, {"richness", 0.1}, {"vibrance", 0.2}, {"colorDensity", -0.25}, {"labContrast", -0.25}, {"pushPull", 0}, {"defog", 0.15},
    {"splitIntensity", 0.2}, {"splitHue", 135}, {"splitHi", 0.15}, {"splitSh", 1.0}, {"splitPivot", 0.3}, {"splitDead", 0.5},
    {"fineDetail", -0.1}, {"coarseDetail", 0.0}, {"printSystem", 0}, {"printStyle", 2}, {"engineMode", 1}, {"printerInvert", 1},
    {"physicalExposure", 0.39}, {"physicalNegContrast", 0.89}, {"physicalPrintExposure", 0.32}, {"physicalPrintContrast", 0.86}, {"pLightR", -0.62}, {"pLightG", -0.5}, {"pLightB", -0.33}, {"physicalPreflash", 0.43}, {"physicalPrintBleach", 0}, {"physicalNegBleach", 0}, {nullptr, 0}};
static const int kNumLooks = 24;
static const LookSet* const kLooks[kNumLooks] = {nullptr, kLookClean, kLookIdeal35, kLookFull35, kLook16mm, kLook8mm,
    kLookPortra400, kLookVision3500T, kLookVelvia50, kLookCinestill800T, kLookTriX400, kLookEterna500T,
    kLookHP5, kLookDoubleX, kLookVista200, kLookFullFrame35, kLookNeonDusk, kLookSunFaded, kLookSilverAsh, kLookGoldenHaze, kLookColdSteel, kLookPastelPop, kLookCleanWhite, kLookMintPastel};

// A new instance starts on this Look (Vision3 500T: Look 7, negStock 16 = Kodak Vision3 500T). The parameter defaults in kDefs stay
// the 1.4.1 ones (Custom, Neutral, ...): a host may leave values at their default out of a saved project, so changing a default
// could change what an older project shows. Instead the plug-in applies this Look when an instance is created with every value
// still at its default (see allAtDefaults and the FilmEmulator constructor). Old instances that were never changed from the
// defaults look the same as a new one, so they start on this Look too; any other old instance keeps its values.
static const int kDefaultLook = 7;

// Is v the default of this parameter? (menus and check boxes compare as whole numbers; push buttons and text always count as default)
inline bool isDefaultValue(const ParamDef& d, double v) {
    if (d.type == PT_D) { const double e = v - d.def; return e < 1e-9 && e > -1e-9; }
    if (d.type == PT_B || d.type == PT_C) return (long)(v + (v < 0 ? -0.5 : 0.5)) == (long)(d.def + 0.5);
    return true;
}
// true when every value parameter is at its default. get(def, value) returns false for a parameter that carries keyframes
// (that counts as changed).
template <class Get> bool allAtDefaults(Get get) {
    for (size_t i = 0; i < kNumDefs; ++i) {
        const ParamDef& d = kDefs[i];
        if (d.type != PT_D && d.type != PT_B && d.type != PT_C) continue;
        double v = 0;
        if (!get(d, v) || !isDefaultValue(d, v)) return false;
    }
    return true;
}

// Shown menu position -> the numbering the engine uses (Source: srcSpace, Stock: negStock). The shown menus are sorted for the user; the
// hidden parameters keep the old numbers, so saved projects and the Looks are unchanged. Sorting is natural (numbers by value:
// Vision3 50D, 200T, 250D, 500T).
static const int kSrcMenuOrder[23] = {5,12,1,2,13,22,8,9,0,20,10,11,21,16,15,19,7,6,4,18,14,3,17};
static const int kStockMenuCount = 67;
static const int kStockMenuOrder[67] = {0,1,2,3,4,5,6,33,34,31,32,29,30,53,54,18,62,28,22,25,66,52,26,27,44,49,24,21,50,65,23,20,51,57,38,58,39,36,35,60,37,59,63,13,43,17,10,48,11,46,42,7,8,9,47,40,41,61,19,12,14,45,15,16,55,56,64};
inline int menuToEngine(const int* order, int n, int menu) { return order[menu < 0 ? 0 : (menu >= n ? n - 1 : menu)]; }
inline int engineToMenu(const int* order, int n, int value) { for (int i = 0; i < n; ++i) if (order[i] == value) return i; return 0; }

// Does a user edit of this parameter turn the Look menu to Custom?
// 1.4.1: only a change of the Negative Stock leaves the Look (the menu turns to Custom). Every other control is a fine-tune of the
// chosen Look and keeps its name.
inline bool editMakesLookCustom(const char* name) { return name && !std::strcmp(name, "stockMenu"); }

} // namespace film

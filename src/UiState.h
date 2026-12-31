// CoGem Pro - which controls are active (not greyed out) and shown, from the values of the menus that decide it.
// Host independent: CoGemPro.cpp applies the result to the OpenFX parameters, the tests check it without a host.
#pragma once
#include <cstring>
#include "Params.h"
#include "ParamTable.h"
#include "ParamRead.h"       // grainUsesBleach
#include "PhysicalFilm.h"    // physicalOutKind, lookOutKind

namespace film {

struct UiInputs {
    int mode = MODE_FULL, engineMode = 1, printStock = 0, printSystem = 0;   // engine numbering = menu position for these
    int stockMenu = 0;                                                       // position in the sorted Stock menu
    bool grainAutoTime = true, dustEnable = false;
};
struct ParamUi { bool enabled = true, secret = false; };

inline ParamUi paramUi(const ParamDef& d, const UiInputs& in) {
    ParamUi u;
    auto is = [&](const char* n) { return !std::strcmp(d.name, n); };
    auto inGroup = [&](const char* g) { return d.group && !std::strcmp(d.group, g); };
    const int mode = in.mode;
    const bool hg = mode == MODE_HG_ONLY, camc = mode == MODE_CAMCORDER;
    const bool engineUsed = !hg && !camc;                 // these two have no film stock, lab or print stage
    const bool physical = in.engineMode == 1 && engineUsed;
    // physical: the negative controls act in Full / Negative, the print / scan controls in Full / Print
    const bool physNeg = physical && mode != MODE_PRINT_ONLY, physPrint = physical && mode != MODE_NEG_ONLY;
    // Print Contrast, Preflash and Print Bleach Bypass act on a print film only (not the scan / Linear / Cineon outputs)
    const bool printFilm = physicalOutKind(in.printStock) == PHYS_OUT_PRINT;

    // ---- top level, Negative
    // Halation & Grain Only works in Rec.709 (gamma 2.4), so Source is not used there; Print reads the Negative mode's output
    // (DaVinci Intermediate), so its Source is not shown
    if (is("srcMenu")) { u.enabled = !hg; u.secret = mode == MODE_PRINT_ONLY; }
    else if (is("engineMode") || is("stockMenu")) u.enabled = engineUsed;
    else if (is("gamutComp")) u.enabled = engineUsed && !physical;
    // ---- Camera, Display: Halation & Grain Only has no camera stage and writes the Source encoding
    else if (inGroup("grpCamera")) u.enabled = !hg;
    else if (inGroup("grpDisplay")) {
        u.enabled = !hg;
        if (engineUsed && mode != MODE_NEG_ONLY) {   // Cineon Film Log is written as code values (no Output encoding); Linear takes only the Output's primaries (no HDR Unroll)
            const int look = lookOutKind(in.printSystem);
            const bool cineon = physical ? physicalOutKind(in.printStock) == PHYS_OUT_CINEON : look == LOOK_OUT_CINEON;
            const bool linear = physical ? physicalOutKind(in.printStock) == PHYS_OUT_LINEAR : look == LOOK_OUT_LINEAR;
            u.enabled = !cineon && !(linear && is("hdrUnroll"));
        }
    }
    // ---- Physical Film Engine
    else if (is("physicalPrintContrast") || is("physicalPreflash") || is("physicalPrintBleach")) u.enabled = physPrint && printFilm;
    else if (is("physicalPrintStock") || is("physicalPrintExposure")) u.enabled = physPrint;
    else if (inGroup("grpPhysical")) u.enabled = physNeg;
    // ---- Lab: with the physical engine only the printer lights (at the print / scan) and Push/Pull (development) act;
    //      Halation & Grain Only scales the halation by Push/Pull
    else if (inGroup("grpLab")) {
        const bool light = is("pLightR") || is("pLightG") || is("pLightB") || is("printerInvert"), push = is("pushPull");
        u.enabled = engineUsed ? (!physical || (light && physPrint) || (push && physNeg)) : (push && hg);
    }
    // ---- Print: System picks the output; Style and the curve controls shape the Cinema / Telecine curve only
    else if (inGroup("grpPrint")) u.enabled = engineUsed && !physical && (is("printSystem") || lookOutKind(in.printSystem) == LOOK_OUT_CURVE);
    // ---- Camcorder: its own controls, and none of the film stages
    else if (inGroup("grpCamc") || inGroup("grpCamcJpeg")) u.enabled = camc;
    else {
        static const char* const kFilmStages[] = {"grpHalation", "grpHalColor", "grpAura", "grpBloom", "grpGrain", "grpGrainSpatial", "grpGrainTone",
            "grpGrainChan", "grpGrainGranule", "grpDust", "grpGrainDamage", "grpGrainAdv", "grpWeave", "grpAcutance"};
        for (const char* g : kFilmStages) if (inGroup(g)) u.enabled = !camc;
        if (is("grainModel")) u.enabled = physNeg;                                                       // the Look-based engine always has exposure grain
        if (is("dustLevel") || is("dustStrength") || is("dustDarkMix")) u.enabled = in.dustEnable && !camc;
        // Grain Style: the Bleach Bypass stock has its own menu, Halation & Grain Only one menu with both
        const bool bb = grainUsesBleach(mode, menuToEngine(kStockMenuOrder, kStockMenuCount, in.stockMenu));
        if (is("grainIso")) u.secret = bb || hg;
        if (is("grainBbStyle")) u.secret = !bb;
        if (is("grainHgStyle")) u.secret = !hg;
        if (is("grainTimeOffset")) u.secret = in.grainAutoTime;                                          // the manual offset only matters when the automatic one is off
    }
    return u;
}
// a change of one of these can change paramUi()
inline bool changesUi(const char* name) {
    static const char* const k[] = {"mode", "engineMode", "physicalPrintStock", "printSystem", "stockMenu", "grainAutoTime", "dustEnable"};
    for (const char* n : k) if (!std::strcmp(name, n)) return true;
    return false;
}

} // namespace film

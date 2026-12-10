// CoGem Pro - shared density-domain physical film model.
// Per-look parameters are derived from the existing Stock preset. They are
// artistic profile translations, not measured sensitometry unless calibrated.
// The GPU kernels (k_physical_neg, the physical branches of k_output) use the same equations and constants.
#pragma once
#include <cmath>
#include <algorithm>
#include "Params.h"

namespace film {

struct PhysicalPrintProfile {
    float dMin[3], dMax[3], mid[3], scale[3];
};
// 2383-style print density curve over log2 printer exposure (approximation). dMax is a projection-print density (about 4,
// like 2383's), so blacks are dense; scale sets the print gamma; mid is chosen per channel so the grey of the reference
// negative prints neutral (a timed print) at about the Look-based engine's grey (display code 0.46).
static const PhysicalPrintProfile kPhysical2383 = {
    {0.055f,0.060f,0.065f}, {4.05f,4.10f,4.15f}, {0.8404f,0.88f,0.92f}, {0.84f,0.86f,0.88f}
};

// Reference negative: the "Neutral" layer of physicalExposeNegative (slope 1, no cast, no fog): its density at the grey
// exposure and its slope there, in density per stop. The positive scan inverts the negative around them.
static const float kPhysRefD = 0.7575f;        // (0.035 + 1.48) / 2
static const float kPhysRefSlope = 0.261775f;  // (1.48 - 0.035) / (4 * 1.38)
static const float kPhysLog2of10 = 3.321928095f;
static const float kPhysPrintRef = 2.20f;      // printer exposure (stops) through a clear negative at zero lights

inline float physicalClamp(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline float physicalLogistic(float x) {
    x = physicalClamp(x, -18.0f, 18.0f);
    return 1.0f / (1.0f + std::exp(-x));
}
inline float physicalCharacteristic(float logExposure, float dMin, float dMax, float mid, float scale, float contrast) {
    const float x = (logExposure * contrast - mid) / std::max(0.25f, scale);
    return dMin + (dMax - dMin) * physicalLogistic(x);
}
inline float physicalSafeDensity(float d) { return physicalClamp(d, 0.0f, 3.5f); }
inline float physicalDensityToTransmission(float d) { return std::pow(10.0f, -physicalSafeDensity(d)); }
inline float physicalTransmissionToDensity(float t) { return -std::log10(std::max(t, 1.0e-6f)); }

// Printer light per channel, in stops of printer exposure (more light: a denser, darker print). The Lab printer lights keep
// the Look-based engine's direction: there they add (Invert Lights ? +1 : -1) * points / 7 stops to the image, so here the
// same amount is taken from the printer exposure.
inline void physicalLights(const Params& P, float l[3]) {
    const float sgn = P.printerInvert ? 1.0f : -1.0f;
    for (int c = 0; c < 3; ++c) l[c] = P.physicalPrintExposure - sgn * P.pLight[c] / 7.0f;
}

// Neutral positive scan: inverts the negative around the reference negative, so a neutral stock returns the scene (grey to
// 0.18, contrast 1 on the straight line) and each stock keeps its own curve, cast and toe / shoulder. Scene-referred linear.
inline float physicalScanLinear(float negD, float light) {
    return 0.18f * std::exp2(physicalClamp((negD - kPhysRefD) / kPhysRefSlope - light, -30.0f, 30.0f));
}
// its inverse without lights: a scan (the Negative mode's output) back to negative density (input of the Print mode)
inline float physicalScanDensity(float lin) {
    return physicalSafeDensity(kPhysRefD + kPhysRefSlope * std::log2(std::max(lin, 1.0e-9f) / 0.18f));
}

// StockT is the existing Stock preset. All 67 presets feed the same density-domain model; their legacy look controls become
// film-layer traits. rgb: scene-linear exposure in, negative transmission out.
template <class StockT>
inline void physicalExposeNegative(const Params& P, const StockT& s, float* rgb) {
    const float in[3] = {std::max(rgb[0], 1.0e-6f), std::max(rgb[1], 1.0e-6f), std::max(rgb[2], 1.0e-6f)};
    float stops[3] = {std::log2(in[0] / 0.18f) + P.physicalExposure,
                      std::log2(in[1] / 0.18f) + P.physicalExposure,
                      std::log2(in[2] / 0.18f) + P.physicalExposure};
    float coupled[3];
    const float xt = physicalClamp(s.crosstalk, 0.0f, 0.35f);
    const float sat = physicalClamp(s.sat, 0.0f, 1.8f);
    for (int c=0;c<3;++c) {
        const float avg = (stops[0]+stops[1]+stops[2]) / 3.0f;
        coupled[c] = stops[c]*(1.0f-xt) + avg*xt;
    }
    float density[3];
    for (int c=0;c<3;++c) {
        const float dMin = physicalClamp(0.035f + s.fog*0.65f + std::max(0.0f,-s.cast[c])*0.025f, 0.0f, 0.18f);
        const float dMax = physicalClamp(1.48f + (s.slope[c]-1.0f)*0.55f + (sat-1.0f)*0.08f + s.bleach*0.05f, 1.1f, 2.05f);
        const float mid = -s.cast[c]*0.55f;
        const float scale = physicalClamp(1.38f / std::max(0.65f,s.slope[c]), 0.85f, 1.9f);
        density[c] = physicalCharacteristic(coupled[c], dMin, dMax, mid, scale, P.physicalNegContrast);
    }
    // Dye-cloud coupling and the preset's chromatic layer matrix act in density space.
    float d[3];
    for (int c=0;c<3;++c) d[c] = s.mix[c*3]*density[0] + s.mix[c*3+1]*density[1] + s.mix[c*3+2]*density[2];
    if (s.mono) {
        const float mono = s.monoW[0]*d[0] + s.monoW[1]*d[1] + s.monoW[2]*d[2];
        d[0]=d[1]=d[2]=mono;
    } else {
        const float L = 0.2126f*d[0] + 0.7152f*d[1] + 0.0722f*d[2];
        for (int c=0;c<3;++c) d[c] = L + (d[c]-L)*sat;
    }
    for (int c=0;c<3;++c) rgb[c] = physicalDensityToTransmission(d[c]);
}

// Negative transmission -> Rec.709 display code values (what the Look-based print produces; writeDisplay() takes them).
// 2383: printer exposure through the negative -> print density -> projected light, white = the clear print base.
// Neutral positive scan: the scan above, shown with the display's 2.4 gamma.
inline void physicalPrintNegative(const Params& P, float* rgb) {
    float lights[3]; physicalLights(P, lights);
    const float peGrey = kPhysPrintRef - kPhysRefD * kPhysLog2of10;     // Print Contrast pivots at the grey exposure
    for (int c=0;c<3;++c) {
        const float negD = physicalTransmissionToDensity(rgb[c]);
        float lin;
        if (P.physicalPrintStock == 1) {
            lin = physicalScanLinear(negD, lights[c]);
        } else {
            const float pe = kPhysPrintRef - negD*kPhysLog2of10 + lights[c];
            const float pc = (pe - peGrey) * P.physicalPrintContrast + peGrey;
            const float pd = physicalCharacteristic(pc, kPhysical2383.dMin[c], kPhysical2383.dMax[c],
                                                    kPhysical2383.mid[c], kPhysical2383.scale[c], 1.0f);
            lin = std::pow(10.0f, -(physicalSafeDensity(pd) - kPhysical2383.dMin[c]));
        }
        rgb[c] = std::pow(std::max(lin, 0.0f), 1.0f / 2.4f);
    }
}
} // namespace film

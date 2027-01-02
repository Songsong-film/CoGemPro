// CoGem Pro - GPU frame renderer (host side). Mirrors renderFrame() in FilmEngine.h stage by stage,
// launching the kernels in gpu/film_kernels.cl on any film::gpu::Device.
#pragma once
#include <memory>
#include <mutex>
#include <string>
#include <cstdio>
#include <cstdlib>
#include <vector>
#include <algorithm>
#include "FilmEngine.h"
#include "GpuDevice.h"
#include "gpu/film_idx.h"

namespace film { namespace gpu {

static_assert(PI_HAL_F - PI_HAL_W == 3 * kHalLayers && kHalLayers == 4, "gpu/film_idx.h: halation layers");
static_assert(PHY_NEG_N == kMeasNegN && PHY_PRINT_N == kMeasPrintN && GRD_TAB_N == kGrainTabN, "gpu/film_idx.h table lengths must match FilmProfiles.h");

// ------------------------------------------------------------------ parameter block (see gpu/film_idx.h)
inline void buildBlock(const Params& P, int W, int H, std::vector<float>& B) {
    B.assign(PI_COUNT, 0.0f);
    const ColorMats& CM = mats();
    B[PI_MODE] = (float)P.mode; B[PI_SRC] = (float)P.srcSpace; B[PI_DISPLAY] = (float)P.display;
    B[PI_W] = (float)W; B[PI_H] = (float)H;
    B[PI_PHY_PRINT_STOCK] = (float)P.physicalPrintStock;
    B[PI_PHY_PRINT_EXPOSURE] = P.physicalPrintExposure;   // (Print Contrast is set below from the print setup: the Look-based print films ignore the slider)
    B[PI_ENGINE_MODE] = usesPhysicalFilm(P) ? 1.0f : 0.0f;          // not in Halation & Grain Only / Camcorder
    B[PI_SRC_ROW] = (float)(4 * W); B[PI_DST_ROW] = (float)(4 * W);   // packed rows unless the caller says otherwise
    const float scale = (float)W / 1920.0f;
    const Stock& stockRef = kStocks[clampi(P.negStock, 0, kNumStocks - 1)];
    const float stockGrainMul = P.mode == MODE_HG_ONLY ? 1.0f : stockRef.grainMul;
    const float stockHalMul = P.mode == MODE_HG_ONLY ? 1.0f : stockRef.halMul;

    float sr = 0, sg = 0, sb = 0;                                    // camera + film breath gains
    if (P.mode != MODE_HG_ONLY) {
        sr = P.camExposure + P.camTemp * 0.00035f;
        sb = P.camExposure - P.camTemp * 0.00035f;
        sg = P.camExposure - P.camTint * 0.004f;
    }
    { float bs[3]; breathStops(P, bs); sr += bs[0]; sg += bs[1]; sb += bs[2]; }
    {                                                                // camcorder
        const CamcCfg cc = makeCamc(P, W, H);
        B[PI_CAMC_W] = (float)cc.w; B[PI_CAMC_H] = (float)cc.h; B[PI_CAMC_KP] = cc.kp; B[PI_CAMC_SLOPE] = cc.slope; B[PI_CAMC_PED] = cc.ped;
        B[PI_CAMC_SAT] = cc.sat; B[PI_CAMC_HC] = cc.hc; B[PI_CAMC_HS] = cc.hs; B[PI_CAMC_CASTB] = cc.castB; B[PI_CAMC_CASTR] = cc.castR;
        B[PI_CAMC_NAT] = cc.nat; B[PI_CAMC_GATE] = cc.gate; B[PI_CAMC_SMEAR] = cc.smear; B[PI_CAMC_NA] = cc.na; B[PI_CAMC_CNA] = cc.cna;
        B[PI_CAMC_TNA] = cc.tna; B[PI_CAMC_DETAIL] = cc.detail; B[PI_CAMC_CORE] = cc.core; B[PI_CAMC_LIM] = cc.lim;
        B[PI_CAMC_DELAY] = cc.delay; B[PI_CAMC_DROP] = (float)cc.drop; B[PI_CAMC_RING] = cc.ring; B[PI_CAMC_SCAN] = cc.scan; B[PI_CAMC_FLIP] = P.bottomUp ? 1.0f : 0.0f;
    }
    B[PI_GAIN_R] = std::exp2(sr); B[PI_GAIN_G] = std::exp2(sg); B[PI_GAIN_B] = std::exp2(sb);

    const M3& tw = CM.toWork[clampi(P.srcSpace, 0, SRC_COUNT - 1)];
    for (int i = 0; i < 9; ++i) B[PI_TOWORK + i] = (float)tw.a[i];
    { LogC4K k; B[PI_L4_A] = (float)k.a; B[PI_L4_B] = (float)k.b; B[PI_L4_C] = (float)k.c; B[PI_L4_S] = (float)k.s; B[PI_L4_T] = (float)k.t; }

    if (P.weaveStyle > 0 && P.weaveStrength > 0.0f) {                // gate weave
        static const float wamp[5] = {0.0f, 0.9f, 1.8f, 3.5f, 0.35f};
        float A0 = wamp[P.weaveStyle] * P.weaveStrength * scale;
        float ox = A0 * (0.7f * vnoise(P.time * 0.9, 3.1) + 0.3f * vnoise(P.time * 2.3, 5.7));
        float oy = 0.6f * A0 * (0.7f * vnoise(P.time * 0.9, 7.7) + 0.3f * vnoise(P.time * 2.3, 9.3));
        float rot = 0.02f * 0.0174533f * P.weaveStrength * weaveRotMul(P.weaveStyle) * vnoise(P.time * 0.7, 13.0);
        float zoom = 1.0f + std::max(2.6f * A0 / (float)W, 2.6f * 0.6f * A0 / (float)H) + std::fabs(rot);
        B[PI_WEAVE_OX] = ox; B[PI_WEAVE_OY] = oy; B[PI_WEAVE_CR] = std::cos(rot); B[PI_WEAVE_SR] = std::sin(rot); B[PI_WEAVE_ZOOM] = zoom;
    }

    B[PI_ACUT_FD] = P.fineDetail; B[PI_ACUT_CD] = P.coarseDetail;    // acutance
    B[PI_ACUT_LIMF] = lerpf(0.12f, 4.0f, P.fineEdge); B[PI_ACUT_LIMC] = lerpf(0.12f, 4.0f, P.coarseEdge);

    {                                                                // halation + aura
        const Gauge& gg = kGauge[clampi(P.halGauge, 0, kNumGauges - 1)];
        const float pushHal = 1.0f + 0.25f * P.pushPull;
        const float lo = 1.5f - 4.0f * (1.0f - P.halSharp);
        const float sat = clampf(P.halSat, 0.0f, 2.0f);
        const float bal[3] = {P.halR, P.halG, P.halB};
        const float at[3] = {1.0f, 0.10f + 0.5f * P.auraGreen, 0.03f};
        B[PI_HAL_LO] = lo; B[PI_HAL_HI] = lo + 3.0f;
        float halRadMul, halStrMul; halationMods(P, halRadMul, halStrMul);
        B[PI_HAL_K] = kHalK * P.halStrength * gg.halStrength * pushHal * stockHalMul * halStrMul;
        for (int j = 0; j < kHalLayers; ++j) {
            const float s = kHalLayerMult[j] * (gg.halRadiusFrac * W * P.halRadius * halRadMul);
            B[PI_HAL_F + j] = (float)blurDownFactor(s, s, W, H);
            for (int c = 0; c < 3; ++c) B[PI_HAL_W + 3 * j + c] = B[PI_HAL_K] * lerpf(kHalLayerW[j][0], kHalLayerW[j][c], sat) * bal[c];
        }
        B[PI_AURA_K] = 0.10f * P.auraStrength * pushHal * stockHalMul;      // like the CPU engine: Remjet does not change the aura
        for (int c = 0; c < 3; ++c) {
            B[PI_AURA_T0 + c] = lerpf(1.0f, at[c], sat) * bal[c];
        }
    }

    {                                                                // bloom
        const BloomGauge& bg = kBloom[clampi(P.bloomGauge, 0, kNumGauges - 1)];
        B[PI_BLOOM_K] = 0.06f * P.bloomStrength * bg.strength;
        B[PI_BLOOM_T0] = 1.0f; B[PI_BLOOM_T1] = 1.0f; B[PI_BLOOM_T2] = 1.0f;
    }

    {                                                                // negative
        B[PI_NEG_NZ] = 1.0f - P.neutralize;
        B[PI_NEG_FOG] = stockRef.fog * (1.0f - P.defog);
        B[PI_NEG_GAMUT] = P.gamutComp;
        for (int c = 0; c < 3; ++c) { B[PI_STK_CAST + c] = stockRef.cast[c]; B[PI_STK_SLOPE + c] = stockRef.slope[c]; B[PI_STK_MONOW + c] = stockRef.monoW[c]; }
        B[PI_STK_SAT] = stockRef.sat; B[PI_STK_SATCOMP] = stockRef.satComp; B[PI_STK_XT] = stockRef.crosstalk; B[PI_STK_BLEACH] = stockRef.bleach; B[PI_STK_MONO] = stockRef.mono ? 1.0f : 0.0f;
        for (int i = 0; i < 9; ++i) B[PI_STK_MIX + i] = stockRef.mix[i];
    }
    PhysNeg neg = physicalNegSetup(P, stockRef); physicalNegSetupGrey(neg);   // physical negative (also the density grain's)
    {                                                                // physical density engine (the CPU's physicalNegSetup)
        const PhysNeg& n = neg;
        for (int c = 0; c < 3; ++c) { B[PI_PHY_NDMIN + c] = n.dMin[c]; B[PI_PHY_NDMAX + c] = n.dMax[c]; B[PI_PHY_NMID + c] = n.mid[c]; B[PI_PHY_NSCALE + c] = n.scale[c]; }
        B[PI_PHY_EXPOSURE] = n.exposure; B[PI_PHY_NEG_CONTRAST] = n.contrast;       // with push / pull
        B[PI_PHY_NXT] = n.xt; B[PI_PHY_NSAT] = n.sat; B[PI_PHY_II] = n.ii; B[PI_PHY_NBLEACH] = n.bleach;
        B[PI_PHY_NBREF] = n.bleachRef;
        for (int c = 0; c < 3; ++c) B[PI_PHY_NTOE + c] = n.toe[c];
        B[PI_PHY_MEAS] = n.meas ? 1.0f : 0.0f; B[PI_PHY_FOG] = n.fog; B[PI_PHY_NX0] = kMeasNegX0; B[PI_PHY_NDX] = kMeasNegDX;
        for (int k = 0; k < 18; ++k) B[PI_PHY_RPOLY + k] = n.rootPoly[k];
        for (int k = 0; k < 9; ++k) B[PI_PHY_NMIX + k] = n.mix[k];
        if (n.meas) for (int c = 0; c < 3; ++c) std::memcpy(&B[PI_PHY_NCURVE + c * 4 * kNegCells], n.cells(c), sizeof(n.pcell[c]));
        // print: correction, timing, lights, preflash, silver (Look-based engine: its print-film output on the reference negative)
        const PhysPrint pp = usesPhysicalFilm(P) ? physicalPrintSetup(P, stockRef) : lookPrintSetup(P);
        B[PI_OUT_KIND] = (float)pp.kind; B[PI_LOOK_OUT] = (float)lookOutKind(P.printSystem);
        for (int c = 0; c < 3; ++c) B[PI_CIN_GREY + c] = pp.cinGrey[c];
        for (int c = 0; c < 3; ++c) {
            B[PI_PHY_PLIGHT_R + c] = pp.lights[c]; B[PI_PHY_FLASH + c] = pp.flash[c]; B[PI_PHY_PDMIN + c] = pp.dMin[c];
            B[PI_PHY_PEGREY + c] = pp.peGrey[c]; B[PI_PHY_SREF + c] = pp.sref[c]; B[PI_PHY_SSLOPE + c] = pp.sslope[c];
        }
        B[PI_PHY_PRINT_CONTRAST] = pp.contrast;
        B[PI_PHY_PBLEACH] = pp.bleach; B[PI_PHY_REV] = pp.reversal ? 1.0f : 0.0f; B[PI_PHY_PMONO] = pp.mono ? 1.0f : 0.0f;
        for (int k = 0; k < 9; ++k) { B[PI_PHY_TMAT + k] = pp.T[k]; B[PI_PHY_Q + k] = pp.Q[k]; B[PI_PHY_M + k] = pp.M[k]; }
        B[PI_PHY_PX0] = kMeasPrintX0; B[PI_PHY_PDX] = kMeasPrintDX;
        for (int c = 0; c < 3; ++c) std::memcpy(&B[PI_PHY_PCURVE + c * 4 * kPrintCells], pp.prCell[c], sizeof(pp.prCell[c]));
    }

    {                                                                // grain
        const Gauge& gg = kGauge[clampi(P.grainGauge, 0, kNumGauges - 1)];
        const float sat = effectiveGrainSat(P);
        B[PI_GR_AMP] = gg.grainAmp * grainIsoAmp(P) * P.grainStrength * stockGrainMul;
        B[PI_GR_SAT] = sat;
        B[PI_GR_NORM] = 1.0f / std::sqrt((1.0f - sat) * (1.0f - sat) + sat * sat);
        B[PI_GR_GB] = P.granuleBright; B[PI_GR_GD] = P.granuleDark; B[PI_GR_ROUGH] = P.grainRough; B[PI_GR_TONESTYLE] = (float)P.grainToneStyle;
        for (int c = 0; c < 3; ++c) B[PI_GR_CH0 + c] = P.chan[c];
        B[PI_GR_TONE0] = P.gSh; B[PI_GR_TONE1] = P.gMid; B[PI_GR_TONE2] = P.gHi;
        B[PI_GR_STREAK] = P.grainStreaks * 0.25f;
        B[PI_GR_HASSTREAK] = P.grainStreaks > 0.0f ? 1.0f : 0.0f;
        B[PI_GR_SILVER] = grainSilverGain(P); B[PI_GR_SFINE] = grainSilverFine(P);
        { GrainLut gl; B[PI_GL_X0] = gl.x0; B[PI_GL_DX] = gl.dx; B[PI_GL_SMAX] = grainLutSmax(P, B[PI_GR_AMP] * (1.0f + B[PI_GR_SILVER])); }
        {                                                            // Grain Model = Density (FilmEngine.h makeDensityGrain)
            const DensityGrain dg = makeDensityGrain(P, neg, stockRef, stockGrainMul);
            for (int c = 0; c < 3; ++c) { B[PI_GRD_F + c] = dg.F[c]; B[PI_GRD_FM + c] = dg.Fm[c]; B[PI_GRD_VGREY + c] = dg.vGrey[c]; B[PI_GRD_DMIN + c] = dg.dMin[c]; B[PI_GRD_SLOPE + c] = dg.slope[c]; }
            B[PI_GRD_CHART] = dg.chart ? 1.0f : 0.0f; B[PI_GRD_AMP] = dg.baseAmp; B[PI_GRD_HI] = dg.hi; B[PI_GRD_AP0] = dg.ap0; B[PI_GRD_AP1] = dg.ap1;
            B[PI_GRD_TABK] = 1.0f / kGrainTabD;
            if (dg.chart) std::memcpy(&B[PI_GRD_TAB], dg.chart->sigma, sizeof(dg.chart->sigma));
            B[PI_GRD_GREY1] = dg.greyD1; B[PI_GRD_DYE] = dg.dye ? 1.0f : 0.0f; B[PI_GRD_MONO] = dg.mono ? 1.0f : 0.0f;
        }
    }

    {                                                                // lab
        for (int i = 0; i < 3; ++i) B[PI_LAB_L0 + i] = (P.printerInvert ? 1.0f : -1.0f) * P.pLight[i] / 7.0f;
        B[PI_LAB_PUSH] = P.pushPull; B[PI_LAB_CONTRAST] = P.labContrast;
        B[PI_LAB_SPLIT_I] = P.splitIntensity; B[PI_LAB_SPLIT_PIVOT] = P.splitPivot; B[PI_LAB_SPLIT_DEAD] = P.splitDead;
        B[PI_LAB_SPLIT_SH] = P.splitSh; B[PI_LAB_SPLIT_HI] = P.splitHi;
        const float hueR = P.splitHue * 0.0174533f;
        const float d0 = 0.5f + 0.5f * std::cos(hueR), d1 = 0.5f + 0.5f * std::cos(hueR - 2.0944f), d2 = 0.5f + 0.5f * std::cos(hueR + 2.0944f);
        const float dm = (d0 + d1 + d2) / 3.0f;
        B[PI_LAB_DV0] = d0 - dm; B[PI_LAB_DV1] = d1 - dm; B[PI_LAB_DV2] = d2 - dm;
        B[PI_LAB_RICH] = P.richness; B[PI_LAB_VIB] = P.vibrance; B[PI_LAB_DENS] = P.colorDensity;
    }

    {                                                                // print + display
        const PrintCfg pc = makePrint(P);
        B[PI_PR_TONE] = pc.tone; B[PI_PR_BLACK] = pc.black; B[PI_PR_TELE] = pc.tele ? 1.0f : 0.0f; B[PI_PR_ROLLOFF] = pc.rolloff;
        B[PI_PR_TILT] = (1.0f - pc.color) * (1.0f - pc.neutral);
        B[PI_PR_SAT] = 0.88f + 0.12f * pc.color - 0.06f * pc.printLike;
        const M3& td = CM.workToDisp[clampi(P.display, 0, DISP_COUNT - 1)];
        for (int i = 0; i < 9; ++i) B[PI_TODISP + i] = (float)td.a[i];
        B[PI_HDR] = P.hdrUnroll;
    }
}

// film damage (dust, hair, scratches) as discs: x, y, radius, +opacity for bright / -opacity for dark (same generator as the CPU engine)
inline std::vector<float> makeDust(const Params& P, int W, int H) {
    std::vector<DustParticle> list;
    damageParticles(P, W, H, (float)W / 1920.0f, list);
    std::vector<float> parts;
    parts.reserve(list.size() * 4);
    for (size_t i = 0; i < list.size(); ++i) {
        parts.push_back((float)list[i].x0); parts.push_back((float)list[i].y0);
        parts.push_back(list[i].rad); parts.push_back(list[i].bright ? list[i].str : -list[i].str);   // sign = bright / dark, size = opacity
    }
    return parts;
}

// ------------------------------------------------------------------ renderer
class Renderer {
public:
    explicit Renderer(Device& d) : dev_(d) {}
    ~Renderer() {
        for (size_t i = 0; i < free_.size(); ++i) dev_.release(free_[i]);
        for (size_t i = 0; i < fir_.size(); ++i) dev_.release(fir_[i].b);
    }

    // returns false if anything failed (caller falls back to the CPU engine)
    // CPU buffers in, CPU buffers out: upload, run on the device, download
    bool render(const Params& P, const float* src, float* dst, int W, int H) {
        const size_t N = (size_t)W * H;
        if (N == 0 || N > 0x7fffffffu) return false;
        Lease mSrc(this, N * 16), mDst(this, N * 16);
        if (fail_ || !mSrc.b.h || !mDst.b.h) { fail_ = false; return false; }
        if (!dev_.write(mSrc.b, src, N * 16)) return false;
        if (!renderCore(P, mSrc.b, 4 * W, mDst.b, 4 * W, W, H)) return false;
        return dev_.read(mDst.b, dst, N * 16);
    }

    // buffers that already live on the device (the host application's GPU frames): no upload / download
    bool renderExternal(const Params& P, const Buf& src, int srcRowFloats, const Buf& dst, int dstRowFloats, int W, int H) {
        if (!renderCore(P, src, srcRowFloats, dst, dstRowFloats, W, H)) return false;
        return dev_.sync();
    }

    bool renderCore(const Params& P, const Buf& srcBuf, int srcRow, const Buf& dstBuf, int dstRow, int W, int H) {
        fail_ = false;
        trimPool();
        const size_t N = (size_t)W * H;
        if (N == 0 || N > 0x7fffffffu) return false;
        const float scale = (float)W / 1920.0f;
        const Stock& stockRef = kStocks[clampi(P.negStock, 0, kNumStocks - 1)];
        std::vector<float> pb; buildBlock(P, W, H, pb);
        pb[PI_SRC_ROW] = (float)srcRow; pb[PI_DST_ROW] = (float)dstRow;
        const size_t pbBytes = pb.size() * sizeof(float), plane = N * sizeof(float);

        Lease mP(this, pbBytes);
        Lease R(this, plane), G(this, plane), B(this, plane), A(this, plane);
        if (fail_) return false;
        if (!dev_.write(mP.b, pb.data(), pbBytes)) return false;

        K("k_decode", N, {srcBuf, R.b, G.b, B.b, A.b, mP.b});

        if (P.mode == MODE_CAMCORDER) {                              // same steps as renderCamcorder() on the CPU
            const CamcCfg cc = makeCamc(P, W, H);
            const int w = cc.w, h = cc.h;                            // everything up to k_camc_out runs on the format's raster
            const size_t n = (size_t)w * h, rp = n * sizeof(float);
            const uint32_t base = P.instanceSeed;
            const uint32_t fseed = hash32((uint32_t)(int64_t)std::floor(P.time) ^ base);
            Lease rY(this, rp), rB(this, rp), rR(this, rp), t(this, rp), sm(this, (size_t)w * sizeof(float));
            if (fail_) return false;
            K("k_camc_down", n, {R.b, G.b, B.b, rY.b, rB.b, rR.b, mP.b});
            if (cc.smear > 0.0f) K("k_camc_smear", (size_t)w, {rY.b, rB.b, rR.b, sm.b, mP.b});
            K("k_camc_video", n, {rY.b, rB.b, rR.b, sm.b, mP.b});
            if (cc.na > 0.0f || cc.cna > 0.0f) {
                Lease nY(this, rp), nCb(this, rp), nCr(this, rp);
                noise(nY, base ^ 0x7101u, fseed ^ 0x71u, 1.0f, cc.noiseX, cc.noiseY, w, h);
                noise(nCb, base ^ 0x7202u, fseed ^ 0x72u, 1.0f, cc.streakX, 0.8f, w, h);
                noise(nCr, base ^ 0x7303u, fseed ^ 0x73u, 1.0f, cc.streakX, 0.8f, w, h);
                K("k_camc_noise", n, {rY.b, rB.b, rR.b, nY.b, nCb.b, nCr.b, mP.b});
            }
            auto blurR = [&](const Buf& src, const Buf& out, float sx, float sy) {
                int rx, ry; float fx, fy; camcRadii(sx, sy, w, h, rx, fx, ry, fy);
                blurCoreR(src, out, t.b, rx, fx, ry, fy, w, h);
            };
            blurR(rY.b, rY.b, cc.softX, cc.softY);
            if (cc.detail > 0.0f) {
                Lease Bd(this, rp);
                blurR(rY.b, Bd.b, cc.detX, cc.detY);
                K("k_camc_detail", n, {rY.b, Bd.b, mP.b});
            }
            blurR(rB.b, rB.b, cc.cx, cc.cy);
            blurR(rR.b, rR.b, cc.cx, cc.cy);
            if (cc.line) {
                const std::vector<float> L = camcLines(P, cc);
                Lease mL(this, L.size() * sizeof(float)), nT(this, rp), Y2(this, rp), Cb2(this, rp), Cr2(this, rp);
                if (fail_ || !dev_.write(mL.b, L.data(), L.size() * sizeof(float))) return false;
                noise(nT, base ^ 0x7404u, fseed ^ 0x74u, 1.0f, 3.0f * cc.s, 0.0f, w, h);
                K("k_camc_tape", n, {rY.b, rB.b, rR.b, nT.b, mL.b, Y2.b, Cb2.b, Cr2.b, (unsigned)(fseed ^ 0x75u), mP.b});
                std::swap(rY.b, Y2.b); std::swap(rB.b, Cb2.b); std::swap(rR.b, Cr2.b);
            }
            const std::vector<float> M = camcBlocks(P, cc);
            if (cc.qs > 0.0f || !M.empty()) {
                const std::vector<float>& tb = camcTables();
                Lease mT(this, tb.size() * sizeof(float));
                if (fail_ || !dev_.write(mT.b, tb.data(), tb.size() * sizeof(float))) return false;
                if (cc.qs > 0.0f) {                                  // one work-item per block
                    const size_t b8 = (size_t)((w + 7) / 8) * ((h + 7) / 8), b16 = (size_t)((w + 15) / 16) * ((h + 15) / 16);
                    K("k_camc_dct", b8, {rY.b, mT.b, w, h, 8, 0, (int)CAMC_TQY, cc.qs, cc.act});
                    K("k_camc_dct", b16, {rB.b, mT.b, w, h, 16, (int)CAMC_T16, (int)CAMC_TQC, cc.qsC, cc.act});
                    K("k_camc_dct", b16, {rR.b, mT.b, w, h, 16, (int)CAMC_T16, (int)CAMC_TQC, cc.qsC, cc.act});
                }
                if (!M.empty()) {
                    Lease mM(this, M.size() * sizeof(float)), Y2(this, rp), Cb2(this, rp), Cr2(this, rp);
                    if (fail_ || !dev_.write(mM.b, M.data(), M.size() * sizeof(float))) return false;
                    K("k_camc_broken", n, {rY.b, rB.b, rR.b, mM.b, mT.b, Y2.b, Cb2.b, Cr2.b, mP.b});
                    std::swap(rY.b, Y2.b); std::swap(rB.b, Cb2.b); std::swap(rR.b, Cr2.b);
                }
            }
            K("k_camc_out", N, {rY.b, rB.b, rR.b, A.b, dstBuf, mP.b});
            return !fail_;
        }

        if (P.mode != MODE_PRINT_ONLY) {
            if (P.weaveStyle > 0 && P.weaveStrength > 0.0f) {
                Lease D0(this, plane), D1(this, plane), D2(this, plane);
                K("k_weave", N, {R.b, G.b, B.b, D0.b, D1.b, D2.b, mP.b});
                std::swap(R.b, D0.b); std::swap(G.b, D1.b); std::swap(B.b, D2.b);
            }

            if (P.fineDetail != 0.0f || P.coarseDetail != 0.0f) {
                Lease Lg(this, plane), Bf(this, plane), Bc(this, plane);
                K("k_logluma", N, {R.b, G.b, B.b, Lg.b});
                if (P.fineDetail != 0.0f) {
                    int rx, ry; float fx, fy;
                    fineDetailRadius(P.fineSize, W, W, rx, fx); fineDetailRadius(P.fineSize, W, H, ry, fy);
                    Lease t(this, plane);
                    blurCoreR(Lg.b, Bf.b, t.b, rx, fx, ry, fy, W, H);
                }
                if (P.coarseDetail != 0.0f) blurFrom(Lg.b, Bc.b, 8.0f * P.coarseSize * scale, 8.0f * P.coarseSize * scale, W, H, true);
                K("k_acut_apply", N, {R.b, G.b, B.b, Lg.b, Bf.b, Bc.b, mP.b});
            }

            if (P.halEnable && (P.halStrength > 0.0f || P.auraStrength > 0.0f)) {
                const Gauge& gg = kGauge[clampi(P.halGauge, 0, kNumGauges - 1)];
                Lease H0(this, plane);
                const float halLo = 1.5f - 4.0f * (1.0f - P.halSharp);
                K("k_halbase_src", N, {R.b, G.b, B.b, H0.b, halLo});
                if (P.halStrength > 0.0f) {
                    float halRadMul, halStrMul; halationMods(P, halRadMul, halStrMul);
                    const float Rr = gg.halRadiusFrac * W * P.halRadius * halRadMul;
                    Lease l0(this, 0), l1(this, 0), l2(this, 0), l3(this, 0);      // (weights and resolutions: buildBlock)
                    Lease* layer[kHalLayers] = {&l0, &l1, &l2, &l3};
                    for (int j = 0; j < kHalLayers; ++j) blurReduced(H0.b, *layer[j], kHalLayerMult[j] * Rr, kHalLayerMult[j] * Rr, W, H);
                    K("k_hal_apply", N, {R.b, G.b, B.b, H0.b, l0.b, l1.b, l2.b, l3.b, mP.b});
                }
                if (P.auraStrength > 0.0f) {
                    const float Ra = 0.045f * W * P.auraSize;
                    Lease layer(this, plane);
                    blurFrom(H0.b, layer.b, Ra, Ra, W, H, true);                  // the same source as the halation, taken before it
                    K("k_aura_apply", N, {R.b, G.b, B.b, layer.b, mP.b, (int)PI_AURA_K});
                }
            }

            if (P.bloomEnable && P.bloomStrength > 0.0f) {
                const BloomGauge& bg = kBloom[clampi(P.bloomGauge, 0, kNumGauges - 1)];
                Lease H0(this, plane), add(this, plane), layer(this, plane);
                K("k_hal_src", N, {R.b, G.b, B.b, H0.b, kBloomLo, kBloomHi});
                const float Rb = bg.radiusFrac * W * P.bloomRadius;
                blurFrom(H0.b, add.b, Rb, Rb, W, H, true);
                blurFrom(H0.b, layer.b, 2.2f * Rb, 2.2f * Rb, W, H, true);
                K("k_mix", N, {add.b, layer.b, 0.6f, 0.4f, 1.0f});
                K("k_aura_apply", N, {R.b, G.b, B.b, add.b, mP.b, (int)PI_BLOOM_K});
            }

            if (P.mode != MODE_HG_ONLY) {
                if (!usesPhysicalFilm(P)) K("k_negcolor", N, {R.b, G.b, B.b, mP.b});   // physical: after grain and dust (as on the CPU)
            }

            // grain: Exposure model here (on the exposure, before dust and the negative); Density model (physical engine) on the
            // developed negative below. The noise fields are the same.
            const bool grainOn = P.grainEnable && P.grainStrength > 0.0f, densGrain = usesDensityGrain(P);
            auto grainStage = [&](bool density) {
                const Gauge& gg = kGauge[clampi(P.grainGauge, 0, kNumGauges - 1)];
                const int64_t frameI = (int64_t)std::floor(P.time);
                const float sig = 0.5f * gg.grainSize * grainIsoSize(P) * scale;                    // blur sigma at the default Softness
                const uint32_t base = P.grainAutoTime ? P.instanceSeed : (uint32_t)(P.grainTimeOffset * 7919.0f);
                const uint32_t fseed = hash32((uint32_t)(frameI + (P.grainAutoTime ? 0 : (int64_t)P.grainTimeOffset)) ^ base);
                const float desq = std::max(P.grainDesq, 1.0f);
                const float sat = effectiveGrainSat(P);
                const float gm = grainSizeMul(P) * grainSoftMul(P);
                const float rrx = grainRadiusReal(sig, gm), rry = grainRadiusReal(sig * desq, gm), shp = grainShape(P);
                Lease nL(this, plane), nF(this, plane), nR(this, 0), nG(this, 0), nB(this, 0), sL(this, 0), sC(this, 0);
                // luma grain: coarse + fine field (texture follows the negative density, FilmEngine.h grainFineShare)
                noiseRad(nL, base ^ 0x1111u, fseed ^ 0xA1u, 1.0f, grainRadiusReal(sig * kGrainCoarse, gm), grainRadiusReal(sig * desq * kGrainCoarse, gm), shp, W, H);
                noiseRad(nF, base ^ 0x7777u, fseed ^ 0xA7u, 1.0f, grainRadiusReal(sig * kGrainFine, gm), grainRadiusReal(sig * desq * kGrainFine, gm), shp, W, H);
                if (sat > 0.001f) {
                    nR.reset(plane); nG.reset(plane); nB.reset(plane);
                    noiseRad(nR, base ^ 0x2222u, fseed ^ 0xB2u, 1.0f, rrx, rry, shp, W, H);
                    noiseRad(nG, base ^ 0x3333u, fseed ^ 0xC3u, 1.0f, rrx, rry, shp, W, H);
                    noiseRad(nB, base ^ 0x4444u, fseed ^ 0xD4u, 1.0f, rrx, rry, shp, W, H);
                }
                if (P.grainStreaks > 0.0f) {
                    sL.reset(plane); sC.reset(plane);
                    noise(sL, base ^ 0x5555u, fseed ^ 0xE5u, 1.0f, 18.0f * scale, 18.0f * scale, W, H);
                    noise(sC, base ^ 0x6666u, fseed ^ 0xF6u, 1.0f, 24.0f * scale, 24.0f * scale, W, H);
                }
                // unused optional planes are bound to a real buffer (never read: flags in the parameter block)
                const Buf& bR = nR.b.h ? nR.b : nL.b; const Buf& bG = nG.b.h ? nG.b : nL.b; const Buf& bB = nB.b.h ? nB.b : nL.b;
                const Buf& bSL = sL.b.h ? sL.b : nL.b; const Buf& bSC = sC.b.h ? sC.b : nL.b;
                if (density) { K("k_grain_density", N, {R.b, G.b, B.b, nL.b, nF.b, bR, bG, bB, bSL, bSC, mP.b}); return; }
                // exposure-preserving shift table (same as the CPU engine), uploaded with its position in the parameter block
                const float lutAmp = kGauge[clampi(P.grainGauge, 0, kNumGauges - 1)].grainAmp * grainIsoAmp(P) * P.grainStrength *
                                     (P.mode == MODE_HG_ONLY ? 1.0f : stockRef.grainMul) *
                                     (1.0f + grainSilverGain(P));                  // the table covers the Bleach Bypass silver gain
                const std::shared_ptr<const GrainLut> gl = grainLutCached(P, lutAmp, P.grainStreaks * 0.25f);   // built only on a change
                Lease lut(this, gl->mu.size() * sizeof(float));
                if (!fail_ && !dev_.write(lut.b, gl->mu.data(), gl->mu.size() * sizeof(float))) fail_ = true;
                K("k_grain_apply", N, {R.b, G.b, B.b, nL.b, nF.b, bR, bG, bB, bSL, bSC, lut.b, mP.b});
            };
            if (grainOn && !densGrain) grainStage(false);

            if (P.dustStyle > 0 || P.hairStyle > 0 || P.scratchStyle > 0) {
                std::vector<float> parts = makeDust(P, W, H);
                if (!parts.empty()) {
                    Lease mp(this, parts.size() * sizeof(float));
                    if (!fail_ && !dev_.write(mp.b, parts.data(), parts.size() * sizeof(float))) fail_ = true;
                    K("k_dust", parts.size() / 4, {R.b, G.b, B.b, mp.b, mP.b});
                }
            }

            if (usesPhysicalFilm(P)) {                         // develop the negative: the planes hold density from here
                const PhysNeg pn = physicalNegSetup(P, stockRef);
                const PhysMtf mt = physicalMtfSetup(P, pn, W, H);
                K("k_phys_expose", N, {R.b, G.b, B.b, mP.b});
                if (mt.on) {                                   // film MTF: scatter on the layer exposures (as the CPU)
                    Lease t1(this, N * sizeof(float)), tmp(this, N * sizeof(float));
                    Buf L[3] = {R.b, G.b, B.b};
                    for (int k = 0; k < 3; ++k) {
                        const MtfBox& b1 = mt.s1[k]; const MtfBox& b2 = mt.s2[k];
                        blurCoreR(L[k], t1.b, tmp.b, b1.rx, b1.fx, b1.ry, b1.fy, W, H);
                        blurCoreR(L[k], L[k], tmp.b, b2.rx, b2.fx, b2.ry, b2.fy, W, H);
                        K("k_mix", N, {L[k], t1.b, 1.0f - mt.w, mt.w, 1.0f});
                    }
                }
                if (mt.dirOn) {                                // interimage with diffusion (as the CPU): field, blur, curves
                    Lease fR(this, N * sizeof(float)), fG(this, N * sizeof(float)), fB(this, N * sizeof(float)), tmp(this, N * sizeof(float));
                    K("k_phys_log", N, {R.b, G.b, B.b, fR.b, fG.b, fB.b, mP.b});
                    Buf F[3] = {fR.b, fG.b, fB.b};
                    for (int k = 0; k < 3; ++k) blurCoreR(F[k], F[k], tmp.b, mt.dir.rx, mt.dir.fx, mt.dir.ry, mt.dir.fy, W, H);
                    K("k_phys_curves", N, {R.b, G.b, B.b, fR.b, fG.b, fB.b, mP.b});
                } else {
                    K("k_phys_develop", N, {R.b, G.b, B.b, mP.b});
                }
                if (mt.on) {                                   // adjacency effect on each layer's density
                    Lease t1(this, N * sizeof(float)), tmp(this, N * sizeof(float));
                    Buf L[3] = {R.b, G.b, B.b};
                    for (int k = 0; k < 3; ++k) {
                        if (!(mt.k[k] > 0.0f)) continue;
                        const MtfBox& bs = mt.adj[k];
                        blurCoreR(L[k], t1.b, tmp.b, bs.rx, bs.fx, bs.ry, bs.fy, W, H);
                        K("k_phys_adj", N, {L[k], t1.b, mt.k[k], pn.dMin[k]});
                    }
                }
                K("k_phys_finish", N, {R.b, G.b, B.b, mP.b});
                if (grainOn && densGrain) grainStage(true);
            }
            if ((P.mode == MODE_FULL || P.mode == MODE_NEG_ONLY) && !usesPhysicalFilm(P) && !labIsIdentity(P)) K("k_lab", N, {R.b, G.b, B.b, mP.b});
        }

        K("k_output", N, {R.b, G.b, B.b, A.b, dstBuf, mP.b});

        return !fail_;
    }

private:
    // RAII buffer lease from a size-keyed pool
    struct Lease {
        Renderer* r; Buf b;
        Lease(Renderer* rr, size_t bytes) : r(rr) { if (bytes) b = r->get(bytes); }
        ~Lease() { r->put(b); }
        void reset(size_t bytes) { r->put(b); b = r->get(bytes); }
    private:
        Lease(const Lease&); Lease& operator=(const Lease&);
    };

    Buf get(size_t bytes) {
        for (size_t i = free_.size(); i-- > 0;)          // most recently returned first, so surplus buffers of a size can age out
            if (free_[i].bytes == bytes) {
                Buf b = free_[i];
                free_.erase(free_.begin() + (std::ptrdiff_t)i); used_.erase(used_.begin() + (std::ptrdiff_t)i);
                return b;
            }
        Buf b = dev_.alloc(bytes);
        if (!b.h) {                                   // out of memory: drop every idle buffer and try once more
            releaseIdle(0);
            b = dev_.alloc(bytes);
        }
        if (!b.h) fail_ = true;
        return b;
    }
    void put(Buf& b) { if (b.h) { free_.push_back(b); used_.push_back(frame_); } b = Buf(); }

    // The pool keeps buffers between frames so a steady resolution allocates nothing. Sizes not used for kPoolFrames frames
    // (the viewer switched resolution, a different timeline, a render finished) are given back to the GPU; before, every size
    // ever seen stayed allocated (about 1.5 GB per 8K size).
    static const unsigned kPoolFrames = 4;
    void trimPool() {
        ++frame_; releaseIdle(kPoolFrames);
        size_t k = 0;                                 // weight tables not used for a while (a keyframed radius makes new ones)
        for (size_t i = 0; i < fir_.size(); ++i) { if (frame_ - fir_[i].used > 60) dev_.release(fir_[i].b); else fir_[k++] = fir_[i]; }
        fir_.resize(k);
    }
    void releaseIdle(unsigned age) {
        size_t k = 0;
        for (size_t i = 0; i < free_.size(); ++i) {
            if (frame_ - used_[i] >= age) { dev_.release(free_[i]); continue; }
            free_[k] = free_[i]; used_[k] = used_[i]; ++k;
        }
        free_.resize(k); used_.resize(k);
    }
public:
    size_t pooledBytes() const { size_t n = 0; for (size_t i = 0; i < free_.size(); ++i) n += free_[i].bytes; return n; }   // diagnostics / tests
private:

    void K(const char* name, size_t n, const std::vector<Arg>& args) {
        if (fail_) return;
        if (!dev_.launch(name, n, args)) fail_ = true;
    }

    // number of work-items per line: enough parallelism to fill a GPU, but each segment stays much longer than the window
    // (about 64k work-items per pass: before it was 16k, which a GPU like the M1 Pro or any recent discrete card cannot fill)
    static int pickSegs(int len, int lines, int r) {
        const int bySize = len / std::max(8 * (2 * r + 1), 64);
        const int byPar = (65536 + lines - 1) / lines;
        return std::max(1, std::min(64, std::min(bySize, byPar)));
    }
public:
    // radii up to this use one weighted sum per axis (k_firH / k_firV); larger ones three sliding-window passes (tests lower it
    // to check the sliding-window kernels on every blur). On planes of reduced resolution, which have few pixels, up to twice this.
    static int& firBoxMax() { static int r = 12; return r; }
private:

    // Weight table of Blur.h makeBoxFir on the device. Uploaded when a radius is new and kept: the radii of a frame seldom change.
    struct FirTable { int r; float f, gain; Buf b; unsigned used; };
    Buf firTable(int r, float f, float gain) {
        for (size_t i = 0; i < fir_.size(); ++i)
            if (fir_[i].r == r && fir_[i].f == f && fir_[i].gain == gain) { fir_[i].used = frame_; return fir_[i].b; }
        const BoxFir k = makeBoxFir(r, f, gain);
        FirTable t; t.r = r; t.f = f; t.gain = gain; t.used = frame_;
        t.b = dev_.alloc(k.w.size() * sizeof(float));
        if (!t.b.h || !dev_.write(t.b, k.w.data(), k.w.size() * sizeof(float))) { if (t.b.h) dev_.release(t.b); fail_ = true; return Buf(); }
        fir_.push_back(t);
        return t.b;
    }

    // The 3-pass box blur of both axes times gain, src -> dst (the result of boxPasses() on the CPU). The passes alternate between
    // dst and tmp so the last one lands in dst; src is only read (it may also be dst). Radii may be fractional (fx, fy > 0).
    void blurCoreR(Buf src, Buf dst, Buf tmp, int rx, float fx, int ry, float fy, int W, int H, float gain = 1.0f, bool reduced = false) {
        const bool hx = rx > 0 || fx > 0.0f, hy = ry > 0 || fy > 0.0f;
        const int most = reduced ? 2 * firBoxMax() : firBoxMax();
        const bool firX = hx && rx <= most && W >= 2 * boxFirReach(rx, fx) + 1, firY = hy && ry <= most && H >= 2 * boxFirReach(ry, fy) + 1;
        const int nx = !hx ? 0 : (firX ? 1 : 3), ny = !hy ? 0 : (firY ? 1 : 3), k = nx + ny;
        const size_t N = (size_t)W * H;
        if (k == 0) { if (src.h != dst.h) K("k_copy", N, {dst, src}); if (gain != 1.0f) K("k_scale", N, {dst, gain}); return; }
        const bool copyBack = src.h == dst.h && (k & 1);      // in place, odd number of passes: finish in tmp and copy once
        const float gx = firX ? gain : 1.0f, gy = firX ? 1.0f : gain;      // the gain is folded into a weight table
        Buf cur = src;
        for (int i = 1; i <= k; ++i) {
            const Buf out = copyBack ? ((i & 1) ? tmp : dst) : (((k - i) & 1) ? tmp : dst);
            if (i <= nx) {
                if (firX) K("k_firH", N, {cur, out, firTable(rx, fx, gx), W, H, boxFirReach(rx, fx)});
                else { const int sg = pickSegs(W, H, rx); K("k_boxH", (size_t)H * sg, {cur, out, W, H, rx, fx, sg}); }
            } else {
                if (firY) K("k_firV", N, {cur, out, firTable(ry, fy, gy), W, H, boxFirReach(ry, fy)});
                else { const int sg = pickSegs(H, W, ry); K("k_boxV", (size_t)W * sg, {cur, out, W, H, ry, fy, sg}); }
            }
            cur = out;
        }
        if (copyBack) K("k_copy", N, {dst, tmp});
        if (gain != 1.0f && !firX && !firY) K("k_scale", N, {dst, gain});
    }

    void blurCore(Buf src, Buf dst, Buf tmp, float sx, float sy, int W, int H, float gain = 1.0f, bool reduced = false) {
        int rx = boxRadius(sx), ry = boxRadius(sy);
        if (rx > W - 1) rx = W - 1;
        if (ry > H - 1) ry = H - 1;
        blurCoreR(src, dst, tmp, rx, 0.0f, ry, 0.0f, W, H, gain, reduced);
    }

    // src -> dst (src may be dst; src is only read, so one source plane feeds several layers without being copied first).
    // allowDown: smooth signals (halation, aura, coarse acutance) are blurred at reduced resolution like gaussBlurFast()
    void blurFrom(Buf src, Buf dst, float sx, float sy, int W, int H, bool allowDown = false) {
        const int f = allowDown ? blurDownFactor(sx, sy, W, H) : 1;
        if (f == 1) {
            if (boxRadius(sx) <= 0 && boxRadius(sy) <= 0) { if (src.h != dst.h) K("k_copy", (size_t)W * H, {dst, src}); return; }
            Lease t(this, (size_t)W * H * sizeof(float));
            blurCore(src, dst, t.b, sx, sy, W, H);
            return;
        }
        Lease sm(this, 0);
        blurReduced(src, sm, sx, sy, W, H);
        K("k_up", (size_t)W * H, {sm.b, dst, W, H, f});
    }
    // the same, left at the reduced resolution blurDownFactor() picks (the CPU's gaussReduced): out gets a buffer of that size
    void blurReduced(Buf src, Lease& out, float sx, float sy, int W, int H) {
        const int f = blurDownFactor(sx, sy, W, H), w = (W + f - 1) / f, h = (H + f - 1) / f;
        const size_t bytes = (size_t)w * h * sizeof(float);
        out.reset(bytes);
        Lease t(this, bytes);
        if (f == 1) { blurCore(src, out.b, t.b, sx, sy, W, H); return; }
        K("k_down", (size_t)w * h, {src, out.b, W, H, w, h, f});
        blurCore(out.b, out.b, t.b, sx / (float)f, sy / (float)f, w, h, 1.0f, true);
    }

    // white noise -> blur -> analytic gain back to unit variance (no read-back, so the GPU queue never stalls)
    void noise(Lease& out, uint32_t seedStatic, uint32_t seedFrame, float rough, float sx, float sy, int W, int H) {
        const size_t N = (size_t)W * H;
        const float a = std::sqrt(clampf(1.0f - rough, 0.0f, 1.0f)), b = std::sqrt(clampf(rough, 0.0f, 1.0f));
        K("k_noise", N, {out.b, (unsigned)seedStatic, (unsigned)seedFrame, a, b});
        Lease t(this, N * sizeof(float));
        blurCore(out.b, out.b, t.b, sx, sy, W, H, noiseGain(sx, sy, W, H));
    }

    // same as noise(), blurred with real-valued box radii (grain with the Size slider)
    void noiseRad(Lease& out, uint32_t seedStatic, uint32_t seedFrame, float rough, float rrx, float rry, float shape, int W, int H) {
        const size_t N = (size_t)W * H;
        const float a = std::sqrt(clampf(1.0f - rough, 0.0f, 1.0f)), b = std::sqrt(clampf(rough, 0.0f, 1.0f));
        K("k_noise", N, {out.b, (unsigned)seedStatic, (unsigned)seedFrame, a, b});
        int rx, ry; float fx, fy;
        splitRadius(rrx, W, rx, fx); splitRadius(rry, H, ry, fy);
        {
            Lease t(this, N * sizeof(float));
            blurCoreR(out.b, out.b, t.b, rx, fx, ry, fy, W, H, noiseGainF(rx, fx, ry, fy));
        }
        if (shape > 0.0f) {      // edge boost: out = (out * (1 + shape) - shape * blur2(out)) * gain  (same order as the CPU)
            int sx, sy; float gx, gy;
            splitRadius(grainEdgeRadius(rrx), W, sx, gx); splitRadius(grainEdgeRadius(rry), H, sy, gy);
            Lease bl(this, N * sizeof(float)), t2(this, N * sizeof(float));
            blurCoreR(out.b, bl.b, t2.b, sx, gx, sy, gy, W, H);
            const float g2 = edgeBoostGain(rx, fx, ry, fy, sx, gx, sy, gy, shape);
            K("k_mix", N, {out.b, bl.b, 1.0f + shape, -shape, g2});
        }
    }

    Device& dev_;
    std::vector<Buf> free_;
    std::vector<FirTable> fir_;
    std::vector<unsigned> used_;   // frame_ at which each free buffer was last returned
    unsigned frame_ = 0;
    bool fail_ = false;
};

// ------------------------------------------------------------------ process-wide GPU state used by the plugin
struct GpuState {
    std::mutex m;
    bool tried = false;
    int failures = 0, logged = 0;
    std::unique_ptr<Device> dev;
    std::unique_ptr<Renderer> renderer;
    std::string status;
};
inline GpuState& gpuState() { static GpuState s; return s; }
inline const char*& kernelSourceRef() { static const char* s = nullptr; return s; }
inline void setKernelSource(const char* src) { kernelSourceRef() = src; }


inline void gpuLog(const std::string& text) {
    const char* dir = std::getenv("TMPDIR");
    if (!dir) dir = std::getenv("TEMP");
    std::string path = std::string(dir ? dir : "/tmp") + "/CoGemPro_gpu.log";
    FILE* f = std::fopen(path.c_str(), "a");
    if (!f) return;
    std::fwrite(text.data(), 1, text.size(), f);
    std::fclose(f);
}

// factory is injected so this header does not depend on the OpenCL loader (tests use an emulated device)
typedef std::unique_ptr<Device> (*DeviceFactory)(const char* source, std::string& log);

inline bool tryRender(DeviceFactory factory, const Params& P, const float* src, float* dst, int W, int H) {
    GpuState& s = gpuState();
    std::lock_guard<std::mutex> lock(s.m);
    if (!s.tried) {
        s.tried = true;
        std::string log;
        const char* source = kernelSourceRef();
        if (!source) log = "No kernel source embedded; GPU disabled.\n";
        else s.dev = factory(source, log);
        if (s.dev) s.renderer.reset(new Renderer(*s.dev));
        s.status = log;
        gpuLog("--- CoGem Pro GPU init ---\n" + log + (s.renderer ? "GPU path ACTIVE\n" : "GPU path unavailable, using CPU\n"));
    }
    if (!s.renderer) return false;
    if (s.renderer->render(P, src, dst, W, H)) { s.failures = 0; return true; }
    if (s.logged < 3) { ++s.logged; gpuLog("GPU render failed for a frame (" + std::to_string(W) + "x" + std::to_string(H) + "); CPU fallback.\n"); }
    if (++s.failures >= 5) { s.renderer.reset(); s.dev.reset(); gpuLog("GPU disabled after repeated failures.\n"); }
    return false;
}

}} // namespace film::gpu

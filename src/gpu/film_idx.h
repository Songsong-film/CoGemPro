/* CoGem Pro - parameter block layout shared by host (C++) and GPU kernels (OpenCL C).
   The host fills one float array; the kernels read it as P[PI_xxx]. Integers are stored as floats. */
#ifndef FILM_GPU_IDX_H
#define FILM_GPU_IDX_H
enum { PHY_NEG_N = 89, PHY_PRINT_N = 73, GRD_TAB_N = 33 };       /* table lengths: kMeasNegN / kMeasPrintN / kGrainTabN (FilmProfiles.h) */
enum { CAMC_LINE_N = 6, CAMC_BLOCK_N = 8 };      /* floats per raster line / damaged block (FilmEngine.h camcLines, camcBlocks) */
enum {
    PI_MODE, PI_SRC, PI_DISPLAY, PI_W, PI_H,
    PI_GAIN_R, PI_GAIN_G, PI_GAIN_B,
    PI_TOWORK,                                   /* 9 floats */
    PI_L4_A = PI_TOWORK + 9, PI_L4_B, PI_L4_C, PI_L4_S, PI_L4_T,
    PI_WEAVE_OX, PI_WEAVE_OY, PI_WEAVE_CR, PI_WEAVE_SR, PI_WEAVE_ZOOM,
    PI_ACUT_FD, PI_ACUT_CD, PI_ACUT_LIMF, PI_ACUT_LIMC,
    PI_HAL_LO, PI_HAL_HI, PI_HAL_K, PI_HAL_T0, PI_HAL_T1, PI_HAL_T2,
    PI_AURA_K, PI_AURA_T0, PI_AURA_T1, PI_AURA_T2,
    PI_BLOOM_K, PI_BLOOM_T0, PI_BLOOM_T1, PI_BLOOM_T2,
    PI_NEG_NZ, PI_NEG_FOG, PI_NEG_GAMUT,
    PI_STK_CAST,                                 /* 3 floats */
    PI_STK_SLOPE = PI_STK_CAST + 3,              /* 3 floats */
    PI_STK_SAT = PI_STK_SLOPE + 3, PI_STK_XT, PI_STK_BLEACH, PI_STK_MONO,
    PI_STK_MIX,                                  /* 9 floats */
    PI_STK_MONOW = PI_STK_MIX + 9,               /* 3 floats */
    PI_SRC_ROW = PI_STK_MONOW + 3, PI_DST_ROW,   /* row strides in floats */
    PI_GR_AMP, PI_GR_SAT, PI_GR_NORM, PI_GR_GB, PI_GR_GD, PI_GR_ROUGH, PI_GR_TONESTYLE, PI_GR_CH0, PI_GR_CH1, PI_GR_CH2,
    PI_GR_TONE0, PI_GR_TONE1, PI_GR_TONE2,       /* grain strength: shadows / mids / highlights */
    PI_GR_STREAK, PI_GR_HASSTREAK,
    PI_GR_SILVER, PI_GR_SFINE,                   /* Bleach Bypass grain: silver gain by density, shift to the fine field (1.4.0) */
    PI_LAB_L0, PI_LAB_L1, PI_LAB_L2, PI_LAB_PUSH, PI_LAB_CONTRAST,
    PI_LAB_SPLIT_I, PI_LAB_SPLIT_PIVOT, PI_LAB_SPLIT_DEAD, PI_LAB_SPLIT_SH, PI_LAB_SPLIT_HI,
    PI_LAB_DV0, PI_LAB_DV1, PI_LAB_DV2, PI_LAB_RICH, PI_LAB_VIB, PI_LAB_DENS,
    PI_PR_TONE, PI_PR_BLACK, PI_PR_TELE, PI_PR_ROLLOFF, PI_PR_TILT, PI_PR_SAT,
    PI_TODISP,                                   /* 9 floats */
    PI_HDR = PI_TODISP + 9,
    /* Mode = Camcorder (FilmEngine.h CamcCfg): format raster, video tone and colour, noise, detail, tape, interlace */
    PI_CAMC_W, PI_CAMC_H, PI_CAMC_KP, PI_CAMC_SLOPE, PI_CAMC_PED, PI_CAMC_SAT, PI_CAMC_HC, PI_CAMC_HS, PI_CAMC_CASTB, PI_CAMC_CASTR,
    PI_CAMC_NAT, PI_CAMC_GATE, PI_CAMC_SMEAR, PI_CAMC_NA, PI_CAMC_CNA, PI_CAMC_TNA, PI_CAMC_DETAIL, PI_CAMC_CORE, PI_CAMC_LIM,
    PI_CAMC_DELAY, PI_CAMC_DROP, PI_CAMC_RING, PI_CAMC_SCAN, PI_CAMC_FLIP,
    PI_STK_SATCOMP,                              /* stock saturation compression (1.2.0) */
    PI_GL_X0, PI_GL_DX, PI_GL_SMAX,              /* grain mean-shift table (FilmEngine.h GrainLut; 193 x 24 per channel) */
    PI_ENGINE_MODE, PI_PHY_PRINT_STOCK, PI_PHY_PRINT_EXPOSURE, PI_PHY_PRINT_CONTRAST,
    PI_PHY_EXPOSURE, PI_PHY_NEG_CONTRAST, PI_PHY_PLIGHT_R, PI_PHY_PLIGHT_G, PI_PHY_PLIGHT_B,
    /* 1.4.0: per-frame negative constants (PhysicalFilm.h physicalNegSetup) and the development / printing effects */
    PI_PHY_NDMIN, PI_PHY_NDMAX = PI_PHY_NDMIN + 3, PI_PHY_NMID = PI_PHY_NDMAX + 3, PI_PHY_NSCALE = PI_PHY_NMID + 3,   /* 3 floats each */
    PI_PHY_NXT = PI_PHY_NSCALE + 3, PI_PHY_NSAT, PI_PHY_II, PI_PHY_NBLEACH, PI_PHY_NBREF,
    PI_PHY_FLASH,                                /* 3 floats: preflash per print layer */
    PI_PHY_PBLEACH = PI_PHY_FLASH + 3,
    /* 1.4.0: datasheet stocks (FilmProfiles.h): exposure matrix, curve tables, print correction, timing, scan pivot */
    PI_PHY_MEAS, PI_PHY_FOG, PI_PHY_NX0, PI_PHY_NDX,
    PI_PHY_RPOLY,                                /* 18 floats: scene -> layer exposure root-polynomial (PhysNeg::rootPoly) */
    PI_PHY_NMIX = PI_PHY_RPOLY + 18,             /* 9 floats: layer -> dye density (identity for datasheet stocks) */
    PI_PHY_NCURVE = PI_PHY_NMIX + 9,             /* 3 x (PHY_NEG_N - 1) x 4 floats: density R, G, B as one cubic per interval (physicalCurveCells) */
    PI_PHY_REV = PI_PHY_NCURVE + 12 * (PHY_NEG_N - 1), PI_PHY_PMONO, PI_PHY_PX0, PI_PHY_PDX,
    PI_PHY_TMAT,                                 /* 9 floats: negative density -> printing density */
    PI_PHY_Q = PI_PHY_TMAT + 9,                  /* 9 floats: dye amounts -> display density */
    PI_PHY_M = PI_PHY_Q + 9,                     /* 9 floats: display transmittance -> Rec.709 linear */
    PI_PHY_PDMIN = PI_PHY_M + 9,                 /* 3 floats */
    PI_PHY_PEGREY = PI_PHY_PDMIN + 3,            /* 3 floats */
    PI_PHY_SREF = PI_PHY_PEGREY + 3,             /* 3 floats */
    PI_PHY_SSLOPE = PI_PHY_SREF + 3,             /* 3 floats */
    PI_PHY_PCURVE = PI_PHY_SSLOPE + 3,           /* 3 x (PHY_PRINT_N - 1) x 4 floats: print END R, G, B, cubics */
    /* output kinds (PhysicalFilm.h): physical Print / Scan kind, Look-based Print > System kind, Cineon grey density */
    PI_OUT_KIND = PI_PHY_PCURVE + 12 * (PHY_PRINT_N - 1), PI_LOOK_OUT,
    PI_CIN_GREY,                                 /* 3 floats */
    PI_PHY_NTOE = PI_CIN_GREY + 3,               /* 3 floats: exposure floor of each layer, curve input units (PhysNeg::toe) */
    /* 1.5.0: Grain Model = Density (FilmEngine.h DensityGrain): 3 floats each, then the grey's green density and two flags */
    PI_GRD_F = PI_PHY_NTOE + 3, PI_GRD_FM = PI_GRD_F + 3, PI_GRD_VGREY = PI_GRD_FM + 3, PI_GRD_DMIN = PI_GRD_VGREY + 3,
    PI_GRD_SLOPE = PI_GRD_DMIN + 3, PI_GRD_GREY1 = PI_GRD_SLOPE + 3, PI_GRD_DYE, PI_GRD_MONO,
    PI_GRD_CHART, PI_GRD_AMP, PI_GRD_HI, PI_GRD_AP0, PI_GRD_AP1, PI_GRD_TABK,   /* charted granularity: on / off, amount, Highlights, aperture variance, 1 / kGrainTabD */
    PI_GRD_TAB,                                  /* 3 x GRD_TAB_N floats: sigma D of R, G, B (kMeasuredGrain) */
    PI_HAL_W = PI_GRD_TAB + 3 * GRD_TAB_N,       /* 12 floats: halation layer weights, R G B of each layer (k_hal_apply) */
    PI_HAL_F = PI_HAL_W + 12,                    /* 4 floats: resolution divider of each blurred layer */
    PI_LAST = PI_HAL_F + 3,
    PI_COUNT
};
#endif

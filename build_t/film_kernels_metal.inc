#include <metal_stdlib>
using namespace metal;
/* CoGem Pro - parameter block layout shared by host (C++) and GPU kernels (OpenCL C).
   The host fills one float array; the kernels read it as P[PI_xxx]. Integers are stored as floats. */
#ifndef FILM_GPU_IDX_H
#define FILM_GPU_IDX_H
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
    PI_GR_AMP, PI_GR_SAT, PI_GR_NORM, PI_GR_GB, PI_GR_CH0, PI_GR_CH1, PI_GR_CH2,
    PI_GR_TONE0, PI_GR_TONE1, PI_GR_TONE2,       /* grain strength: shadows / mids / highlights */
    PI_GR_STREAK, PI_GR_HASSTREAK,
    PI_DUST_STR,
    PI_LAB_L0, PI_LAB_L1, PI_LAB_L2, PI_LAB_PUSH, PI_LAB_CONTRAST,
    PI_LAB_SPLIT_I, PI_LAB_SPLIT_PIVOT, PI_LAB_SPLIT_DEAD, PI_LAB_SPLIT_SH, PI_LAB_SPLIT_HI,
    PI_LAB_DV0, PI_LAB_DV1, PI_LAB_DV2, PI_LAB_RICH, PI_LAB_VIB, PI_LAB_DENS,
    PI_PR_TONE, PI_PR_BLACK, PI_PR_TELE, PI_PR_ROLLOFF, PI_PR_TILT, PI_PR_SAT,
    PI_TODISP,                                   /* 9 floats */
    PI_HDR = PI_TODISP + 9,
    PI_CAMC_KP, PI_CAMC_PED, PI_CAMC_SAT, PI_CAMC_NA, PI_CAMC_CNA, PI_CAMC_SCAN, PI_CAMC_LINES, PI_CAMC_NAT,   /* Mode = Camcorder */
    PI_STK_SATCOMP,                              /* stock saturation compression (1.2.0) */
    PI_GL_X0, PI_GL_DX, PI_GL_SMAX,              /* grain mean-shift table (FilmEngine.h GrainLut; 193 x 24 per channel) */
    PI_COUNT
};
#endif
/* CoGem Pro - OpenCL C 1.2 kernels (GPU path).
   Mirrors src/FilmEngine.h stage by stage. The same text is compiled as C++ by the unit tests
   (tests/gpu_emulation.h) and compared against the CPU engine.
   Rules: every float literal has an f suffix (no fp64 needed), no pointers to pointers,
   helper functions that take buffers carry explicit address-space qualifiers. */

/* ------------------------------------------------------------------ tables */
/* cast r,g,b | slope r,g,b | sat | fog | crosstalk | bleach | mono | pad */


/* ------------------------------------------------------------------ helpers */
inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float smooth01(float a, float b, float x) {
    float t = clampf((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
inline float luma3(float r, float g, float b) { return 0.2126f * r + 0.7152f * g + 0.0722f * b; }
inline float stopsOf(float lin) { return log2((lin > 1e-6f ? lin : 1e-6f) / 0.18f); }
inline float fromStops(float x) { return 0.18f * exp2(x); }

inline uint hash32(uint x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
inline float u01(uint h) { return (float)(h >> 8) * (1.0f / 16777216.0f); }
inline float gaussHash(uint seed, uint idx) {
    uint h1 = hash32(seed ^ hash32(idx * 2654435761u + 0x9e3779b9u));
    uint h2 = hash32(h1 + 0x9e3779b9u);
    float s = (float)(h1 & 0xFFFFu) + (float)(h1 >> 16) + (float)(h2 & 0xFFFFu) + (float)(h2 >> 16);
    return (s * (1.0f / 65536.0f) - 2.0f) * 1.7320508f;
}

/* ------------------------------------------------------------------ colour transfer functions */
inline float di2lin(float v) { return v <= 0.02740668f ? v / 10.44426855f : exp2(v / 0.07329248f - 7.0f) - 0.0075f; }
inline float lin2di(float l) { return l <= 0.00262409f ? l * 10.44426855f : (log2(l + 0.0075f) + 7.0f) * 0.07329248f; }

/* ---- more camera log curves (same formulas and constants as Color.h) */
inline float vlog_dec(float y) { return y < 0.181f ? (y - 0.125f) / 5.6f : exp2((y - 0.598206f) / 0.241514f * 3.32192809f) - 0.00873f; }
inline float vlog_enc(float x) { return x < 0.01f ? 5.6f * x + 0.125f : 0.241514f * 0.30102999f * log2(x + 0.00873f) + 0.598206f; }
inline float clog_dec(float y) {
    float x = y < 0.12512248f ? -(exp2((0.12512248f - y) / 0.45310179f * 3.32192809f) - 1.0f) / 10.1596f
                                    :  (exp2((y - 0.12512248f) / 0.45310179f * 3.32192809f) - 1.0f) / 10.1596f;
    return x * 0.9f;
}
inline float clog_enc(float l) {
    float x = l / 0.9f;
    return x < 0.0f ? 0.12512248f - 0.45310179f * 0.30102999f * log2(-x * 10.1596f + 1.0f)
                    : 0.45310179f * 0.30102999f * log2(x * 10.1596f + 1.0f) + 0.12512248f;
}
inline float clog2_dec(float y) {
    float x = y < 0.092864125f ? -(exp2((0.092864125f - y) / 0.24136077f * 3.32192809f) - 1.0f) / 87.09937546f
                                     :  (exp2((y - 0.092864125f) / 0.24136077f * 3.32192809f) - 1.0f) / 87.09937546f;
    return x * 0.9f;
}
inline float clog2_enc(float l) {
    float x = l / 0.9f;
    return x < 0.0f ? 0.092864125f - 0.24136077f * 0.30102999f * log2(-x * 87.09937546f + 1.0f)
                    : 0.24136077f * 0.30102999f * log2(x * 87.09937546f + 1.0f) + 0.092864125f;
}
inline float clog3_dec(float y) {
    float x;
    if (y < 0.097465473f) x = -(exp2((0.12783901f - y) / 0.36726845f * 3.32192809f) - 1.0f) / 14.98325f;
    else if (y <= 0.15277891f) x = (y - 0.12512219f) / 1.9754798f;
    else x = (exp2((y - 0.12240537f) / 0.36726845f * 3.32192809f) - 1.0f) / 14.98325f;
    return x * 0.9f;
}
inline float clog3_enc(float l) {
    float x = l / 0.9f;
    if (x < -0.014f) return -0.36726845f * 0.30102999f * log2(-x * 14.98325f + 1.0f) + 0.12783901f;
    if (x <= 0.014f) return 1.9754798f * x + 0.12512219f;
    return 0.36726845f * 0.30102999f * log2(x * 14.98325f + 1.0f) + 0.12240537f;
}
inline float flog_dec(float y) { return y < 0.100537775223865f ? (y - 0.092864f) / 8.735631f : exp2((y - 0.790453f) / 0.344676f * 3.32192809f) / 0.555556f - 0.009468f / 0.555556f; }
inline float flog_enc(float x) { return x < 0.00089f ? 8.735631f * x + 0.092864f : 0.344676f * 0.30102999f * log2(0.555556f * x + 0.009468f) + 0.790453f; }
inline float flog2_dec(float y) { return y < 0.100686685370811f ? (y - 0.092864f) / 8.799461f : exp2((y - 0.384316f) / 0.245281f * 3.32192809f) / 5.555556f - 0.064829f / 5.555556f; }
inline float flog2_enc(float x) { return x < 0.000889f ? 8.799461f * x + 0.092864f : 0.245281f * 0.30102999f * log2(5.555556f * x + 0.064829f) + 0.384316f; }
inline float applelog_dec(float p) {
    float R0 = -0.05641088f, Rt = 0.01f, c = 47.28711236f, beta = 0.00964052f, gamma = 0.08550479f, delta = 0.69336945f;
    float Pt = c * (Rt - R0) * (Rt - R0);
    if (p >= Pt) return exp2((p - delta) / gamma) - beta;
    if (p >= 0.0f) return sqrt(p / c) + R0;
    return R0;
}
inline float applelog_enc(float r) {
    float R0 = -0.05641088f, Rt = 0.01f, c = 47.28711236f, beta = 0.00964052f, gamma = 0.08550479f, delta = 0.69336945f;
    if (r >= Rt) return gamma * log2(r + beta) + delta;
    if (r > R0) return c * (r - R0) * (r - R0);
    return 0.0f;
}
inline float bmd5_dec(float y) {
    float A = 0.08692876065491224f, B = 0.005494072432257808f, C = 0.5300133392291939f, D = 8.283605932402494f, E = 0.09246575342465753f;
    return y < D * 0.005f + E ? (y - E) / D : exp((y - C) / A) - B;
}
inline float bmd5_enc(float x) {
    float A = 0.08692876065491224f, B = 0.005494072432257808f, C = 0.5300133392291939f, D = 8.283605932402494f, E = 0.09246575342465753f;
    return x < 0.005f ? D * x + E : A * 0.69314718f * log2(x + B) + C;
}

/* Sony S-Log2 (S-Log2 technical summary; colour-science sony.py): S-Log on 155/219 scaled light, 90 % white reflection */
/* normalisation, video-range code values. 18 % grey = 0.33953 (347). */
inline float slog2_dec(float v) {
    float y = (v * 1023.0f - 64.0f) / 876.0f;
    float t = y >= 0.030001222851889303f ? exp2((y - 0.646596f) / 0.432699f * 3.32192809f) - 0.037584f
                                               : (y - 0.030001222851889303f) / 5.0f;
    return t * 0.9f * (219.0f / 155.0f);
}
inline float slog2_enc(float l) {
    float t = l * (155.0f / 219.0f) / 0.9f;
    float y = t >= 0.0f ? 0.432699f * 0.30102999f * log2(t + 0.037584f) + 0.646596f : t * 5.0f + 0.030001222851889303f;
    return (64.0f + 876.0f * y) / 1023.0f;
}
/* Nikon N-Log (N-Log specification 1.0.0): 10-bit code / 1023. 18 % grey = 0.36367 (372). */
inline float nlog_dec(float v) {
    if (v < 452.0f / 1023.0f) { float r = v * (1023.0f / 650.0f); return r * r * r - 0.0075f; }
    return exp((v * 1023.0f - 619.0f) / 150.0f);
}
inline float nlog_enc(float l) {
    if (l < 0.328f) { float a = l + 0.0075f; return 650.0f / 1023.0f * (a > 0.0f ? exp2(log2(a) * (1.0f / 3.0f)) : -exp2(log2(-a) * (1.0f / 3.0f))); }
    return (150.0f * 0.69314718f * log2(l) + 619.0f) / 1023.0f;
}
/* DJI D-Log (D-Log / D-Gamut white paper). 18 % grey = 0.39876 (408). */
inline float dlog_dec(float y) { return y <= 0.14f ? (y - 0.0929f) / 6.025f : (exp2((3.89616f * y - 2.27752f) * 3.32192809f) - 0.0108f) / 0.9892f; }
inline float dlog_enc(float x) { return x <= 0.0078f ? 6.025f * x + 0.0929f : 0.256663f * 0.30102999f * log2(x * 0.9892f + 0.0108f) + 0.584555f; }
/* Leica L-Log (L-Log reference manual). 18 % grey = 0.43531 (445). */
inline float llog_dec(float y) { return y <= 0.138f ? (y - 0.09f) / 8.0f : (exp2((y - 0.6f) / 0.27f * 3.32192809f) - 0.0115f) / 1.3f; }
inline float llog_enc(float x) { return x <= 0.006f ? 8.0f * x + 0.09f : 0.27f * 0.30102999f * log2(1.3f * x + 0.0115f) + 0.6f; }

inline float srcDecode(int s, float v, constant float* P) {
    if (s == 14) s = 3;
    if (s == 0) return di2lin(v);
    if (s == 1) return v > 0.149656f ? (pow(10.0f, (v - 0.385537f) / 0.247190f) - 0.052272f) / 5.555556f
                                      : (v - 0.092809f) / 5.367655f;
    if (s == 2) return v >= 0.0f ? (exp2(14.0f * (v - P[PI_L4_C]) / P[PI_L4_B] + 6.0f) - 64.0f) / P[PI_L4_A]
                                 : v * P[PI_L4_S] + P[PI_L4_T];
    if (s == 3) return v >= 171.2102946929f / 1023.0f ? pow(10.0f, (v * 1023.0f - 420.0f) / 261.5f) * 0.19f - 0.01f
                                                      : (v * 1023.0f - 95.0f) * 0.01125f / (171.2102946929f - 95.0f);
    if (s == 4) return v < 0.0f ? v / 15.1927f - 0.01f : (pow(10.0f, v / 0.224282f) - 1.0f) / 155.975327f - 0.01f;
    if (s == 5) return v <= 0.155251141552511f ? (v - 0.0729055341958355f) / 10.5402377416545f : exp2(v * 17.52f - 9.72f);
    if (s == 7) return vlog_dec(v);
    if (s == 8) return clog2_dec(v);
    if (s == 9) return clog3_dec(v);
    if (s == 10) return flog_dec(v);
    if (s == 11) return flog2_dec(v);
    if (s == 12) return applelog_dec(v);
    if (s == 13) return bmd5_dec(v);
    if (s == 15 || s == 16) return v;                       /* linear Rec.709 / ACEScg */
    if (s == 18) return slog2_dec(v);
    if (s == 19) return nlog_dec(v);
    if (s == 20) return dlog_dec(v);
    if (s == 21) return llog_dec(v);
    if (s == 22) return clog_dec(v);
    if (s == 17) return v <= 0.04045f ? v / 12.92f : pow((v + 0.055f) / 1.055f, 2.4f);
    return pow(v > 0.0f ? v : 0.0f, 2.4f);
}

inline float srcEncode(int s, float l, constant float* P) {
    if (s == 14) s = 3;
    if (s == 0) return lin2di(l);
    if (s == 1) return l > 0.010591f ? 0.247190f * log10(5.555556f * l + 0.052272f) + 0.385537f : 5.367655f * l + 0.092809f;
    if (s == 2) return l >= P[PI_L4_T] ? (log2(P[PI_L4_A] * l + 64.0f) - 6.0f) / 14.0f * P[PI_L4_B] + P[PI_L4_C]
                                       : (l - P[PI_L4_T]) / P[PI_L4_S];
    if (s == 3) return l >= 0.01125f ? (420.0f + log10((l + 0.01f) / 0.19f) * 261.5f) / 1023.0f
                                     : (l * (171.2102946929f - 95.0f) / 0.01125f + 95.0f) / 1023.0f;
    if (s == 4) { float x = l + 0.01f; return x < 0.0f ? x * 15.1927f : 0.224282f * log10(x * 155.975327f + 1.0f); }
    if (s == 5) return l <= 0.0078125f ? 10.5402377416545f * l + 0.0729055341958355f : (log2(l) + 9.72f) / 17.52f;
    if (s == 7) return vlog_enc(l);
    if (s == 8) return clog2_enc(l);
    if (s == 9) return clog3_enc(l);
    if (s == 10) return flog_enc(l);
    if (s == 11) return flog2_enc(l);
    if (s == 12) return applelog_enc(l);
    if (s == 13) return bmd5_enc(l);
    if (s == 15 || s == 16) return l;
    if (s == 18) return slog2_enc(l);
    if (s == 19) return nlog_enc(l);
    if (s == 20) return dlog_enc(l);
    if (s == 21) return llog_enc(l);
    if (s == 22) return clog_enc(l);
    if (s == 17) return l > 0.0031308f ? 1.055f * pow(l, 1.0f / 2.4f) - 0.055f : 12.92f * l;
    return pow(l > 0.0f ? l : 0.0f, 1.0f / 2.4f);
}

inline float srgb_enc(float l) {
    l = l > 0.0f ? l : 0.0f;
    return l <= 0.0031308f ? 12.92f * l : 1.055f * pow(l, 1.0f / 2.4f) - 0.055f;
}
inline float pq_enc(float nits) {
    float y = pow((nits > 0.0f ? nits : 0.0f) / 10000.0f, 0.1593017578125f);
    return pow((0.8359375f + 18.8515625f * y) / (1.0f + 18.6875f * y), 78.84375f);
}

/* ------------------------------------------------------------------ pixel helpers (private pointers only) */
inline void gamutCompress(thread float* c, float amount) {
    if (amount <= 0.0f) return;
    float m = fmax(c[0], fmax(c[1], c[2]));
    if (m <= 1e-6f) return;
    const float thr = 1.0f - 0.2f * amount, lim = 1.2f, pw = 1.2f;
    float s = -1.0f;                       /* computed only when a channel really needs compression */
    for (int i = 0; i < 3; ++i) {
        float d = (m - c[i]) / m;
        if (d > thr) {
            if (s < 0.0f) s = (lim - thr) / pow(pow((1.0f - thr) / (lim - thr), -pw) - 1.0f, 1.0f / pw);
            float x = (d - thr) / s;
            d = thr + s * x / pow(1.0f + pow(x, pw), 1.0f / pw);
            c[i] = m - d * m;
        }
    }
}

inline float printY(float tone, float black, float rolloff, int tele, float x) {
    float t01 = (tone + 1.0f) * 0.5f;
    float k0 = 1.05f - 0.25f * t01;
    float kt = k0 * (0.95f - 0.10f * t01);
    float ks = k0 * (0.95f - 0.20f * t01);
    if (tele) ks *= lerpf(1.4f, 0.55f, rolloff);
    float t = smooth01(-1.0f, 1.0f, x);
    float k = kt * (1.0f - t) + ks * t;
    float y = 1.0f / (1.0f + exp(-(k * x - 0.2f)));
    float bl = 0.02f * black;
    return y * (1.0f - bl) + bl;
}

/* ------------------------------------------------------------------ kernels: decode / geometry */
kernel void k_decode(device const float* src [[buffer(0)]], device float* R [[buffer(1)]], device float* G [[buffer(2)]], device float* B [[buffer(3)]], device float* A [[buffer(4)]], constant float* P [[buffer(5)]], constant uint& film_n [[buffer(30)]], uint gid [[thread_position_in_grid]]) {
    if (gid >= film_n) return;
    uint i = (uint)gid;
    int Wd = (int)P[PI_W], yy = (int)i / Wd, xx = (int)i - yy * Wd;
    size_t so = (size_t)yy * (size_t)(int)P[PI_SRC_ROW] + 4 * (size_t)xx;
    float s0 = src[so], s1 = src[so + 1], s2 = src[so + 2];
    A[i] = src[so + 3];
    int mode = (int)P[PI_MODE], sp = (int)P[PI_SRC];
    float r, g, b;
    if (mode == 3) {
        r = srcDecode(sp, s0, P); g = srcDecode(sp, s1, P); b = srcDecode(sp, s2, P);
    } else if (mode == 2) {
        r = di2lin(s0); g = di2lin(s1); b = di2lin(s2);
    } else {
        float v0 = srcDecode(sp, s0, P), v1 = srcDecode(sp, s1, P), v2 = srcDecode(sp, s2, P);
        r = P[PI_TOWORK + 0] * v0 + P[PI_TOWORK + 1] * v1 + P[PI_TOWORK + 2] * v2;
        g = P[PI_TOWORK + 3] * v0 + P[PI_TOWORK + 4] * v1 + P[PI_TOWORK + 5] * v2;
        b = P[PI_TOWORK + 6] * v0 + P[PI_TOWORK + 7] * v1 + P[PI_TOWORK + 8] * v2;
    }
    if (mode != 2) { r *= P[PI_GAIN_R]; g *= P[PI_GAIN_G]; b *= P[PI_GAIN_B]; }
    R[i] = r; G[i] = g; B[i] = b;
}

kernel void k_weave(device const float* Ri [[buffer(0)]], device const float* Gi [[buffer(1)]], device const float* Bi [[buffer(2)]], device float* Ro [[buffer(3)]], device float* Go [[buffer(4)]], device float* Bo [[buffer(5)]], constant float* P [[buffer(6)]], constant uint& film_n [[buffer(30)]], uint gid [[thread_position_in_grid]]) {
    if (gid >= film_n) return;
    uint i = (uint)gid;
    int W = (int)P[PI_W], H = (int)P[PI_H];
    int x = (int)(i % (uint)W), y = (int)(i / (uint)W);
    float cx = W * 0.5f, cy = H * 0.5f, zoom = P[PI_WEAVE_ZOOM], cr = P[PI_WEAVE_CR], sr = P[PI_WEAVE_SR];
    float dx = (x + 0.5f - cx) / zoom, dy = (y + 0.5f - cy) / zoom;
    float sx = cx + cr * dx - sr * dy + P[PI_WEAVE_OX] - 0.5f, sy = cy + sr * dx + cr * dy + P[PI_WEAVE_OY] - 0.5f;
    int x0 = (int)floor(sx), y0 = (int)floor(sy);
    float fx = sx - (float)x0, fy = sy - (float)y0;
    int xa = x0 < 0 ? 0 : (x0 > W - 1 ? W - 1 : x0), xb = x0 + 1 < 0 ? 0 : (x0 + 1 > W - 1 ? W - 1 : x0 + 1);
    int ya = y0 < 0 ? 0 : (y0 > H - 1 ? H - 1 : y0), yb = y0 + 1 < 0 ? 0 : (y0 + 1 > H - 1 ? H - 1 : y0 + 1);
    uint aa = (uint)(ya * W + xa), ab = (uint)(ya * W + xb), ba = (uint)(yb * W + xa), bb = (uint)(yb * W + xb);
    Ro[i] = lerpf(lerpf(Ri[aa], Ri[ab], fx), lerpf(Ri[ba], Ri[bb], fx), fy);
    Go[i] = lerpf(lerpf(Gi[aa], Gi[ab], fx), lerpf(Gi[ba], Gi[bb], fx), fy);
    Bo[i] = lerpf(lerpf(Bi[aa], Bi[ab], fx), lerpf(Bi[ba], Bi[bb], fx), fy);
}

/* ------------------------------------------------------------------ kernels: blur building blocks */
/* Kahan-compensated add: the running window sums stay accurate in single precision */
inline void kadd(thread float* s, thread float* c, float v) {
    float y = v - *c;
    float t = *s + y;
    *c = (t - *s) - y;
    *s = t;
}

/* Box blur with several work-items per row / column: each work-item sums its own window start and then slides.
   segs = number of segments per line; global size = lines * segs. */
/* fr = fractional radius: weight fr on the two taps at +-(r+1) besides the window [-r, r]; fr = 0 is the plain box. */
kernel void k_boxH(device const float* in [[buffer(0)]], device float* out [[buffer(1)]], constant int& W [[buffer(2)]], constant int& H [[buffer(3)]], constant int& r [[buffer(4)]], constant float& fr [[buffer(5)]], constant int& segs [[buffer(6)]], constant uint& film_n [[buffer(30)]], uint gid [[thread_position_in_grid]]) {
    if (gid >= film_n) return;
    int g = (int)gid;
    int y = g % H, sg = g / H;
    if (sg >= segs) return;
    int x0 = (sg * W) / segs, x1 = ((sg + 1) * W) / segs;
    float inv = 1.0f / ((float)(2 * r + 1) + 2.0f * fr);
    device const float* a = in + (size_t)y * (size_t)W;
    device float* o = out + (size_t)y * (size_t)W;
    float s = 0.0f, c = 0.0f;
    for (int k = -r; k <= r; ++k) { int xx = x0 + k; kadd(&s, &c, a[xx < 0 ? 0 : (xx >= W ? W - 1 : xx)]); }
    for (int x = x0; x < x1; ++x) {
        float v = s;
        if (fr > 0.0f) { int xl = x - r - 1, xr = x + r + 1; v += fr * (a[xl < 0 ? 0 : xl] + a[xr >= W ? W - 1 : xr]); }
        o[x] = v * inv;
        int xa = x + r + 1, xb = x - r;
        kadd(&s, &c, a[xa >= W ? W - 1 : xa]);
        kadd(&s, &c, -a[xb < 0 ? 0 : xb]);
    }
}

kernel void k_boxV(device const float* in [[buffer(0)]], device float* out [[buffer(1)]], constant int& W [[buffer(2)]], constant int& H [[buffer(3)]], constant int& r [[buffer(4)]], constant float& fr [[buffer(5)]], constant int& segs [[buffer(6)]], constant uint& film_n [[buffer(30)]], uint gid [[thread_position_in_grid]]) {
    if (gid >= film_n) return;
    int g = (int)gid;
    int x = g % W, sg = g / W;
    if (sg >= segs) return;
    int y0 = (sg * H) / segs, y1 = ((sg + 1) * H) / segs;
    float inv = 1.0f / ((float)(2 * r + 1) + 2.0f * fr);
    float s = 0.0f, c = 0.0f;
    for (int k = -r; k <= r; ++k) { int yy = y0 + k; kadd(&s, &c, in[(size_t)(yy < 0 ? 0 : (yy >= H ? H - 1 : yy)) * (size_t)W + (size_t)x]); }
    for (int y = y0; y < y1; ++y) {
        float v = s;
        if (fr > 0.0f) {
            int yl = y - r - 1, yh = y + r + 1;
            v += fr * (in[(size_t)(yl < 0 ? 0 : yl) * (size_t)W + (size_t)x] + in[(size_t)(yh >= H ? H - 1 : yh) * (size_t)W + (size_t)x]);
        }
        out[(size_t)y * (size_t)W + (size_t)x] = v * inv;
        int ya = y + r + 1, yb = y - r;
        kadd(&s, &c, in[(size_t)(ya >= H ? H - 1 : ya) * (size_t)W + (size_t)x]);
        kadd(&s, &c, -in[(size_t)(yb < 0 ? 0 : yb) * (size_t)W + (size_t)x]);
    }
}

/* reduced-resolution blur helpers: block-average down by f, bilinear up */
kernel void k_down(device const float* in [[buffer(0)]], device float* out [[buffer(1)]], constant int& W [[buffer(2)]], constant int& H [[buffer(3)]], constant int& w [[buffer(4)]], constant int& h [[buffer(5)]], constant int& f [[buffer(6)]], constant uint& film_n [[buffer(30)]], uint gid [[thread_position_in_grid]]) {
    if (gid >= film_n) return;
    int i = (int)gid;
    int y = i / w, x = i - y * w;
    int xa = x * f, ya = y * f, xb = xa + f < W ? xa + f : W, yb = ya + f < H ? ya + f : H;
    float s = 0.0f;
    for (int yy = ya; yy < yb; ++yy)
        for (int xx = xa; xx < xb; ++xx) s += in[(size_t)yy * (size_t)W + (size_t)xx];
    out[i] = s / (float)((xb - xa) * (yb - ya));
}

kernel void k_up(device const float* in [[buffer(0)]], device float* out [[buffer(1)]], constant int& W [[buffer(2)]], constant int& H [[buffer(3)]], constant int& w [[buffer(4)]], constant int& h [[buffer(5)]], constant int& f [[buffer(6)]], constant uint& film_n [[buffer(30)]], uint gid [[thread_position_in_grid]]) {
    if (gid >= film_n) return;
    int i = (int)gid;
    int y = i / W, x = i - y * W;
    float sy = ((float)y + 0.5f) / (float)f - 0.5f, sx = ((float)x + 0.5f) / (float)f - 0.5f;
    int ya0 = (int)floor(sy), xa0 = (int)floor(sx);
    float fy = sy - (float)ya0, fx = sx - (float)xa0;
    int ya = ya0 < 0 ? 0 : (ya0 > h - 1 ? h - 1 : ya0), yb = ya0 + 1 < 0 ? 0 : (ya0 + 1 > h - 1 ? h - 1 : ya0 + 1);
    int xa = xa0 < 0 ? 0 : (xa0 > w - 1 ? w - 1 : xa0), xb = xa0 + 1 < 0 ? 0 : (xa0 + 1 > w - 1 ? w - 1 : xa0 + 1);
    float top = in[(size_t)ya * (size_t)w + (size_t)xa] + (in[(size_t)ya * (size_t)w + (size_t)xb] - in[(size_t)ya * (size_t)w + (size_t)xa]) * fx;
    float bot = in[(size_t)yb * (size_t)w + (size_t)xa] + (in[(size_t)yb * (size_t)w + (size_t)xb] - in[(size_t)yb * (size_t)w + (size_t)xa]) * fx;
    out[i] = top + (bot - top) * fy;
}

kernel void k_copy(device float* dst [[buffer(0)]], device const float* src [[buffer(1)]], constant uint& film_n [[buffer(30)]], uint gid [[thread_position_in_grid]]) {
    if (gid >= film_n) return;
    uint i = (uint)gid;
    dst[i] = src[i];
}
kernel void k_fill(device float* dst [[buffer(0)]], constant float& v [[buffer(1)]], constant uint& film_n [[buffer(30)]], uint gid [[thread_position_in_grid]]) {
    if (gid >= film_n) return;
    uint i = (uint)gid;
    dst[i] = v;
}
kernel void k_madd(device float* dst [[buffer(0)]], device const float* src [[buffer(1)]], constant float& w [[buffer(2)]], constant uint& film_n [[buffer(30)]], uint gid [[thread_position_in_grid]]) {
    if (gid >= film_n) return;
    uint i = (uint)gid;
    dst[i] += w * src[i];
}

/* ------------------------------------------------------------------ acutance */
kernel void k_logluma(device const float* R [[buffer(0)]], device const float* G [[buffer(1)]], device const float* B [[buffer(2)]], device float* Lg [[buffer(3)]], constant uint& film_n [[buffer(30)]], uint gid [[thread_position_in_grid]]) {
    if (gid >= film_n) return;
    uint i = (uint)gid;
    Lg[i] = log2(fmax(luma3(R[i], G[i], B[i]), 1e-5f));
}

kernel void k_acut_apply(device float* R [[buffer(0)]], device float* G [[buffer(1)]], device float* B [[buffer(2)]], device const float* Lg [[buffer(3)]], device const float* Bf [[buffer(4)]], device const float* Bc [[buffer(5)]], constant float* P [[buffer(6)]], constant uint& film_n [[buffer(30)]], uint gid [[thread_position_in_grid]]) {
    if (gid >= film_n) return;
    uint i = (uint)gid;
    float fd = P[PI_ACUT_FD], cd = P[PI_ACUT_CD], limF = P[PI_ACUT_LIMF], limC = P[PI_ACUT_LIMC];
    float delta = 0.0f;
    if (fd != 0.0f) { float d = (Lg[i] - Bf[i]) * fd * 0.8f; delta += limF * tanh(d / limF); }
    if (cd != 0.0f) { float d = (Lg[i] - Bc[i]) * cd * 0.8f; delta += limC * tanh(d / limC); }
    float g = exp2(delta);
    R[i] *= g; G[i] *= g; B[i] *= g;
}

/* ------------------------------------------------------------------ halation / aura */
kernel void k_hal_src(device const float* R [[buffer(0)]], device const float* G [[buffer(1)]], device const float* B [[buffer(2)]], device float* H0 [[buffer(3)]], constant float& lo [[buffer(4)]], constant float& hi [[buffer(5)]], constant uint& film_n [[buffer(30)]], uint gid [[thread_position_in_grid]]) {
    if (gid >= film_n) return;
    uint i = (uint)gid;
    float l = luma3(R[i], G[i], B[i]);
    H0[i] = l > 0.0f ? l * smooth01(lo, hi, stopsOf(l)) : 0.0f;
}

inline float hal_add(float v, float d) { return d < 0.0f ? fmin(v, fmax(v + d, 0.0f)) : v + d; }

/* one halation layer: glow only where the blurred highlight is brighter than the highlight itself (around bright areas, not inside
   them); wr, wg, wb are the layer's weights for the three channels (negative = takes light away, never below zero) */
kernel void k_hal_apply(device float* R [[buffer(0)]], device float* G [[buffer(1)]], device float* B [[buffer(2)]], device const float* layer [[buffer(3)]], device const float* H0 [[buffer(4)]], constant float& wr [[buffer(5)]], constant float& wg [[buffer(6)]], constant float& wb [[buffer(7)]], constant uint& film_n [[buffer(30)]], uint gid [[thread_position_in_grid]]) {
    if (gid >= film_n) return;
    uint i = (uint)gid;
    float o = layer[i] - H0[i];
    if (o > 0.0f) {
        R[i] = hal_add(R[i], o * wr);
        G[i] = hal_add(G[i], o * wg);
        B[i] = hal_add(B[i], o * wb);
    }
}

/* glow added with the strength at P[off] and the tint at P[off+1..3] (aura and bloom share this kernel) */
kernel void k_aura_apply(device float* R [[buffer(0)]], device float* G [[buffer(1)]], device float* B [[buffer(2)]], device const float* layer [[buffer(3)]], constant float* P [[buffer(4)]], constant int& off [[buffer(5)]], constant uint& film_n [[buffer(30)]], uint gid [[thread_position_in_grid]]) {
    if (gid >= film_n) return;
    uint i = (uint)gid;
    float a = layer[i] * P[off];
    R[i] += a * P[off + 1];
    G[i] += a * P[off + 2];
    B[i] += a * P[off + 3];
}

/* ------------------------------------------------------------------ negative colour & tone */
kernel void k_negcolor(device float* R [[buffer(0)]], device float* G [[buffer(1)]], device float* B [[buffer(2)]], constant float* P [[buffer(3)]], constant uint& film_n [[buffer(30)]], uint gid [[thread_position_in_grid]]) {
    if (gid >= film_n) return;
    uint i = (uint)gid;
    float nz = P[PI_NEG_NZ], fog = P[PI_NEG_FOG];
    float c[3];
    c[0] = R[i]; c[1] = G[i]; c[2] = B[i];
    gamutCompress(c, P[PI_NEG_GAMUT]);
    float tilt = tanh(stopsOf(luma3(c[0], c[1], c[2])) / 3.0f);
    for (int k = 0; k < 3; ++k) {
        float x = stopsOf(c[k]) * P[PI_STK_SLOPE + k] + P[PI_STK_CAST + k] * tilt * nz;
        c[k] = fromStops(x) + fog * 0.18f;
    }
    float xt = P[PI_STK_XT];
    float avg = (c[0] + c[1] + c[2]) * (1.0f / 3.0f);
    for (int k = 0; k < 3; ++k) c[k] = c[k] * (1.0f - xt) + avg * xt;
    float r0 = c[0], g0 = c[1], b0 = c[2];
    c[0] = P[PI_STK_MIX + 0] * r0 + P[PI_STK_MIX + 1] * g0 + P[PI_STK_MIX + 2] * b0;
    c[1] = P[PI_STK_MIX + 3] * r0 + P[PI_STK_MIX + 4] * g0 + P[PI_STK_MIX + 5] * b0;
    c[2] = P[PI_STK_MIX + 6] * r0 + P[PI_STK_MIX + 7] * g0 + P[PI_STK_MIX + 8] * b0;
    if (P[PI_STK_MONO] > 0.5f) {
        float Lm = P[PI_STK_MONOW] * c[0] + P[PI_STK_MONOW + 1] * c[1] + P[PI_STK_MONOW + 2] * c[2];
        c[0] = Lm; c[1] = Lm; c[2] = Lm;
    } else {
        float L = luma3(c[0], c[1], c[2]);
        float sat = P[PI_STK_SAT];
        for (int k = 0; k < 3; ++k) c[k] = L + (c[k] - L) * sat;
        float scomp = P[PI_STK_SATCOMP];
        if (scomp > 0.0f) {
            float mx = fmax(c[0], fmax(c[1], c[2])), mn = fmin(c[0], fmin(c[1], c[2]));
            float s = fmin((mx - mn) / fmax(mx, 1e-4f), 2.0f);
            float f = 1.0f / (1.0f + scomp * s);
            for (int k = 0; k < 3; ++k) c[k] = L + (c[k] - L) * f;
        }
        {   /* chroma floor (FilmEngine.h chromaFloor) */
            float m = fmax(c[0], fmax(c[1], c[2]));
            if (m > 1e-8f) {
                for (int k = 0; k < 3; ++k) {
                    float u = c[k] / (m * 0.03f);
                    if (u < 1.0f) c[k] = m * 0.03f * (0.3f + 0.7f * exp((u - 1.0f) / 0.7f));
                }
            }
        }
        float bleach = P[PI_STK_BLEACH];
        if (bleach > 0.0f) {
            float Lb = fromStops(stopsOf(fmax(L, 1e-6f)) * 1.35f);
            for (int k = 0; k < 3; ++k) c[k] = lerpf(c[k], Lb, 0.45f * bleach);
        }
    }
    R[i] = c[0]; G[i] = c[1]; B[i] = c[2];
}

/* ------------------------------------------------------------------ grain */
kernel void k_noise(device float* out [[buffer(0)]], constant uint& seedStatic [[buffer(1)]], constant uint& seedFrame [[buffer(2)]], constant float& a [[buffer(3)]], constant float& b [[buffer(4)]], constant uint& film_n [[buffer(30)]], uint gid [[thread_position_in_grid]]) {
    if (gid >= film_n) return;
    uint i = (uint)gid;
    out[i] = a == 0.0f ? b * gaussHash(seedFrame, i) : a * gaussHash(seedStatic, i) + b * gaussHash(seedFrame, i);
}

kernel void k_scale(device float* a [[buffer(0)]], constant float& g [[buffer(1)]], constant uint& film_n [[buffer(30)]], uint gid [[thread_position_in_grid]]) {
    if (gid >= film_n) return;
    uint i = (uint)gid;
    a[i] *= g;
}

/* grain: exposure-preserving shift table (FilmEngine.h GrainLut: 193 exposures x 24 grain sigmas per channel, bilinear) */
inline float grainLutAt(device const float* lut, int k, float x, float sg, constant float* P) {
    float fx = clampf((x - P[PI_GL_X0]) / P[PI_GL_DX], 0.0f, 192.0f);
    float fs = P[PI_GL_SMAX] > 0.0f ? clampf(sg / P[PI_GL_SMAX] * 23.0f, 0.0f, 23.0f) : 0.0f;
    int ix = (int)fx, is = (int)fs;
    ix = ix < 191 ? ix : 191; is = is < 22 ? is : 22;
    fx -= (float)ix; fs -= (float)is;
    int o = (k * 24 + is) * 193 + ix;
    float a = lut[o] + (lut[o + 1] - lut[o]) * fx, b = lut[o + 193] + (lut[o + 194] - lut[o + 193]) * fx;
    return a + (b - a) * fs;
}

kernel void k_grain_apply(device float* R [[buffer(0)]], device float* G [[buffer(1)]], device float* B [[buffer(2)]], device const float* nL [[buffer(3)]], device const float* nF [[buffer(4)]], device const float* nR [[buffer(5)]], device const float* nG [[buffer(6)]], device const float* nB [[buffer(7)]], device const float* sL [[buffer(8)]], device const float* sC [[buffer(9)]], device const float* glut [[buffer(10)]], constant float* P [[buffer(11)]], constant uint& film_n [[buffer(30)]], uint gid [[thread_position_in_grid]]) {
    if (gid >= film_n) return;
    uint i = (uint)gid;
    float c[3];
    c[0] = R[i]; c[1] = G[i]; c[2] = B[i];
    float lx = stopsOf(luma3(c[0], c[1], c[2]));
    float v = clampf(1.0f / (1.0f + exp(-(0.6f * lx - 0.2f))), 0.0f, 1.0f);
    float zg = v < 0.5f ? lerpf(P[PI_GR_TONE0], P[PI_GR_TONE1], v / 0.5f) : lerpf(P[PI_GR_TONE1], P[PI_GR_TONE2], (v - 0.5f) / 0.5f);
    float amp = P[PI_GR_AMP] * zg;
    float sat = P[PI_GR_SAT], norm = P[PI_GR_NORM], gb = P[PI_GR_GB];
    int hasColor = sat > 0.001f, hasStreak = P[PI_GR_HASSTREAK] > 0.5f;
    float dl = 0.67f + 0.18f * lx;
    float D = 0.03f + 0.1f * log(1.0f + exp(dl / 0.1f));
    float w = tanh(0.5756463f * D);
    float nl = sqrt(1.0f - w) * nL[i] + sqrt(w) * nF[i];
    float sa = P[PI_GR_STREAK];
    float sh[3];
    for (int k = 0; k < 3; ++k) sh[k] = grainLutAt(glut, k, stopsOf(c[k]), amp * P[PI_GR_CH0 + k], P);
    for (int k = 0; k < 3; ++k) {
        float nc = hasColor ? (k == 0 ? nR[i] : (k == 1 ? nG[i] : nB[i])) : 0.0f;
        float n = (nl * (1.0f - sat) + nc * sat) * norm;
        if (gb != 0.0f) n = n > 0.0f ? n * (1.0f + gb) : n * (1.0f - gb);
        float st = amp * P[PI_GR_CH0 + k] * n + sh[k];
        if (hasStreak) st += sa * sL[i] + sa * 0.5f * sC[i] * (k == 0 ? 1.0f : (k == 2 ? -1.0f : 0.0f));
        c[k] *= exp2(st);
    }
    R[i] = c[0]; G[i] = c[1]; B[i] = c[2];
}

/* one work-item per dust particle: x, y, radius, bright flag */
kernel void k_dust(device float* R [[buffer(0)]], device float* G [[buffer(1)]], device float* B [[buffer(2)]], device const float* parts [[buffer(3)]], constant float* P [[buffer(4)]], constant uint& film_n [[buffer(30)]], uint gid [[thread_position_in_grid]]) {
    if (gid >= film_n) return;
    uint n = (uint)gid;
    int x0 = (int)parts[4 * n], y0 = (int)parts[4 * n + 1];
    float rad = parts[4 * n + 2];
    int bright = parts[4 * n + 3] > 0.5f;
    int W = (int)P[PI_W], H = (int)P[PI_H];
    float strength = P[PI_DUST_STR];
    int r = (int)ceil(rad) + 1;
    int ya = y0 - r < 0 ? 0 : y0 - r, yb = y0 + r > H - 1 ? H - 1 : y0 + r;
    int xa = x0 - r < 0 ? 0 : x0 - r, xb = x0 + r > W - 1 ? W - 1 : x0 + r;
    for (int y = ya; y <= yb; ++y)
        for (int x = xa; x <= xb; ++x) {
            float d = sqrt((float)((x - x0) * (x - x0) + (y - y0) * (y - y0)));
            float w = clampf(1.0f - (d - rad * 0.5f) / (rad * 0.8f + 0.5f), 0.0f, 1.0f) * strength;
            if (w <= 0.0f) continue;
            uint i = (uint)(y * W + x);
            if (bright) { float add = w * 0.18f * 8.0f; R[i] += add; G[i] += add; B[i] += add; }
            else { float m = 1.0f - 0.85f * w; R[i] *= m; G[i] *= m; B[i] *= m; }
        }
}

/* ------------------------------------------------------------------ lab */
kernel void k_lab(device float* R [[buffer(0)]], device float* G [[buffer(1)]], device float* B [[buffer(2)]], constant float* P [[buffer(3)]], constant uint& film_n [[buffer(30)]], uint gid [[thread_position_in_grid]]) {
    if (gid >= film_n) return;
    uint i = (uint)gid;
    float c[3];
    c[0] = R[i]; c[1] = G[i]; c[2] = B[i];
    float Lx = stopsOf(luma3(c[0], c[1], c[2]));
    float split = P[PI_LAB_SPLIT_I];
    for (int k = 0; k < 3; ++k) {
        float x = stopsOf(c[k]) + P[PI_LAB_L0 + k];
        x += P[PI_LAB_PUSH] * 0.45f * (1.0f - smooth01(-5.0f, 1.0f, x));
        {   /* labContrastCurve (FilmEngine.h) */
            float ca = 1.0f + P[PI_LAB_CONTRAST] * 0.10f, cb = 1.0f + P[PI_LAB_CONTRAST] * 0.30f;
            x = ca * x + (cb - ca) * 0.5f * (log(1.0f + exp(-fabs(x) / 0.5f)) + fmax(x, 0.0f) / 0.5f - 0.69314718f);
        }
        if (split > 0.0f) {
            float t = Lx - P[PI_LAB_SPLIT_PIVOT];
            float at = fabs(t);
            float tt = at <= P[PI_LAB_SPLIT_DEAD] ? 0.0f : clampf((at - P[PI_LAB_SPLIT_DEAD]) / 4.0f, 0.0f, 1.0f);
            float sh = t < 0.0f ? tt : 0.0f, hi = t > 0.0f ? tt : 0.0f;
            x += split * (sh * P[PI_LAB_SPLIT_SH] - hi * P[PI_LAB_SPLIT_HI]) * P[PI_LAB_DV0 + k] * 0.9f;
        }
        c[k] = fromStops(x);
    }
    float mx = fmax(c[0], fmax(c[1], c[2])), mn = fmin(c[0], fmin(c[1], c[2]));
    float chroma = mx > 1e-6f ? clampf((mx - mn) / mx, 0.0f, 1.0f) : 0.0f;
    float L = luma3(c[0], c[1], c[2]);
    float rich = P[PI_LAB_RICH], vib = P[PI_LAB_VIB];
    float satGain = 1.0f + rich * 0.7f * (1.0f - chroma) * (1.0f - chroma);
    float skin = 0.0f;
    if (c[0] > c[1] && c[1] > c[2] && (c[0] - c[2]) > 1e-6f) {
        float r = (c[1] - c[2]) / (c[0] - c[2]);
        skin = smooth01(0.15f, 0.35f, r) * (1.0f - smooth01(0.55f, 0.75f, r));
    }
    if (vib >= 0.0f) satGain += vib * 0.9f * (1.0f - chroma) * (1.0f - 0.6f * skin);
    else satGain += vib;
    if (satGain < 0.0f) satGain = 0.0f;
    float dens = exp2(P[PI_LAB_DENS] * ((sqrt(chroma * chroma + 0.0025f) - 0.05f) * 1.0526315f) * 0.6f);
    R[i] = (L + (c[0] - L) * satGain) * dens;
    G[i] = (L + (c[1] - L) * satGain) * dens;
    B[i] = (L + (c[2] - L) * satGain) * dens;
}

/* ------------------------------------------------------------------ display: Rec.709 display code values -> the Output */
inline void dispEncode(float y0, float y1, float y2, constant float* P, thread float* e) {
    int disp = (int)P[PI_DISPLAY];
    if (disp == 0) { e[0] = y0; e[1] = y1; e[2] = y2; return; }
    float l0 = pow(y0 > 0.0f ? y0 : 0.0f, 2.4f), l1 = pow(y1 > 0.0f ? y1 : 0.0f, 2.4f), l2 = pow(y2 > 0.0f ? y2 : 0.0f, 2.4f);
    float hdr = P[PI_HDR];
    if (disp == 3 && hdr > 0.0f) {
        l0 *= 1.0f + hdr * 4.0f * l0 * l0 * l0 * l0;
        l1 *= 1.0f + hdr * 4.0f * l1 * l1 * l1 * l1;
        l2 *= 1.0f + hdr * 4.0f * l2 * l2 * l2 * l2;
    }
    float o0 = P[PI_TODISP + 0] * l0 + P[PI_TODISP + 1] * l1 + P[PI_TODISP + 2] * l2;
    float o1 = P[PI_TODISP + 3] * l0 + P[PI_TODISP + 4] * l1 + P[PI_TODISP + 5] * l2;
    float o2 = P[PI_TODISP + 6] * l0 + P[PI_TODISP + 7] * l1 + P[PI_TODISP + 8] * l2;
    o0 = o0 > 0.0f ? o0 : 0.0f; o1 = o1 > 0.0f ? o1 : 0.0f; o2 = o2 > 0.0f ? o2 : 0.0f;
    if (disp == 1) { e[0] = srgb_enc(o0); e[1] = srgb_enc(o1); e[2] = srgb_enc(o2); }
    else if (disp == 2) { e[0] = pow(o0, 1.0f / 2.6f); e[1] = pow(o1, 1.0f / 2.6f); e[2] = pow(o2, 1.0f / 2.6f); }
    else { e[0] = pq_enc(o0 * 203.0f); e[1] = pq_enc(o1 * 203.0f); e[2] = pq_enc(o2 * 203.0f); }
}

/* ------------------------------------------------------------------ output (HG / negative / print + display) */
kernel void k_output(device const float* R [[buffer(0)]], device const float* G [[buffer(1)]], device const float* B [[buffer(2)]], device const float* A [[buffer(3)]], device float* dst [[buffer(4)]], constant float* P [[buffer(5)]], constant uint& film_n [[buffer(30)]], uint gid [[thread_position_in_grid]]) {
    if (gid >= film_n) return;
    uint i = (uint)gid;
    int mode = (int)P[PI_MODE], sp = (int)P[PI_SRC];
    float c0 = R[i], c1 = G[i], c2 = B[i];
    int Wd = (int)P[PI_W], yy = (int)i / Wd, xx = (int)i - yy * Wd;
    size_t o = (size_t)yy * (size_t)(int)P[PI_DST_ROW] + 4 * (size_t)xx;
    dst[o + 3] = A[i];
    if (mode == 3) {
        dst[o] = srcEncode(sp, c0, P); dst[o + 1] = srcEncode(sp, c1, P); dst[o + 2] = srcEncode(sp, c2, P);
        return;
    }
    if (mode == 1) {
        dst[o] = lin2di(c0); dst[o + 1] = lin2di(c1); dst[o + 2] = lin2di(c2);
        return;
    }
    float tone = P[PI_PR_TONE], black = P[PI_PR_BLACK], rolloff = P[PI_PR_ROLLOFF];
    int tele = P[PI_PR_TELE] > 0.5f;
    float s = tanh(stopsOf(luma3(c0, c1, c2)) / 3.0f) * P[PI_PR_TILT];
    float cast0 = 0.25f * s, cast1 = s > 0.0f ? 0.06f * s : 0.0f, cast2 = -0.25f * s;
    float y0 = printY(tone, black, rolloff, tele, stopsOf(c0) + cast0);
    float y1 = printY(tone, black, rolloff, tele, stopsOf(c1) + cast1);
    float y2 = printY(tone, black, rolloff, tele, stopsOf(c2) + cast2);
    float L = luma3(y0, y1, y2), ps = P[PI_PR_SAT];
    y0 = L + (y0 - L) * ps; y1 = L + (y1 - L) * ps; y2 = L + (y2 - L) * ps;

    float e[3];
    dispEncode(y0, y1, y2, P, e);
    dst[o] = e[0]; dst[o + 1] = e[1]; dst[o + 2] = e[2];
}

/* ------------------------------------------------------------------ camcorder (Mode = Camcorder; see FilmEngine.h) */
inline float camcCurve(float x, float kp, float ped, float nat) {
    x = x > 0.0f ? x : 0.0f;
    float v = nat > 0.5f ? pow(x, 1.0f / 2.4f) : (x < 0.018f ? 4.5f * x : 1.099f * pow(x, 0.45f) - 0.099f);
    if (v > kp) v = kp + (1.0f - kp) * tanh((v - kp) / (1.0f - kp));
    v = v < 1.0f ? v : 1.0f;
    return ped + (1.0f - ped) * v;
}

/* video tone, then Y'CbCr in place: R = Y', G = Cb, B = Cr */
kernel void k_camc_video(device float* R [[buffer(0)]], device float* G [[buffer(1)]], device float* B [[buffer(2)]], constant float* P [[buffer(3)]], constant uint& film_n [[buffer(30)]], uint gid [[thread_position_in_grid]]) {
    if (gid >= film_n) return;
    uint i = (uint)gid;
    float kp = P[PI_CAMC_KP], ped = P[PI_CAMC_PED], nat = P[PI_CAMC_NAT];
    float r = camcCurve(R[i], kp, ped, nat), g = camcCurve(G[i], kp, ped, nat), b = camcCurve(B[i], kp, ped, nat);
    float y = 0.2126f * r + 0.7152f * g + 0.0722f * b;
    R[i] = y; G[i] = (b - y) / 1.8556f; B[i] = (r - y) / 1.5748f;
}

/* noise, interlace lines, saturation, back to R'G'B' and the Output */
kernel void k_camc_out(device const float* Y [[buffer(0)]], device const float* Cb [[buffer(1)]], device const float* Cr [[buffer(2)]], device const float* nY [[buffer(3)]], device const float* nCb [[buffer(4)]], device const float* nCr [[buffer(5)]], device const float* A [[buffer(6)]], device float* dst [[buffer(7)]], constant float* P [[buffer(8)]], constant uint& film_n [[buffer(30)]], uint gid [[thread_position_in_grid]]) {
    if (gid >= film_n) return;
    uint i = (uint)gid;
    int Wd = (int)P[PI_W], Hd = (int)P[PI_H], yy = (int)i / Wd, xx = (int)i - yy * Wd;
    size_t o = (size_t)yy * (size_t)(int)P[PI_DST_ROW] + 4 * (size_t)xx;
    float na = P[PI_CAMC_NA], cna = P[PI_CAMC_CNA], scan = P[PI_CAMC_SCAN], sat = P[PI_CAMC_SAT];
    float Yv = Y[i];
    float y = Yv;
    if (na > 0.0f) y += nY[i] * na * (1.0f - 0.6f * clampf(Yv, 0.0f, 1.0f));
    if (scan > 0.0f) { int line = (int)(((float)yy + 0.5f) * P[PI_CAMC_LINES] / (float)Hd); if (line & 1) y *= 1.0f - scan; }
    float cb = Cb[i] * sat, cr = Cr[i] * sat;
    if (cna > 0.0f) { cb += nCb[i] * cna; cr += nCr[i] * cna; }
    float r = y + 1.5748f * cr, b = y + 1.8556f * cb, g = (y - 0.2126f * r - 0.0722f * b) / 0.7152f;
    float e[3];
    dispEncode(clampf(r, 0.0f, 1.0f), clampf(g, 0.0f, 1.0f), clampf(b, 0.0f, 1.0f), P, e);
    dst[o] = e[0]; dst[o + 1] = e[1]; dst[o + 2] = e[2]; dst[o + 3] = A[i];
}

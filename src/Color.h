// CoGem Pro - colour spaces (matrices are derived from primaries, not hard-coded)
#pragma once
#include <cmath>
#include "Simd.h"

namespace film {

enum SourceSpace { SRC_DWG_DI = 0, SRC_LOGC3, SRC_LOGC4, SRC_SLOG3, SRC_LOG3G10, SRC_ACESCCT, SRC_REC709,
                   SRC_VLOG, SRC_CLOG2, SRC_CLOG3, SRC_FLOG, SRC_FLOG2, SRC_APPLELOG, SRC_BMDFILM5, SRC_SLOG3_SG3,
                   SRC_LINEAR709, SRC_ACESCG, SRC_SRGB,
                   SRC_SLOG2, SRC_NLOG, SRC_DLOG, SRC_LLOG, SRC_CLOG, SRC_COUNT };   // new entries are appended: saved projects keep their menu index
enum DisplaySpace { DISP_REC709 = 0, DISP_SRGB, DISP_P3D65, DISP_REC2020_PQ, DISP_COUNT };

struct M3 { double a[9]; };

inline M3 mul(const M3& A, const M3& B) {
    M3 r;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) {
            double s = 0;
            for (int k = 0; k < 3; ++k) s += A.a[i * 3 + k] * B.a[k * 3 + j];
            r.a[i * 3 + j] = s;
        }
    return r;
}

inline M3 inv(const M3& m) {
    const double* a = m.a;
    double c00 = a[4] * a[8] - a[5] * a[7], c01 = a[5] * a[6] - a[3] * a[8], c02 = a[3] * a[7] - a[4] * a[6];
    double det = a[0] * c00 + a[1] * c01 + a[2] * c02;
    double id = 1.0 / det;
    M3 r;
    r.a[0] = c00 * id;                         r.a[1] = (a[2] * a[7] - a[1] * a[8]) * id; r.a[2] = (a[1] * a[5] - a[2] * a[4]) * id;
    r.a[3] = c01 * id;                         r.a[4] = (a[0] * a[8] - a[2] * a[6]) * id; r.a[5] = (a[2] * a[3] - a[0] * a[5]) * id;
    r.a[6] = c02 * id;                         r.a[7] = (a[1] * a[6] - a[0] * a[7]) * id; r.a[8] = (a[0] * a[4] - a[1] * a[3]) * id;
    return r;
}

struct Prim { double r[2], g[2], b[2], w[2]; };

inline M3 rgbToXyz(const Prim& p) {
    double C[3][3];
    const double* xy[3] = {p.r, p.g, p.b};
    for (int j = 0; j < 3; ++j) {
        C[0][j] = xy[j][0] / xy[j][1];
        C[1][j] = 1.0;
        C[2][j] = (1.0 - xy[j][0] - xy[j][1]) / xy[j][1];
    }
    M3 P = {{C[0][0], C[0][1], C[0][2], C[1][0], C[1][1], C[1][2], C[2][0], C[2][1], C[2][2]}};
    double W[3] = {p.w[0] / p.w[1], 1.0, (1.0 - p.w[0] - p.w[1]) / p.w[1]};
    M3 Pi = inv(P);
    double S[3];
    for (int i = 0; i < 3; ++i) S[i] = Pi.a[i * 3] * W[0] + Pi.a[i * 3 + 1] * W[1] + Pi.a[i * 3 + 2] * W[2];
    M3 r;
    for (int i = 0; i < 3; ++i)
        for (int j = 0; j < 3; ++j) r.a[i * 3 + j] = C[i][j] * S[j];
    return r;
}

// Bradford chromatic adaptation between two white points (xy)
inline M3 bradford(const double* ws, const double* wd) {
    M3 MA = {{0.8951, 0.2664, -0.1614, -0.7502, 1.7135, 0.0367, 0.0389, -0.0685, 1.0296}};
    double S[3] = {ws[0] / ws[1], 1.0, (1 - ws[0] - ws[1]) / ws[1]};
    double D[3] = {wd[0] / wd[1], 1.0, (1 - wd[0] - wd[1]) / wd[1]};
    double cs[3], cd[3];
    for (int i = 0; i < 3; ++i) {
        cs[i] = MA.a[i * 3] * S[0] + MA.a[i * 3 + 1] * S[1] + MA.a[i * 3 + 2] * S[2];
        cd[i] = MA.a[i * 3] * D[0] + MA.a[i * 3 + 1] * D[1] + MA.a[i * 3 + 2] * D[2];
    }
    M3 G = {{cd[0] / cs[0], 0, 0, 0, cd[1] / cs[1], 0, 0, 0, cd[2] / cs[2]}};
    return mul(inv(MA), mul(G, MA));
}

struct ColorMats {
    M3 toWork[SRC_COUNT];      // source gamut -> Rec.709 working (linear)
    M3 workToDisp[DISP_COUNT]; // Rec.709 working -> display gamut (linear)
};

// Built once, on first use. Resolve renders on several threads at once: the table is a function-local static initialised by a
// function call, which C++11 guarantees to run exactly once and to be complete before any thread reads it (before, a plain
// "init" flag let a second thread read the matrices while the first was still writing them).
inline ColorMats makeColorMats();
inline const ColorMats& mats() {
    static const ColorMats cm = makeColorMats();
    return cm;
}
inline ColorMats makeColorMats() {
    ColorMats cm;
    {
        const double D65[2] = {0.3127, 0.3290};
        Prim p709 = {{0.640, 0.330}, {0.300, 0.600}, {0.150, 0.060}, {0.3127, 0.3290}};
        Prim dwg  = {{0.8000, 0.3130}, {0.1682, 0.9877}, {0.0790, -0.1155}, {0.3127, 0.3290}};
        Prim awg3 = {{0.6840, 0.3130}, {0.2210, 0.8480}, {0.0861, -0.1020}, {0.3127, 0.3290}};
        Prim awg4 = {{0.7347, 0.2653}, {0.1424, 0.8576}, {0.0991, -0.0308}, {0.3127, 0.3290}};
        Prim sg3c = {{0.766, 0.275}, {0.225, 0.800}, {0.089, -0.087}, {0.3127, 0.3290}};
        Prim rwg  = {{0.780308, 0.304253}, {0.121595, 1.493994}, {0.095612, -0.084589}, {0.3127, 0.3290}};
        Prim ap1  = {{0.713, 0.293}, {0.165, 0.830}, {0.128, 0.044}, {0.32168, 0.33767}};
        Prim p3   = {{0.680, 0.320}, {0.265, 0.690}, {0.150, 0.060}, {0.3127, 0.3290}};
        Prim r2020 = {{0.708, 0.292}, {0.170, 0.797}, {0.131, 0.046}, {0.3127, 0.3290}};

        Prim vgamut = {{0.730, 0.280}, {0.165, 0.840}, {0.100, -0.030}, {0.3127, 0.3290}};
        Prim cinema = {{0.740, 0.270}, {0.170, 1.140}, {0.080, -0.100}, {0.3127, 0.3290}};
        Prim sg3    = {{0.730, 0.280}, {0.140, 0.855}, {0.100, -0.050}, {0.3127, 0.3290}};
        Prim bmdwg  = {{0.7177215, 0.3171181}, {0.2280410, 0.8615690}, {0.1005841, -0.0820452}, {0.3127170, 0.3290312}};
        Prim dgamut = {{0.71, 0.31}, {0.21, 0.88}, {0.09, -0.08}, {0.3127, 0.3290}};   // DJI D-Gamut (white paper)

        M3 x709 = rgbToXyz(p709), i709 = inv(x709);
        // index order = SourceSpace; F-Gamut and Apple Log use the Rec.2020 primaries
        const Prim* src[SRC_COUNT] = {&dwg, &awg3, &awg4, &sg3c, &rwg, &ap1, &p709,
                                      &vgamut, &cinema, &cinema, &r2020, &r2020, &r2020, &bmdwg, &sg3,
                                      &p709, &ap1, &p709,
                                      &sg3, &r2020, &dgamut, &r2020, &cinema};   // S-Gamut = S-Gamut3 primaries; N-Log and L-Log = Rec.2020
        for (int i = 0; i < SRC_COUNT; ++i) {
            M3 ad = bradford(src[i]->w, D65);
            cm.toWork[i] = mul(i709, mul(ad, rgbToXyz(*src[i])));
        }
        const Prim* dsp[DISP_COUNT] = {&p709, &p709, &p3, &r2020};
        for (int i = 0; i < DISP_COUNT; ++i) cm.workToDisp[i] = mul(inv(rgbToXyz(*dsp[i])), x709);
    }
    return cm;
}

struct M3f { float a[9]; explicit M3f(const M3& m) { for (int i = 0; i < 9; ++i) a[i] = (float)m.a[i]; } };
FILM_INLINE void apply(const M3f& m, const F4* in, F4* out) {
    for (int c = 0; c < 3; ++c) out[c] = F4(m.a[c * 3]) * in[0] + F4(m.a[c * 3 + 1]) * in[1] + F4(m.a[c * 3 + 2]) * in[2];
}
inline void apply(const M3& m, const float* in, float* out) {
    out[0] = (float)(m.a[0] * in[0] + m.a[1] * in[1] + m.a[2] * in[2]);
    out[1] = (float)(m.a[3] * in[0] + m.a[4] * in[1] + m.a[5] * in[2]);
    out[2] = (float)(m.a[6] * in[0] + m.a[7] * in[1] + m.a[8] * in[2]);
}

// ---------------------------------------------------------------- transfer functions
// (the common ones as templates: one float, or F4 for four pixels)
template <class F> FILM_INLINE F di2lin(F v) { return vselect(vgt(v, F(0.02740668f)), vexp2(v * F(1.0f / 0.07329248f) - F(7.0f)) - F(0.0075f), v * F(1.0f / 10.44426855f)); }
template <class F> FILM_INLINE F lin2di(F l) { return vselect(vgt(l, F(0.00262409f)), (vlog2(vmax(l, F(0.00262409f)) + F(0.0075f)) + F(7.0f)) * F(0.07329248f), l * F(10.44426855f)); }

template <class F> FILM_INLINE F logc3_dec(F v) {
    return vselect(vgt(v, F(0.149656f)), (vexp2((v - F(0.385537f)) * F(3.32192809f / 0.247190f)) - F(0.052272f)) * F(1.0f / 5.555556f), (v - F(0.092809f)) * F(1.0f / 5.367655f));
}
template <class F> FILM_INLINE F logc3_enc(F l) {
    return vselect(vgt(l, F(0.010591f)), F(0.247190f * 0.30102999f) * vlog2(F(5.555556f) * vmax(l, F(0.0f)) + F(0.052272f)) + F(0.385537f), F(5.367655f) * l + F(0.092809f));
}

struct LogC4K {
    double a, b, c, s, t;
    LogC4K() {
        a = (262144.0 - 16.0) / 117.45; b = (1023.0 - 95.0) / 1023.0; c = 95.0 / 1023.0;
        s = (7.0 * std::log(2.0) * std::pow(2.0, 7.0 - 14.0 * c / b)) / (a * b);
        t = (std::pow(2.0, 14.0 * (-c / b) + 6.0) - 64.0) / a;
    }
};
inline float logc4_dec(float e) {
    static const LogC4K k;
    const float a = (float)k.a, b = (float)k.b, c = (float)k.c, s = (float)k.s, t = (float)k.t;
    return e >= 0 ? (fastExp2(14.0f * (e - c) / b + 6.0f) - 64.0f) / a : e * s + t;
}
inline float logc4_enc(float x) {
    static const LogC4K k;
    const float a = (float)k.a, b = (float)k.b, c = (float)k.c, s = (float)k.s, t = (float)k.t;
    return x >= t ? (fastLog2(a * x + 64.0f) - 6.0f) / 14.0f * b + c : (x - t) / s;
}

template <class F> FILM_INLINE F slog3_dec(F v) {
    return vselect(vgt(F(171.2102946929f / 1023.0f), v), (v * F(1023.0f) - F(95.0f)) * F(0.01125f / (171.2102946929f - 95.0f)),
                   vexp2((v * F(1023.0f) - F(420.0f)) * F(3.32192809f / 261.5f)) * F(0.19f) - F(0.01f));
}
template <class F> FILM_INLINE F slog3_enc(F l) {
    return vselect(vgt(F(0.01125f), l), (l * F((171.2102946929f - 95.0f) / 0.01125f) + F(95.0f)) * F(1.0f / 1023.0f),
                   (F(420.0f) + vlog2((vmax(l, F(0.0f)) + F(0.01f)) * F(1.0f / 0.19f)) * F(0.30102999f * 261.5f)) * F(1.0f / 1023.0f));
}

inline float l3g10_dec(float y) { return y < 0 ? y / 15.1927f - 0.01f : (fastExp2(y / 0.224282f * 3.32192809f) - 1.0f) / 155.975327f - 0.01f; }
inline float l3g10_enc(float l) { float x = l + 0.01f; return x < 0 ? x * 15.1927f : 0.224282f * 0.30102999f * fastLog2(x * 155.975327f + 1.0f); }

inline float cct_dec(float v) { return v <= 0.155251141552511f ? (v - 0.0729055341958355f) / 10.5402377416545f : fastExp2(v * 17.52f - 9.72f); }
inline float cct_enc(float l) { return l <= 0.0078125f ? 10.5402377416545f * l + 0.0729055341958355f : (fastLog2(l) + 9.72f) / 17.52f; }

template <class F> FILM_INLINE F powPos(F v, float e) { return vselect(vgt(v, F(1e-30f)), vexp2(vlog2(vmax(v, F(1e-30f))) * F(e)), F(0.0f)); }   // v^e, 0 for v <= 0
template <class F> FILM_INLINE F g24_dec(F v) { return powPos(v, 2.4f); }
template <class F> FILM_INLINE F g24_enc(F l) { return powPos(l, 1.0f / 2.4f); }

// ---- more camera log curves (constants from the manufacturers' published specifications)
// Panasonic V-Log
inline float vlog_dec(float y) { return y < 0.181f ? (y - 0.125f) / 5.6f : fastExp2((y - 0.598206f) / 0.241514f * 3.32192809f) - 0.00873f; }
inline float vlog_enc(float x) { return x < 0.01f ? 5.6f * x + 0.125f : 0.241514f * 0.30102999f * fastLog2(x + 0.00873f) + 0.598206f; }
// Canon Log / Log 2 / Log 3 (Canon v1.2 constants, normalised 10-bit code values; colour-science canon.py).
// Defined on scene light where 90 % white = 1.0, hence the 0.9 factor (18 % grey = 0.18 here).
// 18 % grey: Canon Log 0.34339 (351), Canon Log 2 0.39825 (407), Canon Log 3 0.34339 (351).
inline float clog_dec(float y) {
    const float x = y < 0.12512248f ? -(fastExp2((0.12512248f - y) / 0.45310179f * 3.32192809f) - 1.0f) / 10.1596f
                                    :  (fastExp2((y - 0.12512248f) / 0.45310179f * 3.32192809f) - 1.0f) / 10.1596f;
    return x * 0.9f;
}
inline float clog_enc(float l) {
    const float x = l / 0.9f;
    return x < 0.0f ? 0.12512248f - 0.45310179f * 0.30102999f * fastLog2(-x * 10.1596f + 1.0f)
                    : 0.45310179f * 0.30102999f * fastLog2(x * 10.1596f + 1.0f) + 0.12512248f;
}
inline float clog2_dec(float y) {
    const float x = y < 0.092864125f ? -(fastExp2((0.092864125f - y) / 0.24136077f * 3.32192809f) - 1.0f) / 87.09937546f
                                     :  (fastExp2((y - 0.092864125f) / 0.24136077f * 3.32192809f) - 1.0f) / 87.09937546f;
    return x * 0.9f;
}
inline float clog2_enc(float l) {
    const float x = l / 0.9f;
    return x < 0.0f ? 0.092864125f - 0.24136077f * 0.30102999f * fastLog2(-x * 87.09937546f + 1.0f)
                    : 0.24136077f * 0.30102999f * fastLog2(x * 87.09937546f + 1.0f) + 0.092864125f;
}
inline float clog3_dec(float y) {
    float x;
    if (y < 0.097465473f) x = -(fastExp2((0.12783901f - y) / 0.36726845f * 3.32192809f) - 1.0f) / 14.98325f;
    else if (y <= 0.15277891f) x = (y - 0.12512219f) / 1.9754798f;
    else x = (fastExp2((y - 0.12240537f) / 0.36726845f * 3.32192809f) - 1.0f) / 14.98325f;
    return x * 0.9f;
}
inline float clog3_enc(float l) {
    const float x = l / 0.9f;
    if (x < -0.014f) return -0.36726845f * 0.30102999f * fastLog2(-x * 14.98325f + 1.0f) + 0.12783901f;
    if (x <= 0.014f) return 1.9754798f * x + 0.12512219f;
    return 0.36726845f * 0.30102999f * fastLog2(x * 14.98325f + 1.0f) + 0.12240537f;
}
// Fujifilm F-Log / F-Log2
inline float flog_dec(float y) { return y < 0.100537775223865f ? (y - 0.092864f) / 8.735631f : fastExp2((y - 0.790453f) / 0.344676f * 3.32192809f) / 0.555556f - 0.009468f / 0.555556f; }
inline float flog_enc(float x) { return x < 0.00089f ? 8.735631f * x + 0.092864f : 0.344676f * 0.30102999f * fastLog2(0.555556f * x + 0.009468f) + 0.790453f; }
inline float flog2_dec(float y) { return y < 0.100686685370811f ? (y - 0.092864f) / 8.799461f : fastExp2((y - 0.384316f) / 0.245281f * 3.32192809f) / 5.555556f - 0.064829f / 5.555556f; }
inline float flog2_enc(float x) { return x < 0.000889f ? 8.799461f * x + 0.092864f : 0.245281f * 0.30102999f * fastLog2(5.555556f * x + 0.064829f) + 0.384316f; }
// Apple Log
inline float applelog_dec(float p) {
    const float R0 = -0.05641088f, Rt = 0.01f, c = 47.28711236f, beta = 0.00964052f, gamma = 0.08550479f, delta = 0.69336945f;
    const float Pt = c * (Rt - R0) * (Rt - R0);
    if (p >= Pt) return fastExp2((p - delta) / gamma) - beta;
    if (p >= 0.0f) return std::sqrt(p / c) + R0;
    return R0;
}
inline float applelog_enc(float r) {
    const float R0 = -0.05641088f, Rt = 0.01f, c = 47.28711236f, beta = 0.00964052f, gamma = 0.08550479f, delta = 0.69336945f;
    if (r >= Rt) return gamma * fastLog2(r + beta) + delta;
    if (r > R0) return c * (r - R0) * (r - R0);
    return 0.0f;
}
// Blackmagic Design Film Generation 5
inline float bmd5_dec(float y) {
    const float A = 0.08692876065491224f, B = 0.005494072432257808f, C = 0.5300133392291939f, D = 8.283605932402494f, E = 0.09246575342465753f;
    return y < D * 0.005f + E ? (y - E) / D : fastExp((y - C) / A) - B;
}
inline float bmd5_enc(float x) {
    const float A = 0.08692876065491224f, B = 0.005494072432257808f, C = 0.5300133392291939f, D = 8.283605932402494f, E = 0.09246575342465753f;
    return x < 0.005f ? D * x + E : A * 0.69314718f * fastLog2(x + B) + C;
}
// Sony S-Log2 (S-Log2 technical summary; colour-science sony.py): S-Log on 155/219 scaled light, 90 % white reflection
// normalisation, video-range code values. 18 % grey = 0.33953 (347).
inline float slog2_dec(float v) {
    const float y = (v * 1023.0f - 64.0f) / 876.0f;
    const float t = y >= 0.030001222851889303f ? fastExp2((y - 0.646596f) / 0.432699f * 3.32192809f) - 0.037584f
                                               : (y - 0.030001222851889303f) / 5.0f;
    return t * 0.9f * (219.0f / 155.0f);
}
inline float slog2_enc(float l) {
    const float t = l * (155.0f / 219.0f) / 0.9f;
    const float y = t >= 0.0f ? 0.432699f * 0.30102999f * fastLog2(t + 0.037584f) + 0.646596f : t * 5.0f + 0.030001222851889303f;
    return (64.0f + 876.0f * y) / 1023.0f;
}
// Nikon N-Log (N-Log specification 1.0.0): 10-bit code / 1023. 18 % grey = 0.36367 (372).
inline float nlog_dec(float v) {
    if (v < 452.0f / 1023.0f) { const float r = v * (1023.0f / 650.0f); return r * r * r - 0.0075f; }
    return fastExp((v * 1023.0f - 619.0f) / 150.0f);
}
inline float nlog_enc(float l) {
    if (l < 0.328f) { const float a = l + 0.0075f; return 650.0f / 1023.0f * (a > 0.0f ? fastExp2(fastLog2(a) * (1.0f / 3.0f)) : -fastExp2(fastLog2(-a) * (1.0f / 3.0f))); }
    return (150.0f * 0.69314718f * fastLog2(l) + 619.0f) / 1023.0f;
}
// DJI D-Log (D-Log / D-Gamut white paper). 18 % grey = 0.39876 (408).
inline float dlog_dec(float y) { return y <= 0.14f ? (y - 0.0929f) / 6.025f : (fastExp2((3.89616f * y - 2.27752f) * 3.32192809f) - 0.0108f) / 0.9892f; }
inline float dlog_enc(float x) { return x <= 0.0078f ? 6.025f * x + 0.0929f : 0.256663f * 0.30102999f * fastLog2(x * 0.9892f + 0.0108f) + 0.584555f; }
// Leica L-Log (L-Log reference manual). 18 % grey = 0.43531 (445).
inline float llog_dec(float y) { return y <= 0.138f ? (y - 0.09f) / 8.0f : (fastExp2((y - 0.6f) / 0.27f * 3.32192809f) - 0.0115f) / 1.3f; }
inline float llog_enc(float x) { return x <= 0.006f ? 8.0f * x + 0.09f : 0.27f * 0.30102999f * fastLog2(1.3f * x + 0.0115f) + 0.6f; }
inline float srgb_dec(float v) { return v <= 0.04045f ? v / 12.92f : fastExp2(fastLog2((v + 0.055f) / 1.055f) * 2.4f); }

inline float srcDecode(int s, float v) {
    switch (s) {
        case SRC_DWG_DI: return di2lin(v);
        case SRC_LOGC3: return logc3_dec(v);
        case SRC_LOGC4: return logc4_dec(v);
        case SRC_SLOG3: case SRC_SLOG3_SG3: return slog3_dec(v);
        case SRC_LOG3G10: return l3g10_dec(v);
        case SRC_ACESCCT: return cct_dec(v);
        case SRC_VLOG: return vlog_dec(v);
        case SRC_CLOG2: return clog2_dec(v);
        case SRC_CLOG3: return clog3_dec(v);
        case SRC_FLOG: return flog_dec(v);
        case SRC_FLOG2: return flog2_dec(v);
        case SRC_APPLELOG: return applelog_dec(v);
        case SRC_BMDFILM5: return bmd5_dec(v);
        case SRC_LINEAR709: case SRC_ACESCG: return v;
        case SRC_SRGB: return srgb_dec(v);
        case SRC_SLOG2: return slog2_dec(v);
        case SRC_NLOG: return nlog_dec(v);
        case SRC_DLOG: return dlog_dec(v);
        case SRC_LLOG: return llog_dec(v);
        case SRC_CLOG: return clog_dec(v);
        default: return g24_dec(v);
    }
}
inline float srcEncode(int s, float l) {
    switch (s) {
        case SRC_DWG_DI: return lin2di(l);
        case SRC_LOGC3: return logc3_enc(l);
        case SRC_LOGC4: return logc4_enc(l);
        case SRC_SLOG3: case SRC_SLOG3_SG3: return slog3_enc(l);
        case SRC_LOG3G10: return l3g10_enc(l);
        case SRC_ACESCCT: return cct_enc(l);
        case SRC_VLOG: return vlog_enc(l);
        case SRC_CLOG2: return clog2_enc(l);
        case SRC_CLOG3: return clog3_enc(l);
        case SRC_FLOG: return flog_enc(l);
        case SRC_FLOG2: return flog2_enc(l);
        case SRC_APPLELOG: return applelog_enc(l);
        case SRC_BMDFILM5: return bmd5_enc(l);
        case SRC_LINEAR709: case SRC_ACESCG: return l;
        case SRC_SRGB: return l > 0.0031308f ? 1.055f * fastExp2(fastLog2(l) * (1.0f / 2.4f)) - 0.055f : 12.92f * l;
        case SRC_SLOG2: return slog2_enc(l);
        case SRC_NLOG: return nlog_enc(l);
        case SRC_DLOG: return dlog_enc(l);
        case SRC_LLOG: return llog_enc(l);
        case SRC_CLOG: return clog_enc(l);
        default: return g24_enc(l);
    }
}
// four pixels: the most used sources together, the others one by one
FILM_INLINE F4 srcDecode(int s, F4 v) {
    switch (s) {
        case SRC_DWG_DI: return di2lin(v);
        case SRC_LOGC3: return logc3_dec(v);
        case SRC_SLOG3: case SRC_SLOG3_SG3: return slog3_dec(v);
        case SRC_REC709: return g24_dec(v);
        case SRC_LINEAR709: case SRC_ACESCG: return v;
        default: break;
    }
    float t[4]; store4(t, v); for (int i = 0; i < 4; ++i) t[i] = srcDecode(s, t[i]);
    return load4(t);
}
FILM_INLINE F4 srcEncode(int s, F4 v) {
    switch (s) {
        case SRC_DWG_DI: return lin2di(v);
        case SRC_LOGC3: return logc3_enc(v);
        case SRC_SLOG3: case SRC_SLOG3_SG3: return slog3_enc(v);
        case SRC_REC709: return g24_enc(v);
        case SRC_LINEAR709: case SRC_ACESCG: return v;
        default: break;
    }
    float t[4]; store4(t, v); for (int i = 0; i < 4; ++i) t[i] = srcEncode(s, t[i]);
    return load4(t);
}

// ---------------------------------------------------------------- display encodings (input: display-linear, 1.0 = reference white)
template <class F> FILM_INLINE F srgb_enc(F l) {
    l = vmax(l, F(0.0f));
    return vselect(vgt(l, F(0.0031308f)), F(1.055f) * powPos(l, 1.0f / 2.4f) - F(0.055f), F(12.92f) * l);
}
inline float pq_enc(float nits) {
    const float m1 = 0.1593017578125f, m2 = 78.84375f, c1 = 0.8359375f, c2 = 18.8515625f, c3 = 18.6875f;
    float y = std::pow((nits > 0 ? nits : 0.0f) / 10000.0f, m1);
    return std::pow((c1 + c2 * y) / (1.0f + c3 * y), m2);
}

} // namespace film

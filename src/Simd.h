// CoGem Pro - four floats at a time for the CPU engine's per-pixel stages and small blurs.
// SSE2 on x86-64 (every 64-bit PC has it), NEON on Apple silicon, plain arrays elsewhere. Only what the engine needs.
// The same names work on one float, so a formula written as a template (PhysicalFilm.h, grainDensity) serves both.
// The functions here never use a fused multiply-add, so a pixel's result does not depend on its position in a group of four.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include "FastMath.h"

#if defined(__SSE2__) || defined(_M_X64) || defined(_M_AMD64)
#define FILM_SIMD_SSE2 1
#include <emmintrin.h>
#elif defined(__aarch64__) && defined(__ARM_NEON)
#define FILM_SIMD_NEON 1
#include <arm_neon.h>
#endif

namespace film {

#if defined(FILM_SIMD_SSE2)
struct F4 { __m128 v; F4() {} F4(__m128 a) : v(a) {} F4(float a) : v(_mm_set1_ps(a)) {} };
struct M4 { __m128 v; };                                         // comparison mask
FILM_INLINE F4 load4(const float* p) { return _mm_loadu_ps(p); }
FILM_INLINE void store4(float* p, F4 a) { _mm_storeu_ps(p, a.v); }
FILM_INLINE F4 operator+(F4 a, F4 b) { return _mm_add_ps(a.v, b.v); }
FILM_INLINE F4 operator-(F4 a, F4 b) { return _mm_sub_ps(a.v, b.v); }
FILM_INLINE F4 operator*(F4 a, F4 b) { return _mm_mul_ps(a.v, b.v); }
FILM_INLINE F4 operator/(F4 a, F4 b) { return _mm_div_ps(a.v, b.v); }
// (NaN: vmax / vmin return the second operand, like "a > b ? a : b")
FILM_INLINE F4 vmax(F4 a, F4 b) { return _mm_max_ps(a.v, b.v); }
FILM_INLINE F4 vmin(F4 a, F4 b) { return _mm_min_ps(a.v, b.v); }
FILM_INLINE F4 vsqrt(F4 a) { return _mm_sqrt_ps(a.v); }
FILM_INLINE F4 vabs(F4 a) { return _mm_and_ps(a.v, _mm_castsi128_ps(_mm_set1_epi32(0x7FFFFFFF))); }
FILM_INLINE M4 vgt(F4 a, F4 b) { M4 m; m.v = _mm_cmpgt_ps(a.v, b.v); return m; }
FILM_INLINE bool vany(M4 m) { return _mm_movemask_ps(m.v) != 0; }
FILM_INLINE F4 vselect(M4 m, F4 a, F4 b) { return _mm_or_ps(_mm_and_ps(m.v, a.v), _mm_andnot_ps(m.v, b.v)); }   // m ? a : b
// x in +-126: 2^floor(x), and the fraction
FILM_INLINE F4 pow2floor4(F4 x, F4& frac) {
    __m128i i = _mm_cvttps_epi32(x.v);
    i = _mm_add_epi32(i, _mm_castps_si128(_mm_cmpgt_ps(_mm_cvtepi32_ps(i), x.v)));      // truncated -> floor
    frac = _mm_sub_ps(x.v, _mm_cvtepi32_ps(i));
    return _mm_castsi128_ps(_mm_slli_epi32(_mm_add_epi32(i, _mm_set1_epi32(127)), 23));
}
// x > 0: exponent, and the mantissa in [1, 2)
FILM_INLINE F4 exponent4(F4 x, F4& mant) {
    const __m128i i = _mm_castps_si128(x.v);
    mant = _mm_castsi128_ps(_mm_or_si128(_mm_and_si128(i, _mm_set1_epi32(0x007FFFFF)), _mm_set1_epi32(0x3F800000)));
    return _mm_cvtepi32_ps(_mm_sub_epi32(_mm_srli_epi32(i, 23), _mm_set1_epi32(127)));
}
// whole part of x >= 0 (as table positions), and the fraction
FILM_INLINE void index4(F4 x, int32_t* idx, F4& frac) {
    const __m128i i = _mm_cvttps_epi32(x.v);
    _mm_storeu_si128((__m128i*)idx, i);
    frac = _mm_sub_ps(x.v, _mm_cvtepi32_ps(i));
}
// rows a, b, c, d of four floats -> columns
FILM_INLINE void transpose4(const float* a, const float* b, const float* c, const float* d, F4& c0, F4& c1, F4& c2, F4& c3) {
    __m128 r0 = _mm_loadu_ps(a), r1 = _mm_loadu_ps(b), r2 = _mm_loadu_ps(c), r3 = _mm_loadu_ps(d);
    _MM_TRANSPOSE4_PS(r0, r1, r2, r3);
    c0 = r0; c1 = r1; c2 = r2; c3 = r3;
}
#elif defined(FILM_SIMD_NEON)
struct F4 { float32x4_t v; F4() {} F4(float32x4_t a) : v(a) {} F4(float a) : v(vdupq_n_f32(a)) {} };
struct M4 { uint32x4_t v; };
FILM_INLINE F4 load4(const float* p) { return vld1q_f32(p); }
FILM_INLINE void store4(float* p, F4 a) { vst1q_f32(p, a.v); }
FILM_INLINE F4 operator+(F4 a, F4 b) { return vaddq_f32(a.v, b.v); }
FILM_INLINE F4 operator-(F4 a, F4 b) { return vsubq_f32(a.v, b.v); }
FILM_INLINE F4 operator*(F4 a, F4 b) { return vmulq_f32(a.v, b.v); }
FILM_INLINE F4 operator/(F4 a, F4 b) { return vdivq_f32(a.v, b.v); }
FILM_INLINE F4 vmax(F4 a, F4 b) { return vbslq_f32(vcgtq_f32(a.v, b.v), a.v, b.v); }
FILM_INLINE F4 vmin(F4 a, F4 b) { return vbslq_f32(vcltq_f32(a.v, b.v), a.v, b.v); }
FILM_INLINE F4 vsqrt(F4 a) { return vsqrtq_f32(a.v); }
FILM_INLINE F4 vabs(F4 a) { return vabsq_f32(a.v); }
FILM_INLINE M4 vgt(F4 a, F4 b) { M4 m; m.v = vcgtq_f32(a.v, b.v); return m; }
FILM_INLINE bool vany(M4 m) { return vmaxvq_u32(m.v) != 0; }
FILM_INLINE F4 vselect(M4 m, F4 a, F4 b) { return vbslq_f32(m.v, a.v, b.v); }
FILM_INLINE F4 pow2floor4(F4 x, F4& frac) {
    const int32x4_t i = vcvtmq_s32_f32(x.v);
    frac = vsubq_f32(x.v, vcvtq_f32_s32(i));
    return vreinterpretq_f32_s32(vshlq_n_s32(vaddq_s32(i, vdupq_n_s32(127)), 23));
}
FILM_INLINE F4 exponent4(F4 x, F4& mant) {
    const uint32x4_t i = vreinterpretq_u32_f32(x.v);
    mant = vreinterpretq_f32_u32(vorrq_u32(vandq_u32(i, vdupq_n_u32(0x007FFFFFu)), vdupq_n_u32(0x3F800000u)));
    return vcvtq_f32_s32(vsubq_s32(vreinterpretq_s32_u32(vshrq_n_u32(i, 23)), vdupq_n_s32(127)));
}
FILM_INLINE void index4(F4 x, int32_t* idx, F4& frac) {
    const int32x4_t i = vcvtq_s32_f32(x.v);
    vst1q_s32(idx, i);
    frac = vsubq_f32(x.v, vcvtq_f32_s32(i));
}
FILM_INLINE void transpose4(const float* a, const float* b, const float* c, const float* d, F4& c0, F4& c1, F4& c2, F4& c3) {
    const float32x4x2_t t0 = vtrnq_f32(vld1q_f32(a), vld1q_f32(b)), t1 = vtrnq_f32(vld1q_f32(c), vld1q_f32(d));
    c0 = vcombine_f32(vget_low_f32(t0.val[0]), vget_low_f32(t1.val[0]));
    c1 = vcombine_f32(vget_low_f32(t0.val[1]), vget_low_f32(t1.val[1]));
    c2 = vcombine_f32(vget_high_f32(t0.val[0]), vget_high_f32(t1.val[0]));
    c3 = vcombine_f32(vget_high_f32(t0.val[1]), vget_high_f32(t1.val[1]));
}
#else
struct F4 { float v[4]; F4() {} F4(float a) { for (int i = 0; i < 4; ++i) v[i] = a; } };
struct M4 { bool v[4]; };
#define FILM_F4_EACH(expr) F4 r; for (int i = 0; i < 4; ++i) r.v[i] = (expr); return r;
FILM_INLINE F4 load4(const float* p) { FILM_F4_EACH(p[i]) }
FILM_INLINE void store4(float* p, F4 a) { for (int i = 0; i < 4; ++i) p[i] = a.v[i]; }
FILM_INLINE F4 operator+(F4 a, F4 b) { FILM_F4_EACH(a.v[i] + b.v[i]) }
FILM_INLINE F4 operator-(F4 a, F4 b) { FILM_F4_EACH(a.v[i] - b.v[i]) }
FILM_INLINE F4 operator*(F4 a, F4 b) { FILM_F4_EACH(a.v[i] * b.v[i]) }
FILM_INLINE F4 operator/(F4 a, F4 b) { FILM_F4_EACH(a.v[i] / b.v[i]) }
FILM_INLINE F4 vmax(F4 a, F4 b) { FILM_F4_EACH(a.v[i] > b.v[i] ? a.v[i] : b.v[i]) }
FILM_INLINE F4 vmin(F4 a, F4 b) { FILM_F4_EACH(a.v[i] < b.v[i] ? a.v[i] : b.v[i]) }
FILM_INLINE F4 vsqrt(F4 a) { FILM_F4_EACH(std::sqrt(a.v[i])) }
FILM_INLINE F4 vabs(F4 a) { FILM_F4_EACH(std::fabs(a.v[i])) }
FILM_INLINE M4 vgt(F4 a, F4 b) { M4 r; for (int i = 0; i < 4; ++i) r.v[i] = a.v[i] > b.v[i]; return r; }
FILM_INLINE bool vany(M4 m) { return m.v[0] || m.v[1] || m.v[2] || m.v[3]; }
FILM_INLINE F4 vselect(M4 m, F4 a, F4 b) { FILM_F4_EACH(m.v[i] ? a.v[i] : b.v[i]) }
FILM_INLINE F4 pow2floor4(F4 x, F4& frac) {
    F4 r;
    for (int i = 0; i < 4; ++i) {
        const float f = std::floor(x.v[i]); frac.v[i] = x.v[i] - f;
        const uint32_t b = (uint32_t)((int)f + 127) << 23; std::memcpy(&r.v[i], &b, 4);
    }
    return r;
}
FILM_INLINE F4 exponent4(F4 x, F4& mant) {
    F4 r;
    for (int i = 0; i < 4; ++i) {
        uint32_t b; std::memcpy(&b, &x.v[i], 4);
        r.v[i] = (float)((int)(b >> 23) - 127);
        b = (b & 0x007FFFFFu) | 0x3F800000u; std::memcpy(&mant.v[i], &b, 4);
    }
    return r;
}
FILM_INLINE void index4(F4 x, int32_t* idx, F4& frac) { for (int i = 0; i < 4; ++i) { idx[i] = (int32_t)x.v[i]; frac.v[i] = x.v[i] - (float)idx[i]; } }
FILM_INLINE void transpose4(const float* a, const float* b, const float* c, const float* d, F4& c0, F4& c1, F4& c2, F4& c3) {
    const float* r[4] = {a, b, c, d};
    for (int i = 0; i < 4; ++i) { c0.v[i] = r[i][0]; c1.v[i] = r[i][1]; c2.v[i] = r[i][2]; c3.v[i] = r[i][3]; }
}
#undef FILM_F4_EACH
#endif

// ---- unsigned integers, for the noise hash
#if defined(FILM_SIMD_SSE2)
struct U4 { __m128i v; U4() {} U4(__m128i a) : v(a) {} U4(uint32_t a) : v(_mm_set1_epi32((int)a)) {} };
FILM_INLINE U4 ramp4(uint32_t a) { return _mm_add_epi32(_mm_set1_epi32((int)a), _mm_set_epi32(3, 2, 1, 0)); }   // a, a + 1, a + 2, a + 3
FILM_INLINE U4 operator+(U4 a, U4 b) { return _mm_add_epi32(a.v, b.v); }
FILM_INLINE U4 operator^(U4 a, U4 b) { return _mm_xor_si128(a.v, b.v); }
FILM_INLINE U4 operator&(U4 a, U4 b) { return _mm_and_si128(a.v, b.v); }
FILM_INLINE U4 shr4(U4 a, int n) { return _mm_srl_epi32(a.v, _mm_cvtsi32_si128(n)); }
FILM_INLINE U4 operator*(U4 a, U4 b) {
    const __m128i e = _mm_mul_epu32(a.v, b.v), o = _mm_mul_epu32(_mm_srli_epi64(a.v, 32), _mm_srli_epi64(b.v, 32));
    return _mm_unpacklo_epi32(_mm_shuffle_epi32(e, _MM_SHUFFLE(0, 0, 2, 0)), _mm_shuffle_epi32(o, _MM_SHUFFLE(0, 0, 2, 0)));
}
FILM_INLINE F4 toFloat4(U4 a) { return _mm_cvtepi32_ps(a.v); }         // a < 2^31
#elif defined(FILM_SIMD_NEON)
struct U4 { uint32x4_t v; U4() {} U4(uint32x4_t a) : v(a) {} U4(uint32_t a) : v(vdupq_n_u32(a)) {} };
FILM_INLINE U4 ramp4(uint32_t a) { const uint32_t t[4] = {a, a + 1u, a + 2u, a + 3u}; return vld1q_u32(t); }
FILM_INLINE U4 operator+(U4 a, U4 b) { return vaddq_u32(a.v, b.v); }
FILM_INLINE U4 operator^(U4 a, U4 b) { return veorq_u32(a.v, b.v); }
FILM_INLINE U4 operator&(U4 a, U4 b) { return vandq_u32(a.v, b.v); }
FILM_INLINE U4 shr4(U4 a, int n) { return vshlq_u32(a.v, vdupq_n_s32(-n)); }
FILM_INLINE U4 operator*(U4 a, U4 b) { return vmulq_u32(a.v, b.v); }
FILM_INLINE F4 toFloat4(U4 a) { return vcvtq_f32_u32(a.v); }
#else
struct U4 { uint32_t v[4]; U4() {} U4(uint32_t a) { for (int i = 0; i < 4; ++i) v[i] = a; } };
#define FILM_U4_EACH(expr) U4 r; for (int i = 0; i < 4; ++i) r.v[i] = (expr); return r;
FILM_INLINE U4 ramp4(uint32_t a) { FILM_U4_EACH(a + (uint32_t)i) }
FILM_INLINE U4 operator+(U4 a, U4 b) { FILM_U4_EACH(a.v[i] + b.v[i]) }
FILM_INLINE U4 operator^(U4 a, U4 b) { FILM_U4_EACH(a.v[i] ^ b.v[i]) }
FILM_INLINE U4 operator&(U4 a, U4 b) { FILM_U4_EACH(a.v[i] & b.v[i]) }
FILM_INLINE U4 shr4(U4 a, int n) { FILM_U4_EACH(a.v[i] >> n) }
FILM_INLINE U4 operator*(U4 a, U4 b) { FILM_U4_EACH(a.v[i] * b.v[i]) }
FILM_INLINE F4 toFloat4(U4 a) { F4 r; for (int i = 0; i < 4; ++i) r.v[i] = (float)a.v[i]; return r; }
#undef FILM_U4_EACH
#endif

FILM_INLINE F4 vclamp(F4 x, F4 lo, F4 hi) { return vmin(vmax(x, lo), hi); }

// FastMath.h fastLog2 / fastExp2 / fastExp, same polynomials and operation order
FILM_INLINE F4 vlog2(F4 x) {                                     // x > 0 and finite
    F4 m; const F4 e = exponent4(x, m);
    return e + (F4(-3.02835821f) + m * (F4(6.06598625f) + m * (F4(-5.26435571f) + m * (F4(3.21903383f) + m * (F4(-1.23435409f) + m * (F4(0.26688026f) + m * F4(-0.02482766f)))))));
}
FILM_INLINE F4 vexp2(F4 x) {
    F4 f; const F4 s = pow2floor4(vclamp(x, F4(-126.0f), F4(126.0f)), f);
    return (F4(0.99999977f) + f * (F4(0.69315677f) + f * (F4(0.24013173f) + f * (F4(0.05587651f) + f * (F4(0.00894060f) + f * F4(0.00189438f)))))) * s;
}
FILM_INLINE F4 vexp(F4 x) { return vexp2(x * F4(1.44269504f)); }

// one float
FILM_INLINE float vmax(float a, float b) { return a > b ? a : b; }
FILM_INLINE float vmin(float a, float b) { return a < b ? a : b; }
FILM_INLINE float vsqrt(float a) { return std::sqrt(a); }
FILM_INLINE float vabs(float a) { return std::fabs(a); }
FILM_INLINE bool vgt(float a, float b) { return a > b; }
FILM_INLINE bool vany(bool m) { return m; }
FILM_INLINE float vselect(bool m, float a, float b) { return m ? a : b; }
FILM_INLINE float vclamp(float x, float lo, float hi) { return vmin(vmax(x, lo), hi); }
FILM_INLINE float vlog2(float x) { return fastLog2(x); }
FILM_INLINE float vexp2(float x) { return fastExp2(x); }
FILM_INLINE float vexp(float x) { return fastExp(x); }

// FastMath.h fastTanh
template <class F> FILM_INLINE F vtanh(F x) { return F(1.0f) - F(2.0f) / (vexp2(vclamp(x, F(-9.0f), F(9.0f)) * F(2.88539008f)) + F(1.0f)); }

// four interleaved RGBA pixels <-> channels
FILM_INLINE void loadRGBA(const float* p, F4& r, F4& g, F4& b, F4& a) { transpose4(p, p + 4, p + 8, p + 12, r, g, b, a); }
FILM_INLINE void storeRGBA(float* p, F4 r, F4 g, F4 b, F4 a) {
    float t[16]; store4(t, r); store4(t + 4, g); store4(t + 8, b); store4(t + 12, a);
    F4 c[4]; transpose4(t, t + 4, t + 8, t + 12, c[0], c[1], c[2], c[3]);
    for (int i = 0; i < 4; ++i) store4(p + 4 * i, c[i]);
}

// n of 4 (n < 4: the last pixels of a range)
FILM_INLINE F4 loadN(const float* p, int n) {
    if (n == 4) return load4(p);
    float t[4] = {0.0f, 0.0f, 0.0f, 0.0f}; for (int i = 0; i < n; ++i) t[i] = p[i];
    return load4(t);
}
FILM_INLINE void storeN(float* p, F4 a, int n) {
    if (n == 4) { store4(p, a); return; }
    float t[4]; store4(t, a); for (int i = 0; i < n; ++i) p[i] = t[i];
}
// body(i, n) for i = i0, i0 + 4, ... with n = 4, and once more with n = 1 .. 3 for what is left
template <class Body> FILM_INLINE void forFours(size_t i0, size_t i1, const Body& body) {
    size_t i = i0;
    for (; i + 4 <= i1; i += 4) body(i, 4);
    if (i < i1) body(i, (int)(i1 - i));
}

} // namespace film

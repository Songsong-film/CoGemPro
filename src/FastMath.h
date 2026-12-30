// CoGem Pro - fast log2 / exp2 / tanh for the CPU path (abs. error < 6e-6 in log2, < 3e-7 relative in exp2)
#pragma once
#include <cstdint>
#include <cstring>

// No fused multiply-add behind our back: clang (macOS on Apple silicon) fuses a * b + c in plain float code but not across the
// four-pixel operators of Simd.h, so one pixel at a time and four at a time would round differently.
#if defined(__clang__)
#pragma STDC FP_CONTRACT OFF
#endif

#if defined(_MSC_VER)
#define FILM_INLINE __forceinline
#elif defined(__GNUC__) || defined(__clang__)
#define FILM_INLINE inline __attribute__((always_inline))
#else
#define FILM_INLINE inline
#endif

namespace film {

// x must be > 0 and finite
FILM_INLINE float fastLog2(float x) {
    uint32_t i; std::memcpy(&i, &x, 4);
    const float e = (float)((int)(i >> 23) - 127);
    i = (i & 0x007FFFFFu) | 0x3F800000u;
    float m; std::memcpy(&m, &i, 4);          // mantissa in [1,2)
    const float p = -3.02835821f + m * (6.06598625f + m * (-5.26435571f + m * (3.21903383f + m * (-1.23435409f + m * (0.26688026f + m * -0.02482766f)))));
    return e + p;
}

FILM_INLINE float fastExp2(float x) {
    x = x < -126.0f ? -126.0f : (x > 126.0f ? 126.0f : x);
    int i = (int)x;
    if ((float)i > x) --i;                    // floor
    const float f = x - (float)i;
    const float p = 0.99999977f + f * (0.69315677f + f * (0.24013173f + f * (0.05587651f + f * (0.00894060f + f * 0.00189438f))));
    uint32_t b = (uint32_t)(i + 127) << 23;
    float s; std::memcpy(&s, &b, 4);
    return p * s;
}

FILM_INLINE float fastExp(float x) { return fastExp2(x * 1.44269504f); }

FILM_INLINE float fastTanh(float x) {
    x = x < -9.0f ? -9.0f : (x > 9.0f ? 9.0f : x);
    return 1.0f - 2.0f / (fastExp2(x * 2.88539008f) + 1.0f);
}

} // namespace film

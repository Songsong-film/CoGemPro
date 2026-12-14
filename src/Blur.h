// CoGem Pro - fast separable gaussian approximation (3x box blur), multithreaded
#pragma once
#include <vector>
#include <cmath>
#include <cstring>
#include <cstddef>
#include "Parallel.h"

#ifndef FILM_RESTRICT
#if defined(_MSC_VER) || defined(__GNUC__) || defined(__clang__)
#define FILM_RESTRICT __restrict
#else
#define FILM_RESTRICT
#endif
#endif

namespace film {

inline int boxRadius(float sigma) {
    if (sigma < 0.35f) return 0;
    return (int)std::floor((std::sqrt(4.0f * sigma * sigma + 1.0f) - 1.0f) * 0.5f + 0.5f);
}

// fr: fractional radius. The window is [-r, r] (weight 1) plus weight fr on the two taps at +-(r+1); fr = 0 is the plain box.
// One running sum per line, in double, and so is each step's difference (in float, a step past a very bright pixel lost the
// dim ones' digits for the rest of the line). The pixels whose window stays inside the line (all but r + 1 at each end) run without the edge clamps;
// the arithmetic is the same for every pixel, so the result does not depend on that split.
inline void boxH(const float* in, float* out, int W, int H, int r, float fr = 0.0f) {
    const float inv = 1.0f / ((float)(2 * r + 1) + 2.0f * fr);
    const double frd = (double)fr;
    const bool frac = fr > 0.0f;
    // interior: x - r - 1 >= 0 and x + r + 1 <= W - 1
    const int xm0 = r + 1 < W ? r + 1 : W, xm1 = W - r - 2 >= xm0 ? W - r - 2 : xm0 - 1;
    parallelFor((size_t)H, [=](size_t y0, size_t y1) {
        for (size_t y = y0; y < y1; ++y) {
            const float* a = in + y * (size_t)W;
            float* o = out + y * (size_t)W;
            auto cl = [W](int k) { return k < 0 ? 0 : (k >= W ? W - 1 : k); };
            double s = 0;
            for (int k = -r; k <= r; ++k) s += a[cl(k)];
            auto edge = [&](int x) {
                double v = s;
                if (frac) v += frd * ((double)a[cl(x - r - 1)] + (double)a[cl(x + r + 1)]);
                o[x] = (float)(v * inv);
                s += (double)a[cl(x + r + 1)] - (double)a[cl(x - r)];
            };
            int x = 0;
            for (; x < xm0; ++x) edge(x);
            if (frac) {
                for (; x <= xm1; ++x) {
                    double v = s;
                    v += frd * ((double)a[x - r - 1] + (double)a[x + r + 1]);
                    o[x] = (float)(v * inv);
                    s += (double)a[x + r + 1] - (double)a[x - r];
                }
            } else {
                for (; x <= xm1; ++x) {
                    o[x] = (float)(s * inv);
                    s += (double)a[x + r + 1] - (double)a[x - r];
                }
            }
            for (; x < W; ++x) edge(x);
        }
    }, 8);
}

// vertical pass: the image is split into column bands, each band keeps its own running sums (one per column, in double).
// Both loops (with and without the fractional taps) are plain element-wise loops over the band that the compiler vectorises.
inline void boxV(const float* in, float* out, int W, int H, int r, float fr = 0.0f) {
    const float inv = 1.0f / ((float)(2 * r + 1) + 2.0f * fr);
    const double invd = (double)inv, frd = (double)fr;
    parallelFor((size_t)W, [=](size_t x0, size_t x1) {
        const size_t bw = x1 - x0;
        std::vector<double> csv(bw, 0.0);
        double* FILM_RESTRICT cs = csv.data();
        for (int k = -r; k <= r; ++k) {
            const float* FILM_RESTRICT a = in + (size_t)(k < 0 ? 0 : (k >= H ? H - 1 : k)) * W + x0;
            for (size_t x = 0; x < bw; ++x) cs[x] += a[x];
        }
        for (int y = 0; y < H; ++y) {
            float* FILM_RESTRICT o = out + (size_t)y * W + x0;
            const float* FILM_RESTRICT add = in + (size_t)((y + r + 1) >= H ? H - 1 : (y + r + 1)) * W + x0;
            const float* FILM_RESTRICT sub = in + (size_t)((y - r) < 0 ? 0 : (y - r)) * W + x0;
            if (fr > 0.0f) {
                const float* FILM_RESTRICT lo = in + (size_t)((y - r - 1) < 0 ? 0 : (y - r - 1)) * W + x0;
                for (size_t x = 0; x < bw; ++x) { o[x] = (float)((cs[x] + frd * ((double)lo[x] + (double)add[x])) * invd); cs[x] += (double)add[x] - (double)sub[x]; }
            } else
            for (size_t x = 0; x < bw; ++x) {
                o[x] = (float)(cs[x] * invd);
                cs[x] += (double)add[x] - (double)sub[x];
            }
        }
    }, 64);
}

// The 3-pass box blur (H, V, H, V, H, V; an axis with radius 0 is skipped) from src into dst. The passes alternate between dst
// and tmp so the last one lands in dst: no copies between passes. src may be dst (in place); otherwise src is only read.
// Every pass computes exactly what it did when each pass was copied back, so the result is unchanged.
inline void boxPasses(const float* src, float* dst, float* tmp, int W, int H, int rx, float fx, int ry, float fy) {
    const bool hx = rx > 0 || fx > 0.0f, hy = ry > 0 || fy > 0.0f;
    const int k = 3 * ((hx ? 1 : 0) + (hy ? 1 : 0));
    const size_t bytes = sizeof(float) * (size_t)W * H;
    if (k == 0) { if (src != dst) std::memcpy(dst, src, bytes); return; }
    const bool copyBack = src == dst && (k & 1);          // in place with an odd number of passes: finish in tmp, copy once
    const float* cur = src;
    for (int i = 1; i <= k; ++i) {
        float* out = copyBack ? ((i & 1) ? tmp : dst) : (((k - i) & 1) ? tmp : dst);
        const bool horiz = hx && (!hy || (i & 1));        // H first, then V, alternating
        if (horiz) boxH(cur, out, W, H, rx, fx); else boxV(cur, out, W, H, ry, fy);
        cur = out;
    }
    if (copyBack) std::memcpy(dst, tmp, bytes);
}

// gaussian approximation with whole-number box radii from sigma; tmp must be the same size as the plane
inline void gaussBlur(const float* src, float* dst, float* tmp, int W, int H, float sx, float sy) {
    int rx = boxRadius(sx), ry = boxRadius(sy);
    if (rx > W - 1) rx = W - 1;
    if (ry > H - 1) ry = H - 1;
    boxPasses(src, dst, tmp, W, H, rx, 0.0f, ry, 0.0f);
}
// in-place blur of a W*H plane
inline void gaussBlur(float* a, float* tmp, int W, int H, float sx, float sy) { gaussBlur(a, a, tmp, W, H, sx, sy); }

// split a real box radius into whole part + fraction (clamped to the line length)
inline void splitRadius(float rr, int len, int& r, float& f) {
    if (!(rr > 0.0f)) rr = 0.0f;
    r = (int)std::floor(rr); f = rr - (float)r;
    if (r > len - 1) { r = len - 1; f = 0.0f; }
}


// Wide blurs of smooth signals (halation, aura, coarse acutance) run on a reduced-resolution copy: ~f^2 times cheaper.
inline int blurDownFactor(float sx, float sy, int W, int H) {
    const float s = sx < sy ? sx : sy;
    int f = 1;
    while (f < 8 && s / (float)(f * 2) >= 3.0f) f *= 2;
    if (f > 1) {
        const size_t w = (size_t)(W + f - 1) / f, h = (size_t)(H + f - 1) / f;
        if (2 * w * h > (size_t)W * H) f = 1;      // scratch plane must hold two reduced planes
    }
    return f;
}

inline void downBox(const float* in, float* out, int W, int H, int w, int h, int f) {
    parallelFor((size_t)h, [=](size_t y0, size_t y1) {
        for (size_t y = y0; y < y1; ++y)
            for (int x = 0; x < w; ++x) {
                const int xa = x * f, ya = (int)y * f, xb = xa + f < W ? xa + f : W, yb = ya + f < H ? ya + f : H;
                float s = 0.0f;
                for (int yy = ya; yy < yb; ++yy)
                    for (int xx = xa; xx < xb; ++xx) s += in[(size_t)yy * W + xx];
                out[y * (size_t)w + x] = s / (float)((xb - xa) * (yb - ya));
            }
    }, 4);
}

inline void upBilinear(const float* in, float* out, int W, int H, int w, int h, int f) {
    parallelFor((size_t)H, [=](size_t y0, size_t y1) {
        for (size_t y = y0; y < y1; ++y) {
            const float sy = ((float)y + 0.5f) / (float)f - 0.5f;
            const int ya0 = (int)std::floor(sy);
            const float fy = sy - (float)ya0;
            const int ya = ya0 < 0 ? 0 : (ya0 > h - 1 ? h - 1 : ya0), yb = ya0 + 1 < 0 ? 0 : (ya0 + 1 > h - 1 ? h - 1 : ya0 + 1);
            for (int x = 0; x < W; ++x) {
                const float sx = ((float)x + 0.5f) / (float)f - 0.5f;
                const int xa0 = (int)std::floor(sx);
                const float fx = sx - (float)xa0;
                const int xa = xa0 < 0 ? 0 : (xa0 > w - 1 ? w - 1 : xa0), xb = xa0 + 1 < 0 ? 0 : (xa0 + 1 > w - 1 ? w - 1 : xa0 + 1);
                const float top = in[(size_t)ya * w + xa] + (in[(size_t)ya * w + xb] - in[(size_t)ya * w + xa]) * fx;
                const float bot = in[(size_t)yb * w + xa] + (in[(size_t)yb * w + xb] - in[(size_t)yb * w + xa]) * fx;
                out[y * (size_t)W + x] = top + (bot - top) * fy;
            }
        }
    }, 4);
}

// same result as gaussBlur() up to the (tiny) loss of detail from working at 1/f resolution; tmp holds >= W*H floats.
// src -> dst (src may be dst); src is only read, so a source plane can be blurred into several layers without copying it first.
inline void gaussBlurFast(const float* src, float* dst, float* tmp, int W, int H, float sx, float sy) {
    const int f = blurDownFactor(sx, sy, W, H);
    if (f == 1) { gaussBlur(src, dst, tmp, W, H, sx, sy); return; }
    const int w = (W + f - 1) / f, h = (H + f - 1) / f;
    float* sm = tmp;
    float* sm2 = tmp + (size_t)w * h;
    downBox(src, sm, W, H, w, h, f);
    gaussBlur(sm, sm2, w, h, sx / (float)f, sy / (float)f);
    upBilinear(sm, dst, W, H, w, h, f);
}
inline void gaussBlurFast(float* a, float* tmp, int W, int H, float sx, float sy) { gaussBlurFast(a, a, tmp, W, H, sx, sy); }

// energy (sum of squared taps) of the 3x box blur applied on white noise along one axis
inline float boxKernelEnergy(int r) {
    if (r <= 0) return 1.0f;
    const int w = 2 * r + 1;
    std::vector<double> k(1, 1.0);
    for (int p = 0; p < 3; ++p) {
        std::vector<double> o(k.size() + (size_t)w - 1, 0.0);
        for (size_t i = 0; i < k.size(); ++i)
            for (int j = 0; j < w; ++j) o[i + (size_t)j] += k[i] / w;
        k.swap(o);
    }
    double s = 0;
    for (size_t i = 0; i < k.size(); ++i) s += k[i] * k[i];
    return (float)s;
}

// same for a box with fractional radius (weights f, 1 ... 1, f)
inline float boxKernelEnergyF(int r, float f) {
    if (f <= 0.0f) return boxKernelEnergy(r);
    std::vector<double> base((size_t)(2 * r + 3), 1.0);
    base.front() = f; base.back() = f;
    double sum = 0; for (size_t i = 0; i < base.size(); ++i) sum += base[i];
    for (size_t i = 0; i < base.size(); ++i) base[i] /= sum;
    std::vector<double> k = base;
    for (int p = 1; p < 3; ++p) {
        std::vector<double> o(k.size() + base.size() - 1, 0.0);
        for (size_t i = 0; i < k.size(); ++i)
            for (size_t j = 0; j < base.size(); ++j) o[i + j] += k[i] * base[j];
        k.swap(o);
    }
    double s = 0;
    for (size_t i = 0; i < k.size(); ++i) s += k[i] * k[i];
    return (float)s;
}

// ---- grain Size > 1: crisp particles instead of a smudge. The blurred noise A gets an edge boost  A + g * (A - blur2(A)),
//      which keeps the clump size but sharpens the clump edges. These helpers give the gain that brings the result back to unit variance.
inline std::vector<double> convolve1(const std::vector<double>& a, const std::vector<double>& b) {
    std::vector<double> o(a.size() + b.size() - 1, 0.0);
    for (size_t i = 0; i < a.size(); ++i)
        for (size_t j = 0; j < b.size(); ++j) o[i + j] += a[i] * b[j];
    return o;
}
// 1D kernel of the 3-pass box with radius r + fraction f (odd length, centred)
inline std::vector<double> boxKernel3(int r, float f) {
    std::vector<double> base;
    if (f > 0.0f) { base.assign((size_t)(2 * r + 3), 1.0); base.front() = f; base.back() = f; }
    else base.assign((size_t)(2 * r + 1), 1.0);
    double s = 0; for (size_t i = 0; i < base.size(); ++i) s += base[i];
    for (size_t i = 0; i < base.size(); ++i) base[i] /= s;
    std::vector<double> k = base;
    for (int p = 1; p < 3; ++p) k = convolve1(k, base);
    return k;
}
inline double dotCentered(const std::vector<double>& a, const std::vector<double>& b) {
    const long ca = (long)(a.size() - 1) / 2, cb = (long)(b.size() - 1) / 2;
    double s = 0;
    for (long i = 0; i < (long)a.size(); ++i) { const long j = i - ca + cb; if (j >= 0 && j < (long)b.size()) s += a[(size_t)i] * b[(size_t)j]; }
    return s;
}
// A is unit-variance noise blurred with (rx,fx / ry,fy); B = A blurred again with (sx,gx / sy,gy).
// Returns the gain that makes  A + gam * (A - B)  unit variance again.
inline float edgeBoostGain(int rx, float fx, int ry, float fy, int sx, float gx, int sy, float gy, float gam) {
    double e1[2], c[2], e21[2];
    const int   r[2] = {rx, ry}, s[2] = {sx, sy};
    const float f[2] = {fx, fy}, g[2] = {gx, gy};
    for (int a = 0; a < 2; ++a) {
        const std::vector<double> k1 = boxKernel3(r[a], f[a]), k2 = boxKernel3(s[a], g[a]), k21 = convolve1(k2, k1);
        e1[a] = dotCentered(k1, k1); c[a] = dotCentered(k1, k21); e21[a] = dotCentered(k21, k21);
    }
    const double E1 = e1[0] * e1[1], C = c[0] * c[1], E21 = e21[0] * e21[1], q = gam;
    const double E = (1 + q) * (1 + q) * E1 - 2 * q * (1 + q) * C + q * q * E21;
    return (float)std::sqrt(E1 / E);
}

inline float noiseGainF(int rx, float fx, int ry, float fy) {
    return 1.0f / std::sqrt(boxKernelEnergyF(rx, fx) * boxKernelEnergyF(ry, fy));
}

// gain that restores unit variance after gaussBlur() of unit white noise (analytic, ignores image edges)
inline float noiseGain(float sx, float sy, int W, int H) {
    int rx = boxRadius(sx), ry = boxRadius(sy);
    if (rx > W - 1) rx = W - 1;
    if (ry > H - 1) ry = H - 1;
    return 1.0f / std::sqrt(boxKernelEnergy(rx) * boxKernelEnergy(ry));
}

} // namespace film

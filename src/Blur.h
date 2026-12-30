// CoGem Pro - fast separable gaussian approximation (3x box blur), multithreaded
// The blur is always three box passes per axis. How they are worked out depends on the radius, not what they compute: small radii
// as one weighted sum per axis (the three boxes multiplied out: BoxFir, also used by the GPU), wide ones as three running sums.
#pragma once
#include <vector>
#include <cmath>
#include <cstring>
#include <cstddef>
#include <algorithm>
#include "Parallel.h"
#include "Simd.h"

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
// One box pass over a line with a running sum, in double, and so is each step's difference (in float, a step past a very bright
// pixel lost the dim ones' digits for the rest of the line). The pixels whose window stays inside the line (all but r + 1 at each
// end) run without the edge clamps; the arithmetic is the same for every pixel, so the result does not depend on that split.
inline void boxLine(const float* FILM_RESTRICT a, float* FILM_RESTRICT o, int W, int r, float fr) {
    const float inv = 1.0f / ((float)(2 * r + 1) + 2.0f * fr);
    const double frd = (double)fr;
    const bool frac = fr > 0.0f;
    // interior: x - r - 1 >= 0 and x + r + 1 <= W - 1
    const int xm0 = r + 1 < W ? r + 1 : W, xm1 = W - r - 2 >= xm0 ? W - r - 2 : xm0 - 1;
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

// The three horizontal passes, line by line: each line goes through all three while it is in the cache. in may be out.
inline void boxH3(const float* in, float* out, int W, int H, int r, float fr) {
    parallelFor((size_t)H, [=](size_t y0, size_t y1) {
        std::vector<float> t((size_t)W * 2);
        float* t1 = t.data(); float* t2 = t1 + W;
        for (size_t y = y0; y < y1; ++y) {
            boxLine(in + y * (size_t)W, t1, W, r, fr);
            boxLine(t1, t2, W, r, fr);
            boxLine(t2, out + y * (size_t)W, W, r, fr);
        }
    }, 8);
}

// The three vertical passes in one sweep down the image, a band of columns at a time. Every pass keeps its own running sums (one
// per column, in double); passes 2 and 3 follow r + 1 rows behind the one before, whose last 2r + 3 rows wait in a small ring that
// stays in the cache (before: six passes over the whole plane, each reading and writing all of it). in may be out: a row is written
// only when no pass needs the source there any more.
inline void boxV3(const float* in, float* out, int W, int H, int r, float fr) {
    const float inv = 1.0f / ((float)(2 * r + 1) + 2.0f * fr);
    const double invd = (double)inv, frd = (double)fr;
    const size_t kBand = 256;
    parallelFor(((size_t)W + kBand - 1) / kBand, [=](size_t b0, size_t b1) {
        const int ring = 2 * r + 3;
        std::vector<double> csv(3 * kBand);
        std::vector<float> rv(2 * (size_t)ring * kBand);
        for (size_t b = b0; b < b1; ++b) {
            const size_t x0 = b * kBand, bw = std::min((size_t)W, x0 + kBand) - x0;
            auto clampY = [H](int y) { return y < 0 ? 0 : (y >= H ? H - 1 : y); };
            // row y of what pass p (0, 1, 2) reads: the image, or the ring the pass before writes
            auto rowOf = [&](int p, int y) -> const float* {
                y = clampY(y);
                return p == 0 ? in + (size_t)y * W + x0 : &rv[((size_t)(p - 1) * ring + (size_t)(y % ring)) * kBand];
            };
            int next[3] = {0, 0, 0};                            // the next row of each pass
            auto step = [&](int p) {
                const int y = next[p]++;
                double* FILM_RESTRICT cs = &csv[(size_t)p * kBand];
                if (y == 0) {
                    for (size_t x = 0; x < bw; ++x) cs[x] = 0.0;
                    for (int k = -r; k <= r; ++k) { const float* FILM_RESTRICT a = rowOf(p, k); for (size_t x = 0; x < bw; ++x) cs[x] += a[x]; }
                }
                float* FILM_RESTRICT o = p == 2 ? out + (size_t)y * W + x0 : &rv[((size_t)p * ring + (size_t)(y % ring)) * kBand];
                const float* FILM_RESTRICT add = rowOf(p, y + r + 1);
                const float* FILM_RESTRICT sub = rowOf(p, y - r);
                if (fr > 0.0f) {
                    const float* FILM_RESTRICT lo = rowOf(p, y - r - 1);
                    for (size_t x = 0; x < bw; ++x) { o[x] = (float)((cs[x] + frd * ((double)lo[x] + (double)add[x])) * invd); cs[x] += (double)add[x] - (double)sub[x]; }
                } else {
                    for (size_t x = 0; x < bw; ++x) { o[x] = (float)(cs[x] * invd); cs[x] += (double)add[x] - (double)sub[x]; }
                }
            };
            for (int t = 0; t < H + 2 * (r + 1); ++t) {         // pass p runs row t - p (r + 1)
                if (t < H) step(0);
                if (t >= r + 1 && t - (r + 1) < H) step(1);
                if (t >= 2 * (r + 1)) step(2);
            }
        }
    }, 1);
}

// ---- small radii: the three passes multiplied out
// The 3-pass box as one weighted sum of 2m + 1 pixels (m = 3r, or 3 (r + 1) with a fractional radius). Within m of an end of the
// line the edge pixel is repeated in every pass, so these pixels have weights of their own: row k (0 .. m) holds the weights of
// the pixel at distance k from the end over the 2m + 1 pixels at that end; row m is the kernel of every pixel further in. The sum
// is the three passes exactly (up to rounding), edges included. The GPU uses the same table (k_firH / k_firV).
struct BoxFir {
    int m;                       // 0: no blur
    std::vector<float> w;        // (m + 1) rows of 2m + 1 weights, times gain
    const float* row(int k) const { return &w[(size_t)k * (size_t)(2 * m + 1)]; }
};
inline int boxFirReach(int r, float fr) { return 3 * (fr > 0.0f ? r + 1 : r); }
inline BoxFir makeBoxFir(int r, float fr, float gain = 1.0f) {
    BoxFir k; const int m = boxFirReach(r, fr), n = 2 * m + 1;
    k.m = m;
    k.w.assign((size_t)(m + 1) * n, 0.0f);
    const double inv = 1.0 / ((double)(2 * r + 1) + 2.0 * (double)fr);
    const int e = fr > 0.0f ? r + 1 : r;
    std::vector<double> a((size_t)n + 2 * e + 1), b(a.size());
    for (int x = 0; x <= m; ++x) {
        // the weight that pixel x of the last pass gives each source pixel: spread it back through the three passes
        std::fill(a.begin(), a.end(), 0.0); a[(size_t)x] = (double)gain;
        for (int p = 0; p < 3; ++p) {
            std::fill(b.begin(), b.end(), 0.0);
            for (int i = 0; i < n; ++i) {
                if (a[(size_t)i] == 0.0) continue;
                for (int j = -e; j <= e; ++j) b[(size_t)std::max(i + j, 0)] += a[(size_t)i] * inv * (fr > 0.0f && (j == -e || j == e) ? (double)fr : 1.0);
            }
            a.swap(b);
        }
        for (int i = 0; i < n; ++i) k.w[(size_t)x * n + i] = (float)a[(size_t)i];
    }
    return k;
}
// the table's row and first source pixel for pixel x of a line of n (n >= 2m + 1); flip: the far end, read the weights backwards
inline void boxFirAt(int x, int n, int m, int& row, int& first, bool& flip) {
    const int e = n - 1 - x;
    flip = e < x && e < m;
    row = std::min(std::min(x, e), m);
    first = std::min(std::max(x - m, 0), n - 1 - 2 * m);
}
// a[0 .. W-1] -> o (another line)
inline void firLine(const float* FILM_RESTRICT a, float* FILM_RESTRICT o, int W, const BoxFir& k) {
    const int m = k.m, n = 2 * m + 1;
    auto edge = [&](int x) {
        int row, first; bool flip; boxFirAt(x, W, m, row, first, flip);
        const float* w = k.row(row); float s = 0.0f;
        for (int t = 0; t < n; ++t) s += w[flip ? n - 1 - t : t] * a[first + t];
        o[x] = s;
    };
    for (int x = 0; x < m; ++x) edge(x);
    const float* w = k.row(m) + m;                              // centre; the kernel is symmetric
    const int x1 = W - m;                                       // interior: m .. x1 - 1
    auto four = [&](int x) {
        const float* p = a + x;
        F4 s = F4(w[0]) * load4(p);
        for (int j = 1; j <= m; ++j) s = s + F4(w[j]) * (load4(p - j) + load4(p + j));
        store4(o + x, s);
    };
    if (x1 - m >= 4) {
        int x = m;
        for (; x + 4 <= x1; x += 4) four(x);
        if (x < x1) four(x1 - 4);
    } else {
        for (int x = m; x < x1; ++x) edge(x);
    }
    for (int x = x1; x < W; ++x) edge(x);
}
// one output row from the 2m + 1 rows in rows[]; w: their weights (row m of the table: symmetric)
inline void firRows(const float* const* rows, const float* w, int m, bool interior, float* FILM_RESTRICT o, int W) {
    const int n = 2 * m + 1;
    auto four = [&](size_t x, float* q) {
        F4 s;
        if (interior) {
            s = F4(w[m]) * load4(rows[m] + x);
            for (int j = 1; j <= m; ++j) s = s + F4(w[m + j]) * (load4(rows[m - j] + x) + load4(rows[m + j] + x));
        } else {
            s = F4(w[0]) * load4(rows[0] + x);
            for (int t = 1; t < n; ++t) s = s + F4(w[t]) * load4(rows[t] + x);
        }
        store4(q, s);
    };
    int x = 0;
    for (; x + 4 <= W; x += 4) four((size_t)x, o + x);
    if (x < W) { float q[4]; four((size_t)x, q); for (int i = 0; x + i < W; ++i) o[x + i] = q[i]; }   // (the rows have 3 spare floats)
}
// Both axes in one sweep: rowSource(y, buffer) returns row y of the source (its own memory, or filled into buffer). The rows are
// blurred horizontally into a ring of 2m + 1 rows and summed vertically from there, so the source is read (or made) once and the
// result written once. out must not be the source. kx.m = 0 / ky.m = 0: no blur along that axis (the gain then goes on the other).
template <class RowSource>
inline void firBlur(const RowSource& rowSource, float* out, int W, int H, const BoxFir& kx, const BoxFir& ky) {
    parallelFor((size_t)H, [&](size_t y0_, size_t y1_) {
        const int m = ky.m, n = 2 * m + 1;
        const size_t stride = (size_t)W + 4;
        std::vector<float> ring((size_t)(n + 1) * stride);
        float* raw = &ring[(size_t)n * stride];
        std::vector<const float*> rows((size_t)n);
        std::vector<float> wf((size_t)n);
        int have = -1;                                          // last row in the ring
        for (int y = (int)y0_; y < (int)y1_; ++y) {
            float* o = out + (size_t)y * W;
            if (m == 0) {
                const float* s = rowSource(y, raw);
                if (kx.m > 0) firLine(s, o, W, kx); else std::memcpy(o, s, sizeof(float) * (size_t)W);
                continue;
            }
            int row, first; bool flip; boxFirAt(y, H, m, row, first, flip);
            for (int q = std::max(first, have + 1); q < first + n; ++q) {
                float* d = &ring[(size_t)(q % n) * stride];
                if (kx.m > 0) firLine(rowSource(q, raw), d, W, kx);
                else { const float* s = rowSource(q, d); if (s != d) std::memcpy(d, s, sizeof(float) * (size_t)W); }
                have = q;
            }
            for (int t = 0; t < n; ++t) rows[(size_t)t] = &ring[(size_t)((first + t) % n) * stride];
            const float* w = ky.row(row);
            if (flip) { for (int t = 0; t < n; ++t) wf[(size_t)t] = w[n - 1 - t]; w = wf.data(); }
            firRows(rows.data(), w, m, row == m, o, W);
        }
    }, 16);
}
// largest whole radius for which the weighted sum is used (measured: beyond it three running sums are faster), if the line is long enough
static const int kFirMaxRadius = 4;
inline bool boxUsesFir(int r, float fr, int len) { return r <= kFirMaxRadius && len >= 2 * boxFirReach(r, fr) + 1; }

// The 3-pass box blur of both axes from src into dst (an axis with radius 0 is skipped). src may be dst (in place), otherwise src
// is only read; tmp: a plane of the same size, may be written.
inline void boxPasses(const float* src, float* dst, float* tmp, int W, int H, int rx, float fx, int ry, float fy) {
    const bool hx = rx > 0 || fx > 0.0f, hy = ry > 0 || fy > 0.0f;
    const size_t N = (size_t)W * H;
    auto copy = [N](const float* a, float* b) { parallelFor(N, [=](size_t i0, size_t i1) { std::memcpy(b + i0, a + i0, sizeof(float) * (i1 - i0)); }, 65536); };
    if (!hx && !hy) { if (src != dst) copy(src, dst); return; }
    const bool firX = boxUsesFir(rx, fx, W), firY = boxUsesFir(ry, fy, H);      // (true for an axis without blur)
    if (firX && firY) {
        float* out = src == dst ? tmp : dst;
        firBlur([=](int y, float*) { return src + (size_t)y * W; }, out, W, H, makeBoxFir(rx, fx), makeBoxFir(ry, fy));
        if (out != dst) copy(out, dst);
        return;
    }
    if (firY && hy) {                                           // across: running sums, then down: weighted sum (from tmp)
        boxH3(src, tmp, W, H, rx, fx);
        firBlur([=](int y, float*) { return tmp + (size_t)y * W; }, dst, W, H, makeBoxFir(0, 0.0f), makeBoxFir(ry, fy));
        return;
    }
    const float* cur = src;
    if (hx) {
        if (firX) {
            float* out = src == dst ? tmp : dst;
            firBlur([=](int y, float*) { return src + (size_t)y * W; }, out, W, H, makeBoxFir(rx, fx), makeBoxFir(0, 0.0f));
            cur = out;
        } else { boxH3(src, dst, W, H, rx, fx); cur = dst; }
    }
    if (hy) boxV3(cur, dst, W, H, ry, fy); else if (cur != dst) copy(cur, dst);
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
    const int full = W / f;                                     // blocks of f whole columns (the last one may be narrower)
    parallelFor((size_t)h, [=](size_t y0, size_t y1) {
        std::vector<float> sum((size_t)W);
        float* FILM_RESTRICT s = sum.data();
        for (size_t y = y0; y < y1; ++y) {
            const int ya = (int)y * f, yb = ya + f < H ? ya + f : H;
            float* FILM_RESTRICT o = out + y * (size_t)w;
            const float* FILM_RESTRICT a = in + (size_t)ya * W;
            for (int x = 0; x < W; ++x) s[x] = a[x];
            for (int yy = ya + 1; yy < yb; ++yy) { const float* FILM_RESTRICT q = in + (size_t)yy * W; for (int x = 0; x < W; ++x) s[x] += q[x]; }
            const float g = 1.0f / (float)(f * (yb - ya));
            for (int x = 0; x < full; ++x) { float t = 0.0f; for (int j = 0; j < f; ++j) t += s[x * f + j]; o[x] = t * g; }
            if (full < w) { float t = 0.0f; for (int xx = full * f; xx < W; ++xx) t += s[xx]; o[full] = t / (float)((W - full * f) * (yb - ya)); }
        }
    }, 4);
}

// A blurred plane, possibly at 1/f resolution (gaussReduced). Its full-resolution rows are worked out where they are used
// (row()), bilinear between the reduced samples: no full-size plane is written and read back for it.
struct ReducedPlane {
    std::vector<float> a;                                       // w x h
    int W = 0, H = 0, w = 0, h = 0, f = 1;
    // row y at full resolution: a pointer to the plane itself (f = 1), or buf (W floats) filled; tmp: w floats
    const float* row(int y, float* FILM_RESTRICT buf, float* FILM_RESTRICT tmp) const {
        if (f == 1) return &a[(size_t)y * W];
        const float sy = ((float)y + 0.5f) / (float)f - 0.5f;
        const int ya0 = (int)std::floor(sy);
        const float fy = sy - (float)ya0;
        const int ya = ya0 < 0 ? 0 : (ya0 > h - 1 ? h - 1 : ya0), yb = ya0 + 1 < 0 ? 0 : (ya0 + 1 > h - 1 ? h - 1 : ya0 + 1);
        const float* FILM_RESTRICT p = &a[(size_t)ya * w];
        const float* FILM_RESTRICT q = &a[(size_t)yb * w];
        for (int x = 0; x < w; ++x) tmp[x] = p[x] + (q[x] - p[x]) * fy;
        // pixels x = f k + f / 2 + j lie between samples k and k + 1, at (j + 0.5) / f
        const int hf = f / 2;
        float t[8]; for (int j = 0; j < f; ++j) t[j] = ((float)j + 0.5f) / (float)f;
        for (int x = 0; x < hf && x < W; ++x) buf[x] = tmp[0];
        int k = 0, x = hf;
        for (; k + 1 < w && x + f <= W; ++k, x += f) { const float c = tmp[k], d = tmp[k + 1] - c; for (int j = 0; j < f; ++j) buf[x + j] = c + d * t[j]; }
        for (; x < W; ++x) { const int j = (x - hf) % f, i = (x - hf) / f; const float c = tmp[i], d = tmp[i + 1 < w ? i + 1 : w - 1] - c; buf[x] = c + d * t[j]; }
        return buf;
    }
};
// 3-pass box blur of src (only read) at the resolution blurDownFactor picks; tmp holds >= W*H floats
inline void gaussReduced(const float* src, ReducedPlane& o, float* tmp, int W, int H, float sx, float sy) {
    const int f = blurDownFactor(sx, sy, W, H);
    o.W = W; o.H = H; o.f = f; o.w = (W + f - 1) / f; o.h = (H + f - 1) / f;
    o.a.resize((size_t)o.w * o.h);
    if (f == 1) { gaussBlur(src, o.a.data(), tmp, W, H, sx, sy); return; }
    downBox(src, tmp, W, H, o.w, o.h, f);
    gaussBlur(tmp, o.a.data(), tmp + (size_t)o.w * o.h, o.w, o.h, sx / (float)f, sy / (float)f);
}

// same result as gaussBlur() up to the (tiny) loss of detail from working at 1/f resolution; tmp holds >= W*H floats.
// src -> dst (src may be dst); src is only read, so a source plane can be blurred into several layers without copying it first.
inline void gaussBlurFast(const float* src, float* dst, float* tmp, int W, int H, float sx, float sy) {
    if (blurDownFactor(sx, sy, W, H) == 1) { gaussBlur(src, dst, tmp, W, H, sx, sy); return; }
    ReducedPlane s; gaussReduced(src, s, tmp, W, H, sx, sy);
    parallelFor((size_t)H, [&](size_t y0, size_t y1) {
        std::vector<float> t((size_t)s.w);
        for (size_t y = y0; y < y1; ++y) s.row((int)y, dst + y * (size_t)W, t.data());
    }, 4);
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

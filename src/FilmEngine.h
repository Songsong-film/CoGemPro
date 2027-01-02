// CoGem Pro - frame renderer (host independent, CPU, float)
// Modes: Full / Negative Only / Print Only / Halation & Grain Only
#pragma once
#include <vector>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <algorithm>
#include <memory>
#include <mutex>
#include <functional>
#include <new>
#include <utility>
#include "Params.h"
#include "PhysicalFilm.h"
#include "gpu/film_idx.h"
#include "Color.h"
#include "Blur.h"
#include "Parallel.h"

namespace film {

// ------------------------------------------------------------------ small helpers
inline float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
inline float smooth01(float a, float b, float x) {
    float t = clampf((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
inline int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
template <class F> FILM_INLINE F luma3(const F* c) { return F(0.2126f) * c[0] + F(0.7152f) * c[1] + F(0.0722f) * c[2]; }
// A decoded input value made safe for the blurs. A NaN or infinite pixel from the host (another node, a damaged file) used to
// spread through the running sums of every blur after it (halation, bloom, grain, acutance): one bad pixel turned the rest of its
// line segment into NaN, i.e. a black or white streak. NaN -> 0, +-Inf and anything beyond +-65504 -> +-65504. Same in film_kernels.cl.
inline float finiteIn(float v) { return v == v ? (v < -65504.0f ? -65504.0f : (v > 65504.0f ? 65504.0f : v)) : 0.0f; }
FILM_INLINE F4 finiteIn(F4 v) { return vselect(vgt(vabs(v), F4(-1.0f)), vclamp(v, F4(-65504.0f), F4(65504.0f)), F4(0.0f)); }   // (a comparison with NaN is false)
template <class F> FILM_INLINE F stopsOf(F lin) { return vlog2(vmax(lin, F(1e-6f))) + F(2.47393119f); }
template <class F> FILM_INLINE F fromStops(F x) { return F(0.18f) * vexp2(x); }

// ------------------------------------------------------------------ random
inline uint32_t hash32(uint32_t x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
inline float u01(uint32_t h) { return (float)(h >> 8) * (1.0f / 16777216.0f); }
inline float gaussHash(uint32_t seed, uint32_t idx) {
    // sum of four 16-bit uniforms from two hashes (approximately gaussian, unit variance)
    const uint32_t h1 = hash32(seed ^ hash32(idx * 2654435761u + 0x9e3779b9u));
    const uint32_t h2 = hash32(h1 + 0x9e3779b9u);
    const float s = (float)(h1 & 0xFFFFu) + (float)(h1 >> 16) + (float)(h2 & 0xFFFFu) + (float)(h2 >> 16);
    return (s * (1.0f / 65536.0f) - 2.0f) * 1.7320508f;
}
// the same for pixels idx .. idx + 3
FILM_INLINE U4 hash32(U4 x) {
    x = x ^ shr4(x, 16); x = x * U4(0x7feb352dU); x = x ^ shr4(x, 15); x = x * U4(0x846ca68bU); return x ^ shr4(x, 16);
}
FILM_INLINE F4 gaussHash4(uint32_t seed, uint32_t idx) {
    const U4 h1 = hash32(U4(seed) ^ hash32(ramp4(idx) * U4(2654435761u) + U4(0x9e3779b9u)));
    const U4 h2 = hash32(h1 + U4(0x9e3779b9u));
    const F4 s = toFloat4(h1 & U4(0xFFFFu)) + toFloat4(shr4(h1, 16)) + toFloat4(h2 & U4(0xFFFFu)) + toFloat4(shr4(h2, 16));
    return (s * F4(1.0f / 65536.0f) - F4(2.0f)) * F4(1.7320508f);
}
inline float hash1f(double n) { double s = std::sin(n) * 43758.5453; return (float)(s - std::floor(s)); }
inline float vnoise(double t, double seed) {
    double i = std::floor(t), f = t - i;
    f = f * f * (3.0 - 2.0 * f);
    float a = hash1f(i * 1.7 + seed), b = hash1f((i + 1.0) * 1.7 + seed);
    return (a + (b - a) * (float)f) * 2.0f - 1.0f;
}

// ------------------------------------------------------------------ stylized stock presets.
// The parameters below are artistic approximations: per-channel log-exposure slope/cast,
// fog, cross-channel mixing, saturation, grain and halation multipliers. The Look-based engine
// uses them for every stock. The Physical density engine replaces the colour / tone part with the
// manufacturer's datasheet curves where a stock has one (FilmProfiles.h, kMeasuredStocks, matched
// by name; see tools/filmdata); grain and halation multipliers still come from here. Datasheet
// curves are typical-coating data under the stated exposure / process, not a particular batch.
struct Stock {
    const char* name;
    float cast[3];     // stops of highlight cast (shadows get the opposite)
    float slope[3];    // per-channel contrast in log domain
    float sat, fog, crosstalk, bleach;
    bool mono;
    float mix[9];      // 3x3 colour matrix in linear light (rows sum to 1): hue / saturation character
    float monoW[3];    // channel weights for black & white stocks
    float grainMul, halMul;   // how grainy / how much halation this stock is relative to the Grain / Halation settings
    float satComp = 0.0f;     // saturation compression: the more saturated a colour, the more it is muted (0 = off; 1.2.0)
};
static const Stock kStocks[] = {
    {"Neutral", {0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, 1.0f, 0.0f, 0.06f, 0.0f, false, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.2126f, 0.7152f, 0.0722f}, 1.0f, 1.0f},
    {"Warm", {0.18f, 0.04f, -0.2f}, {1.0f, 1.0f, 1.0f}, 1.08f, 0.0f, 0.08f, 0.0f, false, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.2126f, 0.7152f, 0.0722f}, 1.0f, 1.0f},
    {"Vivid", {0.0f, 0.0f, 0.0f}, {1.04f, 1.0f, 1.06f}, 1.25f, 0.0f, 0.03f, 0.0f, false, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.2126f, 0.7152f, 0.0722f}, 1.0f, 1.0f},
    {"Vintage", {0.12f, 0.1f, -0.15f}, {0.95f, 0.95f, 0.95f}, 0.8f, 0.03f, 0.18f, 0.0f, false, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.2126f, 0.7152f, 0.0722f}, 1.0f, 1.0f},
    {"Cross-Process", {0.25f, 0.12f, -0.35f}, {1.15f, 1.05f, 0.9f}, 1.35f, 0.0f, 0.0f, 0.0f, false, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.2126f, 0.7152f, 0.0722f}, 1.0f, 1.0f},
    {"Bleach Bypass", {0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, 0.6f, 0.0f, 0.05f, 1.0f, false, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.2126f, 0.7152f, 0.0722f}, 1.0f, 1.0f},
    {"B&W", {0.0f, 0.0f, 0.0f}, {1.0f, 1.0f, 1.0f}, 0.0f, 0.0f, 0.0f, 0.0f, true, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.2126f, 0.7152f, 0.0722f}, 1.0f, 1.0f},
    {"Kodak Portra 160", {0.06f, 0.02f, -0.08f}, {0.95f, 0.95f, 0.95f}, 0.92f, 0.0f, 0.1f, 0.0f, false, {1.02f, 0.0f, -0.02f, 0.0f, 1.0f, 0.0f, -0.02f, 0.0f, 1.02f}, {0.2126f, 0.7152f, 0.0722f}, 0.6f, 0.7f},
    {"Kodak Portra 400", {0.08f, 0.03f, -0.1f}, {0.96f, 0.96f, 0.96f}, 0.95f, 0.0f, 0.1f, 0.0f, false, {1.025f, 0.0f, -0.025f, 0.0f, 1.0f, 0.0f, -0.025f, 0.0f, 1.025f}, {0.2126f, 0.7152f, 0.0722f}, 0.85f, 0.85f},
    {"Kodak Portra 800", {0.1f, 0.04f, -0.1f}, {0.98f, 0.98f, 0.98f}, 0.98f, 0.0f, 0.1f, 0.0f, false, {1.025f, 0.0f, -0.025f, 0.0f, 1.0f, 0.0f, -0.025f, 0.0f, 1.025f}, {0.2126f, 0.7152f, 0.0722f}, 1.25f, 1.0f},
    {"Kodak Ektar 100", {0.05f, 0.0f, -0.04f}, {1.05f, 1.02f, 1.06f}, 1.3f, 0.0f, 0.03f, 0.0f, false, {1.06f, -0.03f, -0.03f, -0.03f, 1.06f, -0.03f, -0.03f, -0.03f, 1.06f}, {0.2126f, 0.7152f, 0.0722f}, 0.5f, 0.7f},
    {"Kodak Gold 200", {0.14f, 0.08f, -0.2f}, {1.0f, 1.0f, 1.0f}, 1.12f, 0.005f, 0.08f, 0.0f, false, {1.03f, 0.0f, -0.03f, 0.0f, 1.0f, 0.0f, -0.03f, 0.0f, 1.03f}, {0.2126f, 0.7152f, 0.0722f}, 1.0f, 1.0f},
    {"Kodak Ultramax 400", {0.1f, 0.05f, -0.14f}, {1.02f, 1.02f, 1.02f}, 1.18f, 0.0f, 0.06f, 0.0f, false, {1.02f, 0.0f, -0.02f, 0.0f, 1.0f, 0.0f, -0.02f, 0.0f, 1.02f}, {0.2126f, 0.7152f, 0.0722f}, 1.1f, 1.0f},
    {"Kodak ColorPlus 200", {0.12f, 0.1f, -0.16f}, {1.0f, 1.0f, 1.0f}, 1.0f, 0.01f, 0.12f, 0.0f, false, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.2126f, 0.7152f, 0.0722f}, 1.2f, 1.0f},
    {"Kodak Vision3 50D", {0.0f, 0.0f, 0.0f}, {0.97f, 0.97f, 0.97f}, 1.0f, 0.0f, 0.06f, 0.0f, false, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.2126f, 0.7152f, 0.0722f}, 0.4f, 0.6f},
    {"Kodak Vision3 250D", {0.02f, 0.0f, -0.03f}, {0.97f, 0.97f, 0.97f}, 1.02f, 0.0f, 0.07f, 0.0f, false, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.2126f, 0.7152f, 0.0722f}, 0.65f, 0.8f},
    {"Kodak Vision3 500T", {0.0f, 0.0f, -0.02f}, {0.96f, 0.96f, 0.96f}, 1.0f, 0.0f, 0.08f, 0.0f, false, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.2126f, 0.7152f, 0.0722f}, 1.0f, 1.0f},
    {"Kodak Ektachrome E100", {-0.02f, 0.0f, 0.04f}, {1.1f, 1.08f, 1.12f}, 1.18f, 0.0f, 0.0f, 0.0f, false, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.2126f, 0.7152f, 0.0722f}, 0.5f, 0.6f},
    {"Cinestill 800T", {-0.04f, 0.0f, 0.05f}, {0.97f, 0.97f, 0.97f}, 1.05f, 0.0f, 0.08f, 0.0f, false, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.2126f, 0.7152f, 0.0722f}, 1.1f, 2.2f},
    {"Kodak Tri-X 400", {0.0f, 0.0f, 0.0f}, {1.15f, 1.15f, 1.15f}, 0.0f, 0.0f, 0.0f, 0.0f, true, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.3f, 0.55f, 0.15f}, 1.5f, 1.0f},
    {"Fuji Velvia 50", {-0.02f, 0.02f, 0.04f}, {1.12f, 1.1f, 1.14f}, 1.45f, 0.0f, 0.0f, 0.0f, false, {1.07f, -0.035f, -0.035f, -0.035f, 1.07f, -0.035f, -0.035f, -0.035f, 1.07f}, {0.2126f, 0.7152f, 0.0722f}, 0.45f, 0.5f},
    {"Fuji Provia 100F", {0.0f, 0.0f, 0.02f}, {1.04f, 1.03f, 1.05f}, 1.12f, 0.0f, 0.02f, 0.0f, false, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.2126f, 0.7152f, 0.0722f}, 0.45f, 0.6f},
    {"Fuji Astia 100F", {0.04f, 0.0f, -0.02f}, {0.98f, 0.98f, 0.98f}, 1.0f, 0.0f, 0.06f, 0.0f, false, {1.01f, 0.0f, -0.01f, 0.0f, 1.0f, 0.0f, -0.01f, 0.0f, 1.01f}, {0.2126f, 0.7152f, 0.0722f}, 0.5f, 0.6f},
    {"Fuji Superia 400", {-0.02f, 0.08f, -0.02f}, {1.0f, 1.0f, 1.0f}, 1.1f, 0.0f, 0.08f, 0.0f, false, {0.98f, 0.02f, 0.0f, 0.0f, 1.02f, -0.02f, 0.0f, 0.02f, 0.98f}, {0.2126f, 0.7152f, 0.0722f}, 1.0f, 1.0f},
    {"Fuji Pro 400H", {-0.03f, 0.05f, 0.04f}, {0.93f, 0.93f, 0.93f}, 0.92f, 0.01f, 0.1f, 0.0f, false, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.2126f, 0.7152f, 0.0722f}, 0.8f, 0.8f},
    {"Fuji C200", {-0.02f, 0.06f, 0.0f}, {1.0f, 1.0f, 1.0f}, 1.05f, 0.0f, 0.08f, 0.0f, false, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.2126f, 0.7152f, 0.0722f}, 1.0f, 1.0f},
    {"Fuji Eterna 500T", {0.0f, 0.0f, 0.02f}, {0.94f, 0.94f, 0.94f}, 0.85f, 0.0f, 0.1f, 0.0f, false, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.2126f, 0.7152f, 0.0722f}, 1.0f, 0.9f},
    {"Fuji Eterna Vivid", {0.0f, 0.0f, 0.0f}, {1.02f, 1.02f, 1.02f}, 1.2f, 0.0f, 0.05f, 0.0f, false, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.2126f, 0.7152f, 0.0722f}, 1.0f, 1.0f},
    {"Fuji Acros 100", {0.0f, 0.0f, 0.0f}, {1.05f, 1.05f, 1.05f}, 0.0f, 0.0f, 0.0f, 0.0f, true, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.25f, 0.6f, 0.15f}, 0.35f, 0.8f},
    {"Agfa Vista 200", {0.1f, -0.03f, -0.1f}, {1.02f, 1.0f, 1.02f}, 1.2f, 0.004f, 0.07f, 0.0f, false, {1.06f, -0.03f, -0.03f, -0.02f, 1.0f, 0.02f, -0.01f, 0.0f, 1.01f}, {0.2126f, 0.7152f, 0.0722f}, 1.0f, 1.0f},
    {"Agfa Vista 400", {0.1f, -0.03f, -0.12f}, {1.03f, 1.0f, 1.03f}, 1.18f, 0.004f, 0.08f, 0.0f, false, {1.06f, -0.03f, -0.03f, -0.02f, 1.0f, 0.02f, -0.01f, 0.0f, 1.01f}, {0.2126f, 0.7152f, 0.0722f}, 1.25f, 1.0f},
    {"Agfa Optima 200", {0.04f, 0.02f, -0.05f}, {0.98f, 0.98f, 0.98f}, 1.0f, 0.0f, 0.07f, 0.0f, false, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.2126f, 0.7152f, 0.0722f}, 0.9f, 0.9f},
    {"Agfa Precisa CT100", {-0.02f, 0.0f, 0.04f}, {1.1f, 1.08f, 1.12f}, 1.15f, 0.0f, 0.0f, 0.0f, false, {1.04f, -0.02f, -0.02f, -0.02f, 1.04f, -0.02f, -0.02f, -0.02f, 1.04f}, {0.2126f, 0.7152f, 0.0722f}, 0.55f, 0.6f},
    {"Agfa APX 100", {0.0f, 0.0f, 0.0f}, {1.08f, 1.08f, 1.08f}, 0.0f, 0.0f, 0.0f, 0.0f, true, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.26f, 0.59f, 0.15f}, 0.55f, 0.8f},
    {"Agfa APX 400", {0.0f, 0.0f, 0.0f}, {1.1f, 1.1f, 1.1f}, 0.0f, 0.0f, 0.0f, 0.0f, true, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.26f, 0.59f, 0.15f}, 1.0f, 0.9f},
    {"Ilford HP5 Plus 400", {0.0f, 0.0f, 0.0f}, {1.1f, 1.1f, 1.1f}, 0.0f, 0.0f, 0.0f, 0.0f, true, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.27f, 0.58f, 0.15f}, 1.1f, 0.9f},
    {"Ilford FP4 Plus 125", {0.0f, 0.0f, 0.0f}, {1.05f, 1.05f, 1.05f}, 0.0f, 0.0f, 0.0f, 0.0f, true, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.27f, 0.58f, 0.15f}, 0.55f, 0.8f},
    {"Ilford Pan F Plus 50", {0.0f, 0.0f, 0.0f}, {1.1f, 1.1f, 1.1f}, 0.0f, 0.0f, 0.0f, 0.0f, true, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.28f, 0.57f, 0.15f}, 0.3f, 0.7f},
    {"Ilford Delta 100", {0.0f, 0.0f, 0.0f}, {1.06f, 1.06f, 1.06f}, 0.0f, 0.0f, 0.0f, 0.0f, true, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.26f, 0.59f, 0.15f}, 0.4f, 0.8f},
    {"Ilford Delta 3200", {0.0f, 0.0f, 0.0f}, {1.12f, 1.12f, 1.12f}, 0.0f, 0.01f, 0.0f, 0.0f, true, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.26f, 0.59f, 0.15f}, 2.2f, 1.0f},
    {"Kodak T-Max 100", {0.0f, 0.0f, 0.0f}, {1.03f, 1.03f, 1.03f}, 0.0f, 0.0f, 0.0f, 0.0f, true, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.26f, 0.59f, 0.15f}, 0.35f, 0.7f},
    {"Kodak T-Max 400", {0.0f, 0.0f, 0.0f}, {1.05f, 1.05f, 1.05f}, 0.0f, 0.0f, 0.0f, 0.0f, true, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.26f, 0.59f, 0.15f}, 0.75f, 0.85f},
    {"Kodak Plus-X 125", {0.0f, 0.0f, 0.0f}, {1.1f, 1.1f, 1.1f}, 0.0f, 0.0f, 0.0f, 0.0f, true, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.3f, 0.55f, 0.15f}, 0.6f, 0.9f},
    {"Kodak Double-X 5222", {0.0f, 0.0f, 0.0f}, {1.15f, 1.15f, 1.15f}, 0.0f, 0.005f, 0.0f, 0.0f, true, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.3f, 0.55f, 0.15f}, 1.2f, 0.9f},
    {"Fuji Neopan 400", {0.0f, 0.0f, 0.0f}, {1.08f, 1.08f, 1.08f}, 0.0f, 0.0f, 0.0f, 0.0f, true, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.27f, 0.58f, 0.15f}, 0.95f, 0.8f},
    // 1.2.0 (appended: saved projects keep their stock)
    {"Kodak Vision3 200T", {0.0f, 0.0f, -0.01f}, {0.97f, 0.97f, 0.97f}, 1.0f, 0.0f, 0.07f, 0.0f, false, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.2126f, 0.7152f, 0.0722f}, 0.8f, 0.9f},
    {"Kodak Kodachrome 64", {0.06f, 0.0f, -0.06f}, {1.12f, 1.08f, 1.1f}, 1.3f, 0.0f, 0.0f, 0.0f, false, {1.08f, -0.05f, -0.03f, -0.02f, 1.04f, -0.02f, -0.01f, -0.04f, 1.05f}, {0.2126f, 0.7152f, 0.0722f}, 0.5f, 0.5f},
    {"Kodak Pro Image 100", {0.1f, 0.05f, -0.12f}, {1.0f, 1.0f, 1.0f}, 1.08f, 0.0f, 0.08f, 0.0f, false, {1.02f, 0.0f, -0.02f, 0.0f, 1.0f, 0.0f, -0.02f, 0.0f, 1.02f}, {0.2126f, 0.7152f, 0.0722f}, 0.7f, 0.85f},
    {"Kodak Gold 100", {0.12f, 0.07f, -0.17f}, {1.0f, 1.0f, 1.0f}, 1.1f, 0.003f, 0.08f, 0.0f, false, {1.03f, 0.0f, -0.03f, 0.0f, 1.0f, 0.0f, -0.03f, 0.0f, 1.03f}, {0.2126f, 0.7152f, 0.0722f}, 0.75f, 0.9f},
    {"Fuji Pro 160NS", {-0.02f, 0.04f, 0.03f}, {0.93f, 0.93f, 0.93f}, 0.9f, 0.0f, 0.1f, 0.0f, false, {0.99f, 0.01f, 0.0f, 0.0f, 1.01f, -0.01f, 0.0f, 0.01f, 0.99f}, {0.2126f, 0.7152f, 0.0722f}, 0.6f, 0.7f},
    {"Fuji Reala 100", {-0.01f, 0.02f, 0.01f}, {1.0f, 1.0f, 1.0f}, 1.02f, 0.0f, 0.04f, 0.0f, false, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.2126f, 0.7152f, 0.0722f}, 0.55f, 0.7f},
    {"Fuji Velvia 100", {-0.01f, 0.01f, 0.03f}, {1.1f, 1.08f, 1.12f}, 1.38f, 0.0f, 0.0f, 0.0f, false, {1.06f, -0.03f, -0.03f, -0.03f, 1.06f, -0.03f, -0.03f, -0.03f, 1.06f}, {0.2126f, 0.7152f, 0.0722f}, 0.45f, 0.5f},
    {"Fuji Eterna 250D", {0.01f, 0.0f, -0.01f}, {0.93f, 0.93f, 0.93f}, 0.85f, 0.0f, 0.1f, 0.0f, false, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.2126f, 0.7152f, 0.0722f}, 0.75f, 0.85f},
    {"Cinestill 50D", {0.0f, 0.0f, 0.0f}, {0.97f, 0.97f, 0.97f}, 1.0f, 0.0f, 0.06f, 0.0f, false, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.2126f, 0.7152f, 0.0722f}, 0.4f, 2.0f},
    {"Cinestill 400D", {0.04f, 0.01f, -0.04f}, {0.98f, 0.98f, 0.98f}, 1.05f, 0.0f, 0.07f, 0.0f, false, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.2126f, 0.7152f, 0.0722f}, 0.95f, 2.0f},
    {"Lomography Color 800", {0.1f, 0.03f, -0.1f}, {1.04f, 1.04f, 1.04f}, 1.2f, 0.005f, 0.06f, 0.0f, false, {1.03f, -0.01f, -0.02f, 0.0f, 1.0f, 0.0f, -0.02f, 0.0f, 1.02f}, {0.2126f, 0.7152f, 0.0722f}, 1.4f, 1.0f},
    {"Lomography Metropolis", {0.06f, 0.02f, -0.04f}, {1.12f, 1.12f, 1.12f}, 0.55f, 0.0f, 0.12f, 0.0f, false, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.2126f, 0.7152f, 0.0722f}, 1.2f, 1.0f},
    {"Harman Phoenix 200", {0.18f, 0.04f, -0.16f}, {1.15f, 1.15f, 1.15f}, 1.15f, 0.01f, 0.12f, 0.0f, false, {1.04f, -0.02f, -0.02f, 0.0f, 1.0f, 0.0f, -0.02f, 0.0f, 1.02f}, {0.2126f, 0.7152f, 0.0722f}, 1.5f, 2.4f},
    {"Ilford Delta 400", {0.0f, 0.0f, 0.0f}, {1.06f, 1.06f, 1.06f}, 0.0f, 0.0f, 0.0f, 0.0f, true, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.26f, 0.59f, 0.15f}, 0.8f, 0.85f},
    {"Ilford XP2 Super 400", {0.0f, 0.0f, 0.0f}, {0.95f, 0.95f, 0.95f}, 0.0f, 0.0f, 0.0f, 0.0f, true, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.25f, 0.6f, 0.15f}, 0.5f, 0.85f},
    {"Ilford Ortho Plus 80", {0.0f, 0.0f, 0.0f}, {1.1f, 1.1f, 1.1f}, 0.0f, 0.0f, 0.0f, 0.0f, true, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.02f, 0.68f, 0.3f}, 0.4f, 0.7f},
    {"Kodak T-Max P3200", {0.0f, 0.0f, 0.0f}, {1.1f, 1.1f, 1.1f}, 0.0f, 0.01f, 0.0f, 0.0f, true, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.26f, 0.59f, 0.15f}, 2.0f, 1.0f},
    {"Fomapan 400", {0.0f, 0.0f, 0.0f}, {1.12f, 1.12f, 1.12f}, 0.0f, 0.0f, 0.0f, 0.0f, true, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.3f, 0.55f, 0.15f}, 1.3f, 1.0f},
    {"Kentmere 400", {0.0f, 0.0f, 0.0f}, {1.08f, 1.08f, 1.08f}, 0.0f, 0.0f, 0.0f, 0.0f, true, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.27f, 0.58f, 0.15f}, 1.2f, 0.9f},
    {"Rollei Retro 400S", {0.0f, 0.0f, 0.0f}, {1.12f, 1.12f, 1.12f}, 0.0f, 0.0f, 0.0f, 0.0f, true, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.4f, 0.48f, 0.12f}, 1.0f, 0.9f},
    {"Fuji Reala Ace", {-0.01f, 0.01f, 0.0f}, {1.04f, 1.04f, 1.04f}, 1.08f, 0.0f, 0.04f, 0.0f, false, {1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 0.0f, 1.0f}, {0.2126f, 0.7152f, 0.0722f}, 0.55f, 0.7f, 0.5f},
    {"Fuji Classic Neg", {0.0f, 0.02f, 0.0f}, {1.17f, 1.07f, 1.12f}, 0.95f, 0.004f, 0.05f, 0.0f, false, {1.02f, 0.0f, -0.02f, -0.01f, 1.02f, -0.01f, -0.01f, 0.03f, 0.98f}, {0.2126f, 0.7152f, 0.0722f}, 0.9f, 1.0f, 0.25f},
};
static const int kNumStocks = (int)(sizeof(kStocks) / sizeof(kStocks[0]));
// Chroma scale for a stock's saturation compression: 1 for neutrals, falling as the colour gets more saturated (relative
// saturation (max - min) / max, limited to 2 for out-of-gamut colours). Same formula in film_kernels.cl.
template <class F>
FILM_INLINE F satCompFactor(F r, F g, F b, float k) {
    const F mx = vmax(r, vmax(g, b)), mn = vmin(r, vmin(g, b));
    const F s = vmin((mx - mn) / vmax(mx, F(1e-4f)), F(2.0f));
    return F(1.0f) / (F(1.0f) + F(k) * s);
}
// Keeps every channel of the negative above a small fraction of the brightest one. A stock's saturation / colour matrix could push
// a channel of a saturated colour below zero; the print then held that channel at black at any exposure, so bright saturated
// colours never rolled off towards white (pure blue did not get brighter at all) and Negative mode wrote values down to -221.
// Ratios above t are untouched; below, they ease smoothly (C1) to a floor of t * fl. Same formula in film_kernels.cl.
template <class F>
FILM_INLINE void chromaFloor(F* c) {
    const float t = 0.03f, fl = 0.3f;
    const F m = vmax(c[0], vmax(c[1], c[2])), one(1.0f);
    const F mt = vselect(vgt(m, F(1e-8f)), m * F(t), F(0.0f));       // 0: nothing is below it but black, which stays
    if (!vany(vgt(mt, vmin(c[0], vmin(c[1], c[2]))))) return;
    const F im = one / vmax(mt, F(1e-12f));
    for (int k = 0; k < 3; ++k) {
        const F low = mt * (F(fl) + F(1.0f - fl) * vexp((c[k] * im - one) * F(1.0f / (1.0f - fl))));
        c[k] = vselect(vgt(vmin(mt - c[k], mt), F(0.0f)), low, c[k]);
    }
}
// the physical print of one pixel's negative transmission, for the selected stock (P.negStock)
inline void physicalPrintNegative(const Params& P, float* rgb) {
    physicalPrintNegative(P, kStocks[P.negStock < 0 ? 0 : (P.negStock >= kNumStocks ? kNumStocks - 1 : P.negStock)], rgb);
}
inline float effectiveGrainSat(const Params& P) {
    const float bb = 1.0f - 0.8f * (P.grainBleach <= 0.0f ? 0.0f : (P.grainBleach >= 1.0f ? 1.0f : P.grainBleach));   // Bleach Bypass: neutral silver grain
    if (P.mode == MODE_HG_ONLY) return P.grainSat * bb;
    const int i = P.negStock < 0 ? 0 : (P.negStock >= kNumStocks ? kNumStocks - 1 : P.negStock);
    return kStocks[i].mono ? 0.0f : P.grainSat * bb;
}

// film formats (the Style menus): 8mm, 16mm, Super 35, full-frame 35 (36 x 24 mm, wider than Super 35: finer grain and a
// smaller halation / bloom relative to the picture) and 65mm, in order of size. The index is the stored menu value, so a project
// saved while 65mm / full-frame 35 were in the other order (65mm = 3, full-frame 35 = 4) shows the two swapped.
static const int kNumGauges = 5;
struct Gauge { float halRadiusFrac, halStrength, grainAmp, grainSize; };
// Halation defaults (Strength 1, Radius 1, Sharpness 0.82, 35mm) are fitted to the halation of DaVinci Resolve's Film Look Creator
// on two Rec.709 test frames (see docs/HALATION_CALIBRATION.md): a yellow-orange glow that sits only OUTSIDE bright areas, as a
// band that starts a pixel or two outside the edge, strongest 2-4 px out (at 1288 px width) and gone after about 15 px.
static const float kHalK = 1.0f;                                  // overall glow strength at Strength = 1 (the strength is in kHalLayerW)
// Weights of the four glow layers (blur sigma = 0.5, 1, 2 and 3.5 x the halation radius), per colour channel R, G, B. Every layer only
// adds (or, with a negative weight, takes away) light OUTSIDE bright areas. The small layer is negative: it keeps the glow off
// the very edge, so the glow starts a little outside the edge as a band, and its colour fades from yellow-orange to red outwards.
static const int kHalLayers = 4;
static const float kHalLayerMult[kHalLayers] = {0.5f, 1.0f, 2.0f, 3.5f};
static const float kHalLayerW[kHalLayers][3] = {{-1.22f, -1.11f, -0.10f}, {1.06f, 1.40f, 0.49f}, {1.08f, 0.28f, -0.40f}, {0.22f, -0.13f, -0.17f}};
// Halation source (1.4.1): the light that reaches the base and comes back. The blue and green records sit above the red one, with a
// yellow filter between, so what gets through to the base is mostly red: a red light halates strongly, a blue one hardly at all.
// The weights sum to 1, so a white (neutral) light gives the same source as before and the Film Look Creator fit above is unchanged.
static const float kHalSrcW[3] = {0.72f, 0.23f, 0.05f};
inline float halSource(float r, float g, float b, float lo) {
    const float l = kHalSrcW[0] * r + kHalSrcW[1] * g + kHalSrcW[2] * b;
    return l > 0.0f ? l * smooth01(lo, lo + 3.0f, stopsOf(l)) : 0.0f;
}
// four pixels: l * smooth01(lo, hi, stopsOf(l)), 0 for l <= 0
FILM_INLINE F4 highlight4(F4 l, float lo, float hi) {
    const F4 t = vclamp((stopsOf(l) - F4(lo)) * F4(1.0f / (hi - lo)), F4(0.0f), F4(1.0f));
    return vmax(l, F4(0.0f)) * (t * t * (F4(3.0f) - F4(2.0f) * t));
}
// add d to v; a negative d never takes the value below zero
inline float halAdd(float v, float d) { return d < 0.0f ? std::min(v, std::max(v + d, 0.0f)) : v + d; }
FILM_INLINE F4 halAdd4(F4 v, F4 d, float sign) { return sign < 0.0f ? vmin(v, vmax(v + d, F4(0.0f))) : v + d; }   // sign: d's
// halRadiusFrac: halation radius as a fraction of the image width
static const Gauge kGauge[kNumGauges] = {   // 8mm, 16mm, Super 35, full-frame 35, 65mm
    {0.0054f, 1.60f, 0.34f, 2.4f},
    {0.0032f, 1.25f, 0.22f, 1.6f},
    {0.0018f, 1.00f, 0.12f, 1.1f},
    {0.0013f, 0.90f, 0.085f, 0.94f},   // full-frame 35: between Super 35 and 65mm (36 mm wide: about 1.45 x Super 35)
    {0.0010f, 0.80f, 0.06f, 0.8f},
};

// Film frame width of each gauge (mm), for sizes given on the film (film MTF): Super 8, Super 16, Super 35, full-frame 35
// (36 x 24) and 65 mm (5-perf camera aperture). The image width is taken as the frame width.
static const float kGaugeFrameMm[kNumGauges] = {5.79f, 12.52f, 24.89f, 36.0f, 52.48f};

// film damage: bigger and more frequent on small formats
struct DamageGauge { float freq, size; };
static const DamageGauge kDamage[kNumGauges] = {{2.0f, 1.8f}, {1.5f, 1.3f}, {1.0f, 1.0f}, {0.7f, 0.85f}, {0.5f, 0.7f}};   // 8mm, 16mm, Super 35, full-frame 35, 65mm

// ------------------------------------------------------------------ film damage particle list (shared by CPU and GPU paths)
// Dust, hair and scratches are all drawn as soft discs (hair and scratches are chains of discs), so the GPU needs no extra kernels.
struct DustParticle { int x0, y0, r; float rad; bool bright; float str; };   // str: opacity (dust Strength; hair and scratches 1)

inline void damageParticles(const Params& P, int W, int H, float scale, std::vector<DustParticle>& out) {
    // particles per 2 MP at 35mm: off, very light, light, normal, heavy, very heavy, minimum (half of very light). 1.4.0: every level halved
    // (before 0, 1, 4, 10, 30, 80, 0.5), as were the Hair and Scratches amounts below.
    static const float dens[7] = {0, 0.5f, 2.0f, 5.0f, 15.0f, 40.0f, 0.25f};
    const DamageGauge& dg = kDamage[P.damageGauge < 0 ? 0 : (P.damageGauge > kNumGauges - 1 ? kNumGauges - 1 : P.damageGauge)];
    const size_t N = (size_t)W * H;
    const int64_t frameI = (int64_t)std::floor(P.time);
    const uint32_t base = P.grainAutoTime ? P.instanceSeed : (uint32_t)(P.grainTimeOffset * 7919.0f);
    auto add = [&](float x, float y, float rad, bool bright, float str) {
        DustParticle dp;
        dp.bright = bright; dp.str = str; dp.x0 = (int)x; dp.y0 = (int)y; dp.r = (int)std::ceil(rad) + 1; dp.rad = rad;
        out.push_back(dp);
    };

    if (P.dustStyle > 0 && P.dustStrength > 0.0f) {                  // ---- dust
        const int ds = P.dustStyle > 6 ? 6 : P.dustStyle;
        const int sz = ds == 6 ? 1 : ds;                             // particle sizes: Minimum is like Very Light, only fewer
        const double expected = dens[ds] * dg.freq * (double)N / 2.0e6;
        uint32_t h = hash32((uint32_t)frameI * 2246822519u ^ base ^ 0xD057u);
        int count = (int)std::floor(expected);
        h = hash32(h + 1); if (u01(h) < (float)(expected - std::floor(expected))) ++count;
        for (int n = 0; n < count; ++n) {
            h = hash32(h + 0x9e3779b9u); float ux = u01(h);
            h = hash32(h + 0x9e3779b9u); float uy = u01(h);
            h = hash32(h + 0x9e3779b9u); float us = u01(h);
            h = hash32(h + 0x9e3779b9u); float ub = u01(h);
            float rad = 0.8f;
            if (us > 0.70f && sz >= 3) rad = 2.2f;
            else if (us > 0.70f && sz == 2) rad = 1.6f;
            if (us > 0.93f && sz >= 4) rad = 5.0f;
            else if (us > 0.93f && sz == 3) rad = 3.0f;
            add(ux * W, uy * H, rad * scale * dg.size, ub < 0.75f * (1.0f - clampf(P.dustDark, 0.0f, 1.0f)), P.dustStrength);   // Dark Dust Mix: 0 = 25 % dark, 1 = all dark
        }
    }
    if (P.hairStyle > 0) {                                           // ---- hair: dark curved strands
        static const float hd[4] = {0, 0.2f, 0.5f, 1.25f};            // light, normal, heavy (1.4.0: half of 0.4, 1.0, 2.5)
        const double expected = hd[P.hairStyle > 3 ? 3 : P.hairStyle] * dg.freq * (double)N / 2.0e6;
        uint32_t h = hash32((uint32_t)frameI * 2246822519u ^ base ^ 0x4A12u);
        int count = (int)std::floor(expected);
        h = hash32(h + 1); if (u01(h) < (float)(expected - std::floor(expected))) ++count;
        for (int n = 0; n < count; ++n) {
            h = hash32(h + 0x9e3779b9u); const float sx = u01(h) * W;
            h = hash32(h + 0x9e3779b9u); const float sy = u01(h) * H;
            h = hash32(h + 0x9e3779b9u); const float ang = u01(h) * 6.2831853f;
            h = hash32(h + 0x9e3779b9u); const float len = (25.0f + 70.0f * u01(h)) * scale * dg.size;
            h = hash32(h + 0x9e3779b9u); const float bend = (u01(h) - 0.5f) * 1.2f;
            h = hash32(h + 0x9e3779b9u); const bool bright = u01(h) < 0.15f;
            const float ex = sx + std::cos(ang) * len, ey = sy + std::sin(ang) * len;
            const float cx = (sx + ex) * 0.5f - std::sin(ang) * len * bend, cy = (sy + ey) * 0.5f + std::cos(ang) * len * bend;
            const int steps = (int)(len / (0.7f * scale)) + 1;
            for (int s = 0; s <= steps; ++s) {                       // quadratic Bezier
                const float t = (float)s / (float)steps, u = 1.0f - t;
                add(u * u * sx + 2 * u * t * cx + t * t * ex, u * u * sy + 2 * u * t * cy + t * t * ey, 0.65f * scale * dg.size, bright, 1.0f);
            }
        }
    }
    if (P.scratchStyle > 0) {                                        // ---- scratches: long, nearly vertical lines
        static const float sd[4] = {0, 0.2f, 0.6f, 1.5f};            // light, normal, heavy (1.4.0: half of 0.4, 1.2, 3.0)
        const double expected = sd[P.scratchStyle > 3 ? 3 : P.scratchStyle] * dg.freq * (double)N / 2.0e6;
        uint32_t h = hash32((uint32_t)frameI * 2246822519u ^ base ^ 0x5CA7u);
        int count = (int)std::floor(expected);
        h = hash32(h + 1); if (u01(h) < (float)(expected - std::floor(expected))) ++count;
        for (int n = 0; n < count; ++n) {
            h = hash32(h + 0x9e3779b9u); const float x = u01(h) * W;
            h = hash32(h + 0x9e3779b9u); const float frac = 0.3f + 0.7f * u01(h);
            h = hash32(h + 0x9e3779b9u); const float y0 = u01(h) * (1.0f - frac) * H;
            h = hash32(h + 0x9e3779b9u); const float tilt = (u01(h) - 0.5f) * 1.0f * scale;
            h = hash32(h + 0x9e3779b9u); const bool bright = u01(h) < 0.7f;
            const int len = (int)(frac * H);
            for (int s = 0; s < len; ++s) add(x + tilt * (float)s / (float)len, y0 + (float)s, 0.55f * scale * dg.size, bright, 1.0f);
        }
    }
}

// ------------------------------------------------------------------ format / profile helpers (CPU and GPU share them)
// Film Breath: frame-to-frame density / colour changes of the emulsion; smaller formats breathe more
inline void breathStops(const Params& P, float st[3]) {
    st[0] = st[1] = st[2] = 0.0f;
    if (P.mode == MODE_CAMCORDER) return;                                   // a video camera has no film breath
    if (P.breathStyle <= 0 || P.breathStrength <= 0.0f) return;
    static const float amp[5] = {0.0f, 0.10f, 0.06f, 0.035f, 0.02f};       // off, 8mm, 16mm, 35mm, 65mm (stops)
    const float a = amp[P.breathStyle > 4 ? 4 : P.breathStyle] * P.breathStrength;
    const float common = a * (0.6f * std::sin(6.2831853f * (float)(P.time * 0.17)) + 0.4f * vnoise(P.time * 1.3, 11.0));
    st[0] = common + 0.5f * a * vnoise(P.time * 0.9, 21.0);
    st[1] = common + 0.5f * a * vnoise(P.time * 0.9, 22.0);
    st[2] = common + 0.5f * a * vnoise(P.time * 0.9, 23.0);
}

// ------------------------------------------------------------------ camcorder (Mode = Camcorder; CPU and GPU share these)
// 1.5.0.1: the picture is made on the format's own pixel raster (720 x 480, HDV 1440 x 1080) and scaled up to the frame, in the
// order of a real camera: sensor (photosite average, CCD smear) -> video curve with a knee and a hard clip per channel -> sensor
// noise -> bandwidth of the format -> "detail" circuit -> tape (time-base jitter, colour delay, ringing, dropouts, head switching)
// -> block compression (8 x 8 DCT: DV, MPEG-2, and the JPEG Damage slider) -> damaged blocks -> the scaler of the player.
// Resolutions come from published format figures (lines per picture height: VHS 240 / colour 40, Hi8 400 / 40, DV 500, colour
// 4:1:1; HDV 1440 x 1080 4:2:0); the sigma is the gaussian with 20 % left at that limit. The quantisation tables are the example
// tables of the JPEG standard (ITU-T T.81 Annex K). Tone, noise, colour and tape amounts are estimates, not measured from cameras.
struct CamcStyle {
    int rw, rl;                                   // raster: pixels across, lines (the same for 4:3 and 16:9 recordings)
    float softX, softY;                           // luma bandwidth: sigma, raster pixels
    float detail, detX, detY, core, lim;          // edge enhancement: gain, sigma, coring (small detail is left alone), limit
    float chromaX, chromaY, delay, drop;          // colour bandwidth: sigma; colour lag to the right (pixels) and down (lines)
    float noise, chromaNoise, tapeNoise, streak;  // luma, colour, horizontal tape noise; streak: length of the colour noise blotches
    float knee, black, sat, hue, castB, castR;    // knee point, pedestal, saturation, hue turn (radians), tint of the dark tones
    float smear, jitter, head, dropouts, ring;    // CCD smear, line jitter (pixels), head switching (lines), dropouts per frame, trailing overshoot
    float codec, act;                             // the format's own compression: table scale, how much busy blocks are cut more
};
static const int kNumCamc = 4;
static const CamcStyle kCamc[kNumCamc] = {
    { 720, 480, 0.77f, 0.35f,  0.95f, 1.3f, 0.7f, 0.012f, 0.16f,  5.8f, 1.5f, 1.2f, 0.0f,  0.024f, 0.022f, 0.012f, 4.0f,     // Hi8
      0.82f, 0.032f, 1.06f,  0.030f, -0.006f, 0.010f,  1.0f, 0.28f, 4.0f, 0.8f, 0.10f,  0.0f, 0.0f },
    { 720, 480, 0.55f, 0.30f,  1.25f, 1.0f, 0.7f, 0.010f, 0.20f,  1.9f, 0.0f, 0.0f, 0.0f,  0.017f, 0.012f, 0.0f, 1.2f,       // MiniDV
      0.85f, 0.018f, 1.12f, -0.020f, 0.006f, -0.003f,  1.0f, 0.0f, 0.0f, 0.25f, 0.0f,  0.40f, 2.2f },
    { 720, 480, 1.29f, 0.45f,  1.15f, 2.0f, 0.8f, 0.016f, 0.14f,  6.6f, 1.6f, 2.6f, 1.0f,  0.025f, 0.024f, 0.017f, 6.0f,     // VHS-C
      0.78f, 0.045f, 0.98f,  0.055f, -0.004f, 0.014f,  1.0f, 0.65f, 8.0f, 2.2f, 0.22f,  0.0f, 0.0f },
    { 1440, 1080, 0.55f, 0.45f, 1.20f, 1.1f, 0.9f, 0.010f, 0.14f,  0.95f, 0.95f, 0.0f, 0.0f,  0.013f, 0.009f, 0.0f, 1.4f,    // HDV
      0.87f, 0.014f, 1.08f, -0.012f, 0.003f, 0.0f,  0.5f, 0.0f, 0.0f, 0.15f, 0.0f,  0.45f, 2.6f },
};
// the per-frame values of the camcorder stage (from the style and the sliders)
struct CamcCfg {
    int w, h; float s;                            // raster of this frame (never finer than the frame itself), its share of the full one
    float kp, slope, ped, sat, hc, hs, castB, castR, nat, gate;
    float smear, na, cna, tna, noiseX, noiseY, streakX, softX, softY, detail, detX, detY, core, lim, cx, cy;
    float delay, ring; int drop; bool line;
    float scan, qs, qsC, act; int blockSeedHold;  // qs, qsC: scale of the luma / colour quantisation tables
    float jitter, head, dropouts, broken, lost;
};
inline CamcCfg makeCamc(const Params& P, int W, int H) {
    const CamcStyle& st = kCamc[P.camcStyle < 0 ? 0 : (P.camcStyle > kNumCamc - 1 ? kNumCamc - 1 : P.camcStyle)];
    auto pos = [](float v) { return v > 0.0f ? v : 0.0f; };
    CamcCfg c;
    // 4:3 to 16:9 frames hold the whole raster; a wider frame has lost lines at the top and bottom, a narrower one pixels at the sides
    const double ar = (double)W / (double)H;
    const int iw = std::max(1, (int)std::floor((double)st.rw * std::min(1.0, ar * 0.75) + 0.5));
    const int ih = std::max(1, (int)std::floor((double)st.rl * std::min(1.0, 16.0 / (9.0 * ar)) + 0.5));
    c.w = P.camcRaster ? std::min(W, iw) : W; c.h = P.camcRaster ? std::min(H, ih) : H;
    const float s = P.camcRaster ? (float)c.w / (float)iw : 1.0f;      // sizes are in raster pixels: smaller when the frame is
    c.s = s;
    const float kn = P.camcKnee < 0.0f ? 0.0f : (P.camcKnee > 1.0f ? 1.0f : P.camcKnee);
    const float kp = st.knee - 0.3f * (kn - 0.5f);
    c.kp = kp < 0.5f ? 0.5f : (kp > 0.99f ? 0.99f : kp);
    c.slope = 0.9f - 0.6f * kn;                   // above the knee; then the hard clip
    c.ped = st.black * pos(P.camcBlack);
    c.sat = st.sat * pos(P.camcSat);
    c.hc = std::cos(st.hue); c.hs = std::sin(st.hue); c.castB = st.castB; c.castR = st.castR;
    c.nat = P.camcGamma == 1 ? 1.0f : 0.0f;
    c.gate = 0.55f;
    c.smear = st.smear * pos(P.camcSmear);
    const float nz = pos(P.camcNoise);
    c.na = st.noise * nz; c.cna = st.chromaNoise * nz; c.tna = st.tapeNoise * nz;
    c.noiseX = 0.45f * s; c.noiseY = 0.0f; c.streakX = st.streak * s;
    c.softX = st.softX * pos(P.camcSoft) * s; c.softY = st.softY * pos(P.camcSoft) * s;
    c.detail = st.detail * pos(P.camcDetail); c.detX = st.detX * s; c.detY = st.detY * s; c.core = st.core; c.lim = st.lim;
    c.cx = st.chromaX * pos(P.camcChroma) * s; c.cy = st.chromaY * pos(P.camcChroma) * s;
    c.delay = st.delay * pos(P.camcChroma) * s; c.drop = (int)(st.drop * pos(P.camcChroma) * s + 0.5f);
    c.ring = st.ring * pos(P.camcDetail);
    const float tape = pos(P.camcTape);
    c.jitter = st.jitter * tape * s; c.head = st.head * std::min(tape, 2.0f) * s; c.dropouts = st.dropouts * tape;
    c.lost = st.codec > 0.0f ? c.dropouts : 0.0f;              // digital tape: a dropout is a run of lost blocks
    if (st.codec > 0.0f) c.dropouts = 0.0f;
    c.line = c.jitter > 0.0f || c.head > 0.0f || c.dropouts > 0.0f || c.delay > 0.0f || c.drop > 0 || c.ring > 0.0f || c.tna > 0.0f;
    c.scan = P.camcScan < 0.0f ? 0.0f : (P.camcScan > 1.0f ? 1.0f : P.camcScan);
    const float j = P.camcJpeg < 0.0f ? 0.0f : (P.camcJpeg > 1.0f ? 1.0f : P.camcJpeg);
    c.qs = st.codec * pos(P.camcComp) + 10.0f * j * j;         // scale of the JPEG tables: 1 = quality 50, 5 = quality 10
    c.qsC = c.qs / (1.0f + 0.12f * c.qs);         // a little less for strong damage, so the picture does not lose its colour
    c.act = st.act * (c.qs > 0.0f ? st.codec * pos(P.camcComp) / c.qs : 0.0f);
    c.broken = P.camcGlitch < 0.0f ? 0.0f : (P.camcGlitch > 1.0f ? 1.0f : P.camcGlitch);
    c.blockSeedHold = 3;                                        // damaged blocks stay for this many frames
    return c;
}
// Camcorder blurs use a real-valued box radius (3 box passes have the variance of a gaussian of this sigma), so small sizes do
// not vanish and the sliders move smoothly. Whole part + fraction per axis, clamped to the frame (CPU and GPU).
inline void camcRadii(float sx, float sy, int W, int H, int& rx, float& fx, int& ry, float& fy) {
    const float rrx = sx > 0.0f ? (std::sqrt(4.0f * sx * sx + 1.0f) - 1.0f) * 0.5f : 0.0f;
    const float rry = sy > 0.0f ? (std::sqrt(4.0f * sy * sy + 1.0f) - 1.0f) * 0.5f : 0.0f;
    splitRadius(rrx, W, rx, fx); splitRadius(rry, H, ry, fy);
}
// CCD smear of one raster column: c = share of the column that is at white, e = mean light far above white (log footage). A clipped
// source cannot tell a lamp from a bright sky, so large white areas (c well above 4 % of the column) are taken as ordinary light.
inline float camcSmear(float c, float e, float amount) {
    return amount * 0.03f * (1.0f - std::exp(-(0.8f * c * std::exp(-25.0f * c) + 0.02f * e) / 0.03f));
}
// scene-linear (Rec.709 primaries) -> video code value: the camera curve, a straight knee above kp and a hard clip at white.
// Gamma = Video: the Rec.709 camera curve (shown on a gamma 2.4 display: darker mids, more contrast, the classic video look).
// Gamma = Natural (nat = 1): the exact inverse of the display (x^(1/2.4)), so the source tone is kept apart from knee / clip / lift.
inline float camcCurve(float x, float kp, float slope, float nat) {
    x = x > 0.0f ? x : 0.0f;
    float v = nat > 0.5f ? std::pow(x, 1.0f / 2.4f) : (x < 0.018f ? 4.5f * x : 1.099f * std::pow(x, 0.45f) - 0.099f);
    if (v > kp) v = kp + slope * (v - kp);
    return v < 1.0f ? v : 1.0f;
}
inline float camcStep(float a, float b, float x) { float t = (x - a) / (b - a); t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t); return t * t * (3.0f - 2.0f * t); }
// video code values -> Y'CbCr (Rec.709) with the camera's colour: hue and saturation, less colour in the dark (low-light chroma
// suppression) and near white (high-light suppression), a faint tint of the dark tones, the pedestal
inline void camcVideo(const float c[3], const CamcCfg& k, float o[3]) {
    const float r = camcCurve(c[0], k.kp, k.slope, k.nat), g = camcCurve(c[1], k.kp, k.slope, k.nat), b = camcCurve(c[2], k.kp, k.slope, k.nat);
    const float y = 0.2126f * r + 0.7152f * g + 0.0722f * b;
    const float cb = (b - y) / 1.8556f, cr = (r - y) / 1.5748f;
    const float m = k.sat * (k.gate + (1.0f - k.gate) * camcStep(0.0f, 0.22f, y)) * (1.0f - 0.75f * camcStep(0.88f, 1.0f, y));
    const float t = 1.0f - y, u = t * t;
    o[0] = k.ped + (1.0f - k.ped) * y;
    o[1] = (cb * k.hc - cr * k.hs) * m + k.castB * u;
    o[2] = (cb * k.hs + cr * k.hc) * m + k.castR * u;
}
// Detail circuit: d = Y - blur(Y); small differences are cored (noise is not sharpened), large ones limited (the flat, even
// width halo of a camcorder instead of an ever stronger one)
inline float camcDetail(float y, float bl, float gain, float core, float lim) {
    float d = y - bl;
    d *= d * d / (d * d + core * core + 1e-12f);
    d *= gain;
    return y + d / std::sqrt(1.0f + d * d / (lim * lim));
}
// Rounding of the quantiser. The step between two levels is a short ramp (12 % of a level) instead of a jump, so a difference in
// the last digit (CPU / GPU, one frame to the next) cannot make a block flip.
inline float camcQuant(float x) {
    const float f = std::floor(x);
    float t = (x - f - 0.44f) / 0.12f; t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return f + t * t * (3.0f - 2.0f * t);
}
// Tables of the block compression, one float array for CPU and GPU: [0] the 8-point DCT basis (8 x 8, u then x), [64] the 16-point
// one for the 4:2:0 colour (8 x 16: the lowest 8 frequencies, scaled so the coefficients match those of the halved picture),
// [192] the luma and [256] the colour quantisation steps for code values 0 .. 1.
enum { CAMC_T16 = 64, CAMC_TQY = 192, CAMC_TQC = 256, CAMC_TN = 320 };
inline const std::vector<float>& camcTables() {
    static const std::vector<float> t = [] {
        static const unsigned char qy[64] = {16,11,10,16,24,40,51,61, 12,12,14,19,26,58,60,55, 14,13,16,24,40,57,69,56, 14,17,22,29,51,87,80,62,
            18,22,37,56,68,109,103,77, 24,35,55,64,81,104,113,92, 49,64,78,87,103,121,120,101, 72,92,95,98,112,100,103,99};
        static const unsigned char qc[64] = {17,18,24,47,99,99,99,99, 18,21,26,66,99,99,99,99, 24,26,56,99,99,99,99,99, 47,66,99,99,99,99,99,99,
            99,99,99,99,99,99,99,99, 99,99,99,99,99,99,99,99, 99,99,99,99,99,99,99,99, 99,99,99,99,99,99,99,99};
        std::vector<float> v((size_t)CAMC_TN);
        const double pi = 3.14159265358979323846;
        for (int u = 0; u < 8; ++u) {
            const double a = u ? 1.0 : std::sqrt(0.5);
            for (int x = 0; x < 8; ++x) v[(size_t)(u * 8 + x)] = (float)(0.5 * a * std::cos((2 * x + 1) * u * pi / 16.0));
            for (int x = 0; x < 16; ++x) v[(size_t)(CAMC_T16 + u * 16 + x)] = (float)(0.5 * a * std::cos((2 * x + 1) * u * pi / 32.0));
        }
        for (int i = 0; i < 64; ++i) { v[(size_t)(CAMC_TQY + i)] = qy[i] / 255.0f; v[(size_t)(CAMC_TQC + i)] = qc[i] / 255.0f; }
        return v;
    }();
    return t;
}
// What the tape does to each raster line (made once per frame, read by CPU and GPU): shift to the right in pixels, dropout start /
// end pixel and level, noise of the head-switching lines at the bottom, share of the line that is replaced by it
inline std::vector<float> camcLines(const Params& P, const CamcCfg& c) {
    std::vector<float> L((size_t)c.h * CAMC_LINE_N, 0.0f);
    const uint32_t seed = hash32((uint32_t)(int64_t)std::floor(P.time) * 2246822519u ^ P.instanceSeed ^ 0xCA3Cu);
    const double t = P.time;
    const int hl = (int)(c.head + 0.5f);
    for (int y = 0; y < c.h; ++y) {
        float* l = &L[(size_t)y * CAMC_LINE_N];
        const double q = (double)y * 480.0 / std::max(c.h, 1);
        // slow bends that travel down the picture, plus a small error of every line
        l[0] = c.jitter * (0.55f * vnoise(q * 0.021 + t * 0.83, 3.7) + 0.45f * vnoise(q * 0.13 + t * 2.9, 9.1) + 0.35f * (2.0f * u01(hash32(seed ^ (uint32_t)(y * 7919 + 13))) - 1.0f));
        if (hl > 0 && y >= c.h - hl) {            // head switching: the last lines of the field are pulled sideways and noisy
            const float a = (float)(y - (c.h - hl) + 1) / (float)hl;
            l[0] += c.s * (6.0f + 34.0f * a * a) * (0.75f + 0.25f * vnoise(t * 1.7, 31.0)) + c.s * 3.0f * (2.0f * u01(hash32(seed ^ (uint32_t)(y * 104729 + 7))) - 1.0f);
            l[4] = 0.05f + 0.10f * a;
        }
    }
    // dropouts: short bright (sometimes dark) dashes with a tail, one or two lines high
    const float n = c.dropouts;
    int count = (int)n; if (u01(hash32(seed ^ 0x51u)) < n - (float)count) ++count;
    for (int i = 0; i < count; ++i) {
        const uint32_t h = hash32(seed ^ (0x9000u + (uint32_t)i * 131u));
        const int y = (int)(u01(h) * (float)c.h), high = 1 + (int)(hash32(h ^ 5u) & 1u);
        const float x0 = std::floor(u01(hash32(h ^ 1u)) * (float)c.w), len = (float)c.w * (0.01f + 0.10f * u01(hash32(h ^ 2u)) * u01(hash32(h ^ 3u)));
        const float level = (hash32(h ^ 4u) & 3u) ? 0.95f : 0.05f;
        for (int k = y; k < y + high && k < c.h; ++k) { float* l = &L[(size_t)k * CAMC_LINE_N]; l[1] = x0; l[2] = x0 + std::floor(len) + 2.0f; l[3] = level; }
    }
    return L;
}
// Damaged blocks of 16 x 16 raster pixels (made once per frame, read by CPU and GPU): source offset in pixels x / y, shift of Y',
// Cb, Cr, and one false frequency (basis u, v and its amount). Empty when nothing is damaged. Broken Blocks imitates bit errors in a
// JPEG / DV stream: from the error to the end of the run the blocks land in the wrong place and their level and colour drift, since
// each block's level is stored as the difference to the one before. lost: a digital tape dropout, covered with a neighbouring block.
inline std::vector<float> camcBlocks(const Params& P, const CamcCfg& c) {
    std::vector<float> M;
    if (!(c.broken > 0.0f) && !(c.lost > 0.0f)) return M;
    const int bw = (c.w + 15) / 16, bh = (c.h + 15) / 16, nb = bw * bh;
    auto need = [&] { if (M.empty()) M.assign((size_t)nb * CAMC_BLOCK_N, 0.0f); };
    if (c.lost > 0.0f) {
        const uint32_t s = hash32((uint32_t)(int64_t)std::floor(P.time) * 2654435761u ^ P.instanceSeed ^ 0xD70Bu);
        int count = (int)c.lost; if (u01(s) < c.lost - (float)count) ++count;
        for (int i = 0; i < count; ++i) {
            need();
            const uint32_t h = hash32(s ^ (77u + (uint32_t)i * 263u));
            const int b0 = (int)(u01(h) * (float)nb), len = 1 + (int)(hash32(h ^ 1u) % 5u);
            for (int b = b0; b < b0 + len && b < nb; ++b) { float* m = &M[(size_t)b * CAMC_BLOCK_N]; m[0] = (float)((int)(hash32(h ^ 2u) % 33u) - 16); m[1] = (hash32(h ^ 3u) & 1u) ? 16.0f : -16.0f; }
        }
    }
    if (c.broken > 0.0f) {
        need();
        const int64_t tick = (int64_t)std::floor(P.time / (double)c.blockSeedHold);
        const uint32_t s = hash32((uint32_t)tick * 3266489917u ^ P.instanceSeed ^ 0xB10Cu);
        const int runs = 1 + (int)(c.broken * c.broken * 14.0f + c.broken * 3.0f * u01(hash32(s ^ 9u)));
        for (int i = 0; i < runs; ++i) {
            uint32_t h = hash32(s ^ (1009u * (uint32_t)(i + 1)));
            auto rnd = [&] { h = hash32(h + 0x9e3779b9u); return u01(h); };
            const int b0 = (int)(rnd() * (float)nb);
            const int len = 2 + (int)((0.15f + 1.6f * c.broken) * rnd() * rnd() * 2.0f * (float)bw);
            const float dx = 16.0f * std::floor((rnd() * 2.0f - 1.0f) * (1.0f + 6.0f * c.broken) + 0.5f);
            float dY = 0.0f, dB = 0.0f, dR = 0.0f;
            const float a = 0.05f + 0.20f * c.broken;
            dB = (rnd() * 2.0f - 1.0f) * a; dR = (rnd() * 2.0f - 1.0f) * a;
            for (int b = b0; b < b0 + len && b < nb; ++b) {
                dY = clampf(dY + (rnd() * 2.0f - 1.0f) * a * 0.6f, -0.35f, 0.35f);
                dB = clampf(dB + (rnd() * 2.0f - 1.0f) * a * 0.35f, -0.28f, 0.28f);
                dR = clampf(dR + (rnd() * 2.0f - 1.0f) * a * 0.35f, -0.28f, 0.28f);
                float* m = &M[(size_t)b * CAMC_BLOCK_N];
                m[0] = dx; m[1] = 0.0f; m[2] = dY; m[3] = dB; m[4] = dR;
                const bool garbage = rnd() < 0.12f + 0.25f * c.broken;
                m[5] = std::floor(rnd() * 5.0f); m[6] = std::floor(rnd() * 5.0f); m[7] = garbage ? (rnd() * 2.0f - 1.0f) * (0.6f + 1.4f * c.broken) : 0.0f;
            }
        }
    }
    return M;
}
// Catmull-Rom weights at fraction t (the player's scaler)
inline void camcCubic(float t, float w[4]) {
    const float t2 = t * t, t3 = t2 * t;
    w[0] = -0.5f * t + t2 - 0.5f * t3; w[1] = 1.0f - 2.5f * t2 + 1.5f * t3; w[2] = 0.5f * t + 2.0f * t2 - 1.5f * t3; w[3] = -0.5f * t2 + 0.5f * t3;
}

// halation without the anti-halation layer (CineStill style "No Remjet"): much stronger and wider
inline void halationMods(const Params& P, float& radMul, float& strMul) {
    radMul = P.halRemjet ? 1.7f : 1.0f;
    strMul = P.halRemjet ? 3.0f : 1.0f;
}

inline float weaveRotMul(int style) { static const float v[5] = {0.0f, 1.0f, 2.0f, 3.0f, 0.3f}; return v[style < 0 ? 0 : (style > 4 ? 4 : style)]; }

// Bleach Bypass grain (Style menu 10% .. Full, 1.4.0). Skipping the bleach leaves the developed metallic silver in the film next
// to the dye clouds, in proportion to the density. Silver grains are sharp-edged, smaller than the dye clouds and neutral, and they
// add their own granularity on top of the dye grain, most where the film is dense. b (0..1) is the share of the silver kept:
//   amplitude      1 + 0.6 b (Full: between the 250 and 500 profiles), clump size 1 - 0.15 b (crisper, finer particles)
//   colour         the grain's colour amount x (1 - 0.8 b): Full is close to monochrome silver grain
//   edges          the grain edge boost + 0.8 b (hard silver particles)
//   by density     luma grain x (1 + 1.2 b w), w = the dense-film share (grainFineShare), and the texture moves toward the fine
//                  field by 0.5 b (1 - w): silver granularity follows the developed density
// While a Bleach Bypass style is chosen the ISO profile (50D / 250D / 500T) is not used.
inline float grainBleachOf(const Params& P) { return P.grainBleach <= 0.0f ? 0.0f : (P.grainBleach >= 1.0f ? 1.0f : P.grainBleach); }
inline float grainSilverGain(const Params& P) { return 1.2f * grainBleachOf(P); }
inline float grainSilverFine(const Params& P) { return 0.5f * grainBleachOf(P); }
// grain ISO profiles (50 / 250 / 500): amplitude and clump size (or the Bleach Bypass profile)
inline float grainIsoAmp(const Params& P) {
    const float b = grainBleachOf(P); if (b > 0.0f) return 1.0f + 0.6f * b;
    static const float v[3] = {0.60f, 1.0f, 1.45f}; return v[P.grainIso < 0 ? 0 : (P.grainIso > 2 ? 2 : P.grainIso)];
}
inline float grainIsoSize(const Params& P) {
    const float b = grainBleachOf(P); if (b > 0.0f) return 1.0f - 0.15f * b;
    static const float v[3] = {0.85f, 1.0f, 1.2f}; return v[P.grainIso < 0 ? 0 : (P.grainIso > 2 ? 2 : P.grainIso)];
}
// manual grain size multiplier (the Size slider): scales the clump size on top of Gauge / ISO / Softness; the noise stays unit variance
inline float grainSizeMul(const Params& P) { return P.grainSize < 0.25f ? 0.25f : (P.grainSize > 4.0f ? 4.0f : P.grainSize); }
// Softness (0..1, default 0.5) scales the grain size by 0.5 .. 1.5 on top of Size; 0.5 is exactly the old default.
inline float grainSoftMul(const Params& P) { return 0.5f + (P.grainSoft < 0.0f ? 0.0f : (P.grainSoft > 1.0f ? 1.0f : P.grainSoft)); }
// Edge boost (clearer grain particles): Size > 1 ramps it in over Size 1 -> 1.5; Softness below its default adds more of it, so a
// harder grain also works where the grain is already one pixel (the blur cannot get any smaller there). 0 at the defaults.
inline float grainShape(const Params& P) {
    const float t = (grainSizeMul(P) - 1.0f) * 2.0f, size = t <= 0.0f ? 0.0f : (t >= 1.0f ? 1.0f : t);
    const float u = (0.5f - P.grainSoft) * 2.0f, hard = u <= 0.0f ? 0.0f : (u >= 1.0f ? 1.0f : u);
    const float s = size + hard + 0.8f * grainBleachOf(P);        // Bleach Bypass: hard-edged silver particles
    return s > 1.5f ? 1.5f : s;
}
inline float grainEdgeRadius(float rr) { const float r = 2.0f * rr; return r < 1.0f ? 1.0f : (r > 256.0f ? 256.0f : r); }   // radius of the blur that is subtracted
// Box radius (real number, so the Size and Softness sliders are smooth) for the grain blur. sigBase is the blur sigma at the default
// Softness (0.5), m = Size x Softness factor. m = 1 gives exactly the old whole-number radius; other values move the radius continuously
// from there (never below 0 = one-pixel grain).
inline float grainRadiusReal(float sigBase, float m) {
    // radius R = r + f of the 3-pass box (weights f, 1 .. 1, f) whose variance is exactly sigma^2. Before, the default size was
    // rounded to a whole radius, so the grain jumped from unblurred (1080p) to 1.3x too coarse (4K) instead of keeping its size
    // relative to the frame.
    const double s2 = (double)sigBase * m * sigBase * m;
    if (!(s2 > 0.0)) return 0.0f;
    auto var3 = [](double R) {
        const double r = std::floor(R), f = R - r;
        return 3.0 * (r * (r + 1.0) * (2.0 * r + 1.0) / 3.0 + 2.0 * f * (r + 1.0) * (r + 1.0)) / (2.0 * r + 1.0 + 2.0 * f);
    };
    double lo = 0.0, hi = 256.0;
    for (int i = 0; i < 40; ++i) { const double mid = 0.5 * (lo + hi); if (var3(mid) < s2) lo = mid; else hi = mid; }
    return (float)(0.5 * (lo + hi));
}

// Film sharpness (Physical engine, Film Sharpness = Datasheet): per layer, the light scatter (two gaussians standing for the
// exponential line spread of a, cascaded with the gaussian g) on the layer exposure and the adjacency blur (s) on its density,
// as box radii for this frame; the film's size in pixels follows the Grain Gauge. CPU and GPU use the same radii.
struct MtfBox { int rx, ry; float fx, fy; };   // a 3-pass box blur: whole + fractional radius per axis
inline MtfBox mtfBox(float sigma, int W, int H) {
    MtfBox b; const float rr = grainRadiusReal(sigma, 1.0f);          // 3-pass box of exactly this variance
    splitRadius(rr, W, b.rx, b.fx); splitRadius(rr, H, b.ry, b.fy);
    return b;
}
// The interimage inhibitor's diffusion (DIR Diffusion, um on the film) is sized the same way.
struct PhysMtf {
    bool on;
    float w;                        // weight of the narrower scatter gaussian
    MtfBox s1[3], s2[3], adj[3];    // scatter narrow / wide, adjacency diffusion
    float k[3];                     // adjacency strength
    bool dirOn;                     // interimage with diffusion (else per pixel)
    MtfBox dir;                     // its diffusion
};
inline PhysMtf physicalMtfSetup(const Params& P, const PhysNeg& n, int W, int H) {
    PhysMtf m;
    m.on = P.physicalMtf > 0 && W > 1 && H > 1;
    m.w = kMtfLorentzW;
    const float pxPerUm = (float)W / (kGaugeFrameMm[clampi(P.grainGauge, 0, kNumGauges - 1)] * 1000.0f);
    for (int c = 0; c < 3; ++c) {
        const float a = n.mtf[c][0], g = n.mtf[c][1];
        m.s1[c] = mtfBox(std::sqrt(kMtfLorentzC1 * a * kMtfLorentzC1 * a + g * g) * pxPerUm, W, H);
        m.s2[c] = mtfBox(std::sqrt(kMtfLorentzC2 * a * kMtfLorentzC2 * a + g * g) * pxPerUm, W, H);
        m.adj[c] = mtfBox(n.mtf[c][3] * pxPerUm, W, H);
        m.k[c] = std::max(0.0f, n.mtf[c][2]);
    }
    m.dirOn = n.ii != 0.0f && P.physicalDirSize > 0.0f && W > 1 && H > 1;
    m.dir = mtfBox(std::max(0.0f, P.physicalDirSize) * pxPerUm, W, H);
    return m;
}


// bloom (optical diffuse glow): per-format radius / strength
struct BloomGauge { float radiusFrac, strength; };
static const BloomGauge kBloom[kNumGauges] = {{0.020f, 1.5f}, {0.014f, 1.2f}, {0.010f, 1.0f}, {0.0084f, 0.9f}, {0.007f, 0.8f}};   // 8mm, 16mm, Super 35, full-frame 35, 65mm
static const float kBloomLo = -0.5f, kBloomHi = 2.5f;                  // highlight knee (stops relative to 18 % grey)

// ------------------------------------------------------------------ plane utilities
// Allocator that leaves new floats uninitialised: every plane is completely written by its first stage (decode, a blur, the
// noise), so zero-filling it first (std::vector's default) was a wasted pass over the whole frame for each plane.
template <class T> struct NoInitAlloc : std::allocator<T> {
    template <class U> struct rebind { typedef NoInitAlloc<U> other; };
    NoInitAlloc() noexcept {}
    template <class U> NoInitAlloc(const NoInitAlloc<U>&) noexcept {}
    template <class U> void construct(U* p) { ::new ((void*)p) U; }
    template <class U, class... A> void construct(U* p, A&&... a) { ::new ((void*)p) U(std::forward<A>(a)...); }
};
typedef std::vector<float, NoInitAlloc<float> > Plane;

// White noise -> blurred -> times gain, into out. Small radii: each row of noise is made, blurred and written in one go; the plane
// is only written once. tmp: a plane of the same size.
inline void noiseField(Plane& out, Plane& tmp, int W, int H, uint32_t seedStatic, uint32_t seedFrame, float rough,
                       int rx, float fx, int ry, float fy, float gain) {
    const float a = std::sqrt(clampf(1.0f - rough, 0.0f, 1.0f)), b = std::sqrt(clampf(rough, 0.0f, 1.0f));
    auto noiseRow = [=](int y, float* o, float g) {
        const uint32_t i0 = (uint32_t)((size_t)y * W);
        const F4 ag(a * g), bg(b * g);
        if (a == 0.0f) forFours(0, (size_t)W, [&](size_t x, int n) { storeN(o + x, bg * gaussHash4(seedFrame, i0 + (uint32_t)x), n); });
        else forFours(0, (size_t)W, [&](size_t x, int n) { storeN(o + x, ag * gaussHash4(seedStatic, i0 + (uint32_t)x) + bg * gaussHash4(seedFrame, i0 + (uint32_t)x), n); });
    };
    if (boxUsesFir(rx, fx, W) && boxUsesFir(ry, fy, H)) {
        const BoxFir kx = makeBoxFir(rx, fx, gain), ky = makeBoxFir(ry, fy);
        const float g = kx.m > 0 ? 1.0f : gain;                  // the gain goes with the horizontal weights
        firBlur([&](int y, float* buf) -> const float* { noiseRow(y, buf, g); return buf; }, out.data(), W, H, kx, ky);
        return;
    }
    parallelFor((size_t)H, [&](size_t y0, size_t y1) { for (size_t y = y0; y < y1; ++y) noiseRow((int)y, &out[y * (size_t)W], gain); }, 16);
    boxPasses(out.data(), out.data(), tmp.data(), W, H, rx, fx, ry, fy);
}
// unit-RMS noise blurred with the whole-number box radii of a sigma
inline void makeNoise(Plane& out, Plane& tmp, int W, int H, uint32_t seedStatic, uint32_t seedFrame,
                      float rough, float sx, float sy) {
    noiseField(out, tmp, W, H, seedStatic, seedFrame, rough, std::min(boxRadius(sx), W - 1), 0.0f, std::min(boxRadius(sy), H - 1), 0.0f, noiseGain(sx, sy, W, H));
}

// same noise, but blurred with real-valued box radii (grain with the Size slider)
inline void makeNoiseRad(Plane& out, Plane& tmp, int W, int H, uint32_t seedStatic, uint32_t seedFrame,
                         float rough, float rrx, float rry, float shape = 0.0f) {
    const size_t N = (size_t)W * H;
    int rx, ry; float fx, fy;
    splitRadius(rrx, W, rx, fx); splitRadius(rry, H, ry, fy);
    noiseField(out, tmp, W, H, seedStatic, seedFrame, rough, rx, fx, ry, fy, noiseGainF(rx, fx, ry, fy));
    if (shape > 0.0f) {      // edge boost: out = (out * (1 + shape) - shape * blur2(out)) * gain
        int sx, sy; float gx, gy;
        splitRadius(grainEdgeRadius(rrx), W, sx, gx); splitRadius(grainEdgeRadius(rry), H, sy, gy);
        Plane bl(N);
        boxPasses(out.data(), bl.data(), tmp.data(), W, H, sx, gx, sy, gy);
        const float g2 = edgeBoostGain(rx, fx, ry, fy, sx, gx, sy, gy, shape);
        const float one = (1.0f + shape) * g2, mw = -shape * g2;
        parallelFor(N, [&](size_t i0, size_t i1) { forFours(i0, i1, [&](size_t i, int n) { storeN(&out[i], loadN(&out[i], n) * F4(one) + loadN(&bl[i], n) * F4(mw), n); }); });
    }
}

// grain strength by tone: shadows / mid-tones / highlights (piecewise linear over the display-referred tone proxy)
// style 0 Simple: linear between the three tones; 1 Smooth: quadratic (Bernstein) blend, (1-v)^2 sh + 2v(1-v) mid + v^2 hi
template <class F>
FILM_INLINE F toneGain3(F v, float sh, float mid, float hi, int style = 0) {
    v = vclamp(v, F(0.0f), F(1.0f));
    if (style == 1) { const F u = F(1.0f) - v; return u * u * F(sh) + F(2.0f) * u * v * F(mid) + v * v * F(hi); }
    return vselect(vgt(F(0.5f), v), F(sh) + F(mid - sh) * (v * F(2.0f)), F(mid) + F(hi - mid) * (v * F(2.0f) - F(1.0f)));
}
// Roughness: moves the luma grain's fine share w (0..1) toward the coarse field (r > 0: w x (1 - r)) or the fine one
// (r < 0: w + (1 - w) x -r). The two fields are unit variance and independent, so the grain amount does not change.
template <class F>
FILM_INLINE F grainRoughShare(F w, float r) { return r >= 0.0f ? w * F(1.0f - r) : w + (F(1.0f) - w) * F(-r); }

// display-referred tone proxy in [0,1] used for tone-dependent grain
template <class F>
FILM_INLINE F toneProxy(F lin) { return F(1.0f) / (F(1.0f) + vexp(F(0.2f) - F(0.6f) * stopsOf(lin))); }

// curve scale of the gamut compression: depends only on the amount, so it is worked out once per frame (gamutScale)
inline float gamutScale(float amount) {
    const float thr = 1.0f - 0.2f * amount, lim = 1.2f, pw = 1.2f;
    return (lim - thr) / std::pow(std::pow((1.0f - thr) / (lim - thr), -pw) - 1.0f, 1.0f / pw);
}
inline void gamutCompress(float* c, float amount, float s) {
    if (amount <= 0.0f) return;
    float m = std::max(c[0], std::max(c[1], c[2]));
    if (m <= 1e-6f) return;
    const float thr = 1.0f - 0.2f * amount, pw = 1.2f;
    for (int i = 0; i < 3; ++i) {
        float d = (m - c[i]) / m;
        if (d > thr) {
            float x = (d - thr) / s;
            d = thr + s * x / std::pow(1.0f + std::pow(x, pw), 1.0f / pw);
            c[i] = m - d * m;
        }
    }
}
// four pixels: most have nothing to compress (no channel further than thr below the largest); the others one by one
FILM_INLINE void gamutCompress4(F4* c, float amount, float s) {
    const F4 m = vmax(c[0], vmax(c[1], c[2])), lo = vmin(c[0], vmin(c[1], c[2])), z(0.0f);
    float over[4]; store4(over, vselect(vgt(m, F4(1e-6f)), vmax(m - lo - F4(1.0f - 0.2f * amount) * m, z), z));
    if (!(over[0] > 0.0f || over[1] > 0.0f || over[2] > 0.0f || over[3] > 0.0f)) return;
    float t[3][4]; for (int k = 0; k < 3; ++k) store4(t[k], c[k]);
    for (int j = 0; j < 4; ++j) { float v[3] = {t[0][j], t[1][j], t[2][j]}; gamutCompress(v, amount, s); for (int k = 0; k < 3; ++k) t[k][j] = v[k]; }
    for (int k = 0; k < 3; ++k) c[k] = load4(t[k]);
}
inline void gamutCompress(float* c, float amount) { if (amount > 0.0f) gamutCompress(c, amount, gamutScale(amount)); }

// ------------------------------------------------------------------ lab
// per-frame part of the lab: printer lights and the split-tone direction (worked out once, not for every pixel)
struct LabCfg { float lights[3], dv[3]; };
inline LabCfg makeLab(const Params& P) {
    LabCfg L;
    for (int i = 0; i < 3; ++i) L.lights[i] = (P.printerInvert ? 1.0f : -1.0f) * P.pLight[i] / 7.0f;
    const float hueR = P.splitHue * 0.0174533f;
    const float d0 = 0.5f + 0.5f * std::cos(hueR), d1 = 0.5f + 0.5f * std::cos(hueR - 2.0944f), d2 = 0.5f + 0.5f * std::cos(hueR + 2.0944f);
    const float dm = (d0 + d1 + d2) / 3.0f;
    L.dv[0] = d0 - dm; L.dv[1] = d1 - dm; L.dv[2] = d2 - dm;
    return L;
}
// Lab Contrast in stops: gain 1 + 0.1 c below mid grey, 1 + 0.3 c above, joined smoothly over about half a stop (softplus).
// Before, the gain switched at exactly 0, a slope break of ~20 % at mid grey that showed as a line in smooth gradients.
inline float labContrastCurve(float x, float c) {
    const float a = 1.0f + c * 0.10f, b = 1.0f + c * 0.30f, w = 0.5f;
    return a * x + (b - a) * w * (std::log(1.0f + std::exp(-std::fabs(x) / w)) + std::max(x, 0.0f) / w - 0.69314718f);
}
inline void labColor(const Params& P, const LabCfg& LC, float* c) {
    // 1) printer lights, push/pull, contrast, split tone in log domain
    const float* lights = LC.lights;
    const float* dv = LC.dv;
    const float Lx = stopsOf(luma3(c));
    for (int i = 0; i < 3; ++i) {
        float x = stopsOf(c[i]) + lights[i];
        x += P.pushPull * 0.45f * (1.0f - smooth01(-5.0f, 1.0f, x));
        x = labContrastCurve(x, P.labContrast);
        if (P.splitIntensity > 0.0f) {
            float t = Lx - P.splitPivot;
            float at = std::fabs(t);
            float tt = at <= P.splitDead ? 0.0f : clampf((at - P.splitDead) / 4.0f, 0.0f, 1.0f);
            float sh = t < 0 ? tt : 0.0f, hi = t > 0 ? tt : 0.0f;
            x += P.splitIntensity * (sh * P.splitSh - hi * P.splitHi) * dv[i] * 0.9f;
        }
        c[i] = fromStops(x);
    }

    // 2) richness / vibrance / colour density (linear domain, chroma-aware)
    float mx = std::max(c[0], std::max(c[1], c[2])), mn = std::min(c[0], std::min(c[1], c[2]));
    float chroma = mx > 1e-6f ? clampf((mx - mn) / mx, 0.0f, 1.0f) : 0.0f;
    float L = luma3(c);
    float satGain = 1.0f + P.richness * 0.7f * (1.0f - chroma) * (1.0f - chroma);
    float skin = 0.0f;
    if (c[0] > c[1] && c[1] > c[2] && (c[0] - c[2]) > 1e-6f) {
        float r = (c[1] - c[2]) / (c[0] - c[2]);
        skin = smooth01(0.15f, 0.35f, r) * (1.0f - smooth01(0.55f, 0.75f, r));
    }
    if (P.vibrance >= 0.0f) satGain += P.vibrance * 0.9f * (1.0f - chroma) * (1.0f - 0.6f * skin);
    else satGain += P.vibrance; // negative: desaturate toward luma (mono-like)
    if (satGain < 0.0f) satGain = 0.0f;
    // rounded chroma: |chroma| has a corner where a stock's cast changes sign at mid grey, which put a crease in the tone curve
    const float chS = (std::sqrt(chroma * chroma + 0.0025f) - 0.05f) * 1.0526315f;   // / (sqrt(1 + 0.05^2) - 0.05): chroma 1 stays 1
    float dens = fastExp2(P.colorDensity * chS * 0.6f);
    for (int i = 0; i < 3; ++i) c[i] = (L + (c[i] - L) * satGain) * dens;
}
inline void labColor(const Params& P, float* c) { labColor(P, makeLab(P), c); }

inline bool labIsIdentity(const Params& P) {
    return P.pLight[0] == 0 && P.pLight[1] == 0 && P.pLight[2] == 0 && P.pushPull == 0 && P.labContrast == 0 &&
           P.splitIntensity == 0 && P.richness == 0 && P.vibrance == 0 && P.colorDensity == 0;
}

// ------------------------------------------------------------------ print
struct PrintCfg { float tone, color, neutral, black, rolloff, printLike; bool tele; };

inline PrintCfg makePrint(const Params& P) {
    PrintCfg c; c.rolloff = 0.5f; c.printLike = 0.0f; c.tele = false;
    if (P.printSystem == 1) {
        c.tele = true; c.tone = 1.0f; c.color = 1.0f; c.neutral = 1.0f;
        c.black = P.teleBlack; c.rolloff = P.teleRolloff; c.printLike = P.telePrintColor;
        return c;
    }
    switch (P.printStyle) {
        case 0: c.tone = -1.0f; c.color = 0.0f; c.neutral = 0.0f; c.black = 1.0f; break;
        case 1: c.tone = -0.3f; c.color = 0.35f; c.neutral = 0.2f; c.black = 0.7f; break;
        case 2: c.tone = 1.0f; c.color = 1.0f; c.neutral = 1.0f; c.black = 0.0f; break;
        default: c.tone = P.pTone; c.color = P.pColor; c.neutral = P.pNeutral; c.black = P.pBlack; break;
    }
    return c;
}

template <class F>
FILM_INLINE F printY(const PrintCfg& c, F x) {
    float t01 = (c.tone + 1.0f) * 0.5f;
    float k0 = 1.05f - 0.25f * t01;
    float kt = k0 * (0.95f - 0.10f * t01);
    float ks = k0 * (0.95f - 0.20f * t01);
    if (c.tele) ks *= lerpf(1.4f, 0.55f, c.rolloff);
    const F u = vclamp((x + F(1.0f)) * F(0.5f), F(0.0f), F(1.0f)), t = u * u * (F(3.0f) - F(2.0f) * u);      // smooth01(-1, 1, x)
    const F k = F(kt) * (F(1.0f) - t) + F(ks) * t;
    const F y = F(1.0f) / (F(1.0f) + vexp(F(0.2f) - k * x));
    const float bl = 0.02f * c.black;
    return y * F(1.0f - bl) + F(bl);
}

// ------------------------------------------------------------------ grain: mean-preserving exposure and texture (1.2.0)
// A film's tone curve is measured as the average over many grains (48 um microdensitometer), and physical grain models such as
// Newson et al.'s inhomogeneous Boolean model choose the grain density so that the expected value equals the input. Grain applied
// in stops before the print curve does not do that: the print toe is convex and the shoulder concave, so strong grain lifted the
// shadows (up to +1 stop at Strength 3, 8mm / high ISO) and dimmed the highlights. grainMeanShift() returns the exposure offset
// (stops) that keeps the mean displayed light of a channel equal to the grain-free value. Same code in film_kernels.cl.
struct GrainView {
    bool print;            // Full mode: through lab tone + print; otherwise the output is linear in exposure
    PrintCfg pc;
    float lights[3], push, contrast;
};
inline GrainView makeGrainView(const Params& P) {
    // physical, and the Look-based engine's Linear / Cineon / print-film outputs: grain before the negative, linear mean kept
    GrainView g; g.print = P.mode == MODE_FULL && !usesPhysicalFilm(P) && lookOutKind(P.printSystem) == LOOK_OUT_CURVE; g.pc = makePrint(P);
    for (int i = 0; i < 3; ++i) g.lights[i] = (P.printerInvert ? 1.0f : -1.0f) * P.pLight[i] / 7.0f;
    g.push = P.pushPull; g.contrast = P.labContrast;
    return g;
}
// displayed (linear) light of channel k for negative exposure x (stops), with the pixel's print cast
inline float grainShown(const GrainView& g, int k, float x, float cast) {
    float xl = x + g.lights[k];
    xl += g.push * 0.45f * (1.0f - smooth01(-5.0f, 1.0f, xl));
    xl = labContrastCurve(xl, g.contrast);
    const float y = printY(g.pc, xl + cast);
    return std::max(std::pow(std::max(y, 0.0f), 2.4f), 1e-20f);
}
// sp / sm: spread (stops) of the positive / negative half of the grain (+ streak) noise (they differ with Bright grains). The
// expectation uses the 3-point Gauss rule of the half-normal distribution on each side (exact for the moments 0..5 of |n|;
// the print toe is too curved for fewer points with strong grain), then secant steps on log2(mean).
inline float grainMeanShift(const GrainView& g, int k, float x, float cast, float sp, float sm) {
    if (!(sp > 1e-5f || sm > 1e-5f)) return 0.0f;
    const float n1 = 0.269484f, n2 = 1.199609f, n3 = 2.545268f, w1 = 0.2516455f, w2 = 0.2236835f, w3 = 0.0246715f;   // halved weights
    if (!g.print)
        return -std::log2(w1 * (std::exp2(n1 * sp) + std::exp2(-n1 * sm)) + w2 * (std::exp2(n2 * sp) + std::exp2(-n2 * sm)) +
                          w3 * (std::exp2(n3 * sp) + std::exp2(-n3 * sm)));
    const float t = std::log2(grainShown(g, k, x, cast));
    const float sl = std::max((std::log2(grainShown(g, k, x + 0.25f, cast)) - std::log2(grainShown(g, k, x - 0.25f, cast))) * 2.0f, 0.05f);
    auto err = [&](float m) {
        return std::log2(w1 * (grainShown(g, k, x + m + n1 * sp, cast) + grainShown(g, k, x + m - n1 * sm, cast)) +
                         w2 * (grainShown(g, k, x + m + n2 * sp, cast) + grainShown(g, k, x + m - n2 * sm, cast)) +
                         w3 * (grainShown(g, k, x + m + n3 * sp, cast) + grainShown(g, k, x + m - n3 * sm, cast))) - t;
    };
    // secant iterations: the first step uses the local slope, later ones the slope between the last two estimates
    float m0 = 0.0f, e0 = err(m0), m1 = clampf(-e0 / sl, -4.0f, 2.0f);
    for (int it = 0; it < 2; ++it) {
        const float e1 = err(m1);
        const float d = e1 - e0;
        const float s = std::fabs(d) > 1e-6f ? (m1 - m0) / d : 1.0f / sl;
        m0 = m1; e0 = e1;
        m1 = clampf(m1 - e1 * (s > 0.0f ? s : 1.0f / sl), -4.0f, 2.0f);
    }
    return m1;
}
// The shift depends smoothly on the channel's exposure x and its grain spread, so it is tabulated once per frame (Full mode):
// x from -14 to +10 stops in 1/8 stop, grain sigma from 0 to the frame's largest in 24 steps, per channel, bilinear lookup.
// The print cast is taken for a neutral pixel of that exposure (the cast follows the pixel's luma; it is small).
struct GrainLut {
    static const int NX = 193, NS = 24;
    float x0 = -14.0f, dx = 0.125f, smax = 0.0f;
    std::vector<float> mu;                                    // [k][s][x]
    float at(int k, float x, float sg) const {
        float fx = physicalTableIndex((x - x0) / dx, (float)(NX - 1)), fs = smax > 0.0f ? physicalTableIndex(sg / smax * (NS - 1), (float)(NS - 1)) : 0.0f;   // NaN-safe
        int ix = std::min((int)fx, NX - 2), is = std::min((int)fs, NS - 2);
        fx -= (float)ix; fs -= (float)is;
        const float* m = &mu[((size_t)k * NS + is) * NX + ix];
        const float a = m[0] + (m[1] - m[0]) * fx, b = m[NX] + (m[NX + 1] - m[NX]) * fx;
        return a + (b - a) * fs;
    }
    FILM_INLINE F4 at(int k, F4 x, F4 sg) const {
        const F4 px = vclamp((x - F4(x0)) * F4(1.0f / dx), F4(0.0f), F4((float)(NX - 1))), ps = vclamp(sg * F4(smax > 0.0f ? (NS - 1) / smax : 0.0f), F4(0.0f), F4((float)(NS - 1)));
        const F4 ix = vmin(px, F4((float)(NX - 2))), is = vmin(ps, F4((float)(NS - 2)));
        int32_t i[4], j[4]; F4 fx, fs; index4(ix, i, fx); index4(is, j, fs);
        fx = fx + (px - ix); fs = fs + (ps - is);                // the last sample: 1 in the last cell
        float t[4][4];
        for (int l = 0; l < 4; ++l) { const float* m = &mu[((size_t)k * NS + (size_t)j[l]) * NX + (size_t)i[l]]; t[l][0] = m[0]; t[l][1] = m[1]; t[l][2] = m[NX]; t[l][3] = m[NX + 1]; }
        F4 m0, m1, m2, m3; transpose4(t[0], t[1], t[2], t[3], m0, m1, m2, m3);
        const F4 a = m0 + (m1 - m0) * fx, b = m2 + (m3 - m2) * fx;
        return a + (b - a) * fs;
    }
};
// shift for the linear outputs (Negative / H&G Only): closed form, the same for every exposure
template <class F>
FILM_INLINE F grainMeanShiftLinear(F sp, F sm) {
    const F n1(0.269484f), n2(1.199609f), n3(2.545268f), z(0.0f);
    const F s = F(0.2516455f) * (vexp2(n1 * sp) + vexp2(z - n1 * sm)) + F(0.2236835f) * (vexp2(n2 * sp) + vexp2(z - n2 * sm)) +
                F(0.0246715f) * (vexp2(n3 * sp) + vexp2(z - n3 * sm));
    return vselect(vgt(vmax(sp, sm), F(1e-5f)), z - vlog2(s), z);
}
// largest grain sigma of the frame (the table's sigma range)
inline float grainLutSmax(const Params& P, float baseAmp) {
    const float tg = std::max(P.gSh, std::max(P.gMid, P.gHi));
    float ch = 0.0f; for (int k = 0; k < 3; ++k) ch = std::max(ch, P.chan[k]);
    return std::max(baseAmp * tg * ch, 1e-6f);
}
// everything the table depends on (to reuse it while the settings do not change)
inline std::vector<float> grainLutKey(const Params& P, float baseAmp, float streak) {
    const PrintCfg pc = makePrint(P);
    return {(float)P.mode, (float)P.engineMode, (float)P.printSystem, pc.tone, pc.color, pc.neutral, pc.black, pc.rolloff, pc.printLike, pc.tele ? 1.0f : 0.0f,
            P.printerInvert ? 1.0f : 0.0f, P.pLight[0], P.pLight[1], P.pLight[2], P.pushPull, P.labContrast, P.granuleBright, P.granuleDark,
            P.gSh, P.gMid, P.gHi, P.chan[0], P.chan[1], P.chan[2], baseAmp, streak};
}
// baseAmp: grain amplitude before the tone weights; streak: grainStreaks * 0.25
inline void makeGrainLut(const Params& P, float baseAmp, float streak, GrainLut& L) {
    const GrainView gv = makeGrainView(P);
    const float tilt = (1.0f - gv.pc.color) * (1.0f - gv.pc.neutral), gb = P.granuleBright, gd = P.granuleDark;
    L.smax = grainLutSmax(P, baseAmp);
    L.mu.assign((size_t)3 * GrainLut::NS * GrainLut::NX, 0.0f);
    // one row (channel k, sigma step is) per task: in Full mode with the Cinema / Telecine print a row is ~190 mean-shift
    // solutions through the print curve (the whole table ~10 ms on one core). Every entry is computed on its own: same table.
    parallelFor((size_t)3 * GrainLut::NS, [&](size_t r0, size_t r1) {
    for (size_t row = r0; row < r1; ++row) {
        const int k = (int)(row / GrainLut::NS), is = (int)(row % GrainLut::NS);
        const float ss = streak > 0.0f ? streak * (k == 1 ? 1.0f : 1.118034f) : 0.0f;
        const float sg = L.smax * is / (GrainLut::NS - 1);
        const float sp = std::sqrt(sg * (1.0f + gb) * sg * (1.0f + gb) + ss * ss), sm = std::sqrt(sg * (1.0f + gd) * sg * (1.0f + gd) + ss * ss);
        for (int ix = 0; ix < GrainLut::NX; ++ix) {
            const float x = L.x0 + L.dx * ix, ts = std::tanh(x / 3.0f) * tilt;
            const float cast = k == 0 ? 0.25f * ts : (k == 1 ? (ts > 0 ? 0.06f * ts : 0.0f) : -0.25f * ts);
            L.mu[((size_t)k * GrainLut::NS + is) * GrainLut::NX + ix] = gv.print ? grainMeanShift(gv, k, x, cast, sp, sm) : grainMeanShiftLinear(sp, sm);
        }
    }
    }, 1);
}
// The table only changes with the settings in grainLutKey(), so it is kept between frames (CPU and GPU, every plug-in instance):
// the last few tables by key, most recently used first. Before, the CPU engine rebuilt it for every frame.
inline std::shared_ptr<const GrainLut> grainLutCached(const Params& P, float baseAmp, float streak) {
    typedef std::pair<std::vector<float>, std::shared_ptr<const GrainLut> > Entry;
    static std::mutex m;
    static std::vector<Entry> cache;
    static const size_t kMax = 8;
    std::vector<float> key = grainLutKey(P, baseAmp, streak);
    {
        std::lock_guard<std::mutex> l(m);
        for (size_t i = 0; i < cache.size(); ++i)
            if (cache[i].first == key) {
                Entry e = cache[i];
                cache.erase(cache.begin() + (std::ptrdiff_t)i); cache.insert(cache.begin(), e);
                return e.second;
            }
    }
    std::shared_ptr<GrainLut> L = std::make_shared<GrainLut>();
    makeGrainLut(P, baseAmp, streak, *L);                     // outside the lock (two threads may both build it: same table)
    std::lock_guard<std::mutex> l(m);
    cache.insert(cache.begin(), Entry(std::move(key), L));
    if (cache.size() > kMax) cache.pop_back();
    return L;
}
// Texture: in a Boolean grain model the correlation between neighbouring points narrows as the grains crowd together. With
// coverage u = 1 - 10^-D (D = negative density) the share of correlation that is lost at the half-overlap distance is
// (q - 1) / (q + 1), q = (1 - u)^-1/2 = 10^(D/2), i.e. tanh(D ln10 / 4). The luma grain mixes a coarse and a fine field by that
// share: thin negative (scene shadows) shows the grain clumps, dense negative (highlights) a finer texture.
template <class F>
FILM_INLINE F grainFineShare(F lumaStops) {
    const F dl = F(0.67f) + F(0.18f) * lumaStops;                     // colour negative: ~0.7 above base at mid grey, gamma ~0.6
    const F D = F(0.03f) + F(0.1f * 0.69314718f) * vlog2(F(1.0f) + vexp(dl * F(10.0f)));   // soft floor near base density
    return vtanh(F(0.5756463f) * D);
}
static const float kGrainCoarse = 1.45f, kGrainFine = 0.6f;          // sizes of the two luma fields relative to the grain sigma

// ------------------------------------------------------------------ grain in negative density (1.5.0, physical engine)
// Grain Model = Density. The grain is put on the developed negative's density, so it reaches the picture through the print
// (or scan) the way a real negative's grain does. Grain on the exposure (Exposure model) is the same at every exposure; real
// grain is not, and differs by film type (Ilford / Harman XP2 Super datasheet: "down-rated or overexposed XP2 SUPER negatives
// have finer grain, the opposite of that expected and obtained with conventional films"):
//  - silver (conventional black-and-white): a layer's density is the sum of many silver grains, so its variance grows with the
//    density above base (Selwyn: var D proportional to D, as for Poisson counts): an over-exposed (denser) negative is grainier;
//  - dye (colour and chromogenic black-and-white): each record has a fast emulsion of large dye clouds, which forms the first
//    density and saturates, and slower emulsions of small clouds for the rest (both binomial: a population's variance falls again
//    as it runs out of grains). The thin part of the negative is made of the coarse clouds; past the fast emulsion's saturation
//    the fine clouds carry the image: an over-exposed negative is finer, an under-exposed one coarser.
// Plus a fog floor: the fog grains of base + fog density. The model's constants are estimates (only the Vision3 sheets chart
// granularity against exposure, and those stocks use their chart, see below): coarse clouds 10x the fine ones' density each
// (about 3x their size), the fast emulsion saturating at 0.8x the grey's density above D-min, the fine ones over the rest of the
// curve; fog floor about 0.35-0.4x the grey's grain at D-min.
// Scale: at the stock's grey both models give the same density grain (the Exposure model's grain there is its stops times the
// curve's slope), so the Strength / Gauge / Style / stock amounts keep their meaning; the noise fields and the tone, colour,
// streak and Bleach Bypass controls are the Exposure model's. Mean: the curves are large-area densities (-log10 of the mean
// transmission), so the grain keeps the mean transmission (grainDensityShift). Black-and-white stocks: one grain for the three
// channels. Same equations in film_kernels.cl.
static const float kGrainFogSilver = 0.08f;     // silver: fog floor, density units
static const float kGrainCloudRatio = 10.0f;    // dye: density of a coarse cloud / a fine one
static const float kGrainFastSat = 0.8f;        // dye: the fast emulsion's density at saturation / the grey's density above D-min
static const float kGrainFogDye = 0.02f;        // dye: fog floor (in coarse-cloud units)
// chromogenic: colour stocks and Ilford XP2 Super (dye image); the other black-and-white stocks are silver
inline bool grainChromogenic(const Stock& s) { return !s.mono || std::strstr(s.name, "XP2") != nullptr; }
// relative density variance at density I above D-min (F: fast emulsion's saturation density, Fm: the fine emulsions')
template <class T>
FILM_INLINE T grainDensityVar(T I, bool dye, float F, float Fm) {
    if (!dye) return I + T(kGrainFogSilver);
    const T e = vexp(I * T(-1.0f / F)), Ic = T(F) * (T(1.0f) - e);
    const T If = vmax(I - Ic, T(0.0f));
    return T(kGrainCloudRatio) * (Ic * e + T(kGrainFogDye)) + If * vmax(T(1.0f) - If * T(1.0f / Fm), T(0.0f));
}
// Stocks whose datasheet charts the granularity (the Kodak Vision3 films and the Cinestill ones made from them: FilmProfiles.h
// kMeasuredGrain) use the chart instead of this model: the standard deviation of each layer's density through a 48 um
// aperture, by its density above D-min. The noise fields have unit variance per pixel, so they are first brought to unit variance
// in that aperture (grainAperture). With the grain controls at their defaults and Gauge 35mm the negative then has the film's own
// granularity in every layer and at every exposure; the controls scale it from there (Gauge relative to 35mm), and the stock's
// own amount (Stock::grainMul) is not used. Streaks keep their density (stops times the curve's slope at the grey).
static const int kGrainChartGauge = 2;         // the gauge the chart's granularity belongs to: Super 35
static const float kGrainToneHi = 0.8f;        // Highlights at its default (ParamRead.h gHi): no reduction on a charted stock
// variance left in a 48 um aperture (3840 pixels across the Super 35 frame, default Size / Softness / Style): coarse and fine luma
// field, colour field (measured on the fields themselves, tests/test_engine.cpp checks the result)
static const float kGrainAp48[3] = {0.410f, 0.0814f, 0.240f};
inline const MeasuredGrain* measuredGrain(const PhysNeg& n) {
    for (int i = 0; n.meas && i < kNumMeasuredGrain; ++i) if (!std::strcmp(kMeasuredGrain[i].source, n.meas->source)) return &kMeasuredGrain[i];
    return nullptr;
}
// sigma D at density I above D-min (straight lines between the samples; steps by the root of the density)
inline float grainChartAt(const float* t, float I) {
    const float f = physicalTableIndex(std::sqrt(I * (1.0f / kGrainTabD)) * (float)(kGrainTabN - 1), (float)(kGrainTabN - 1));
    int i = (int)f; if (i > kGrainTabN - 2) i = kGrainTabN - 2;
    return t[i] + (t[i + 1] - t[i]) * (f - (float)i);
}
FILM_INLINE F4 grainChartAt(const float* t, F4 I) {
    const F4 p = vclamp(vsqrt(I * F4(1.0f / kGrainTabD)) * F4((float)(kGrainTabN - 1)), F4(0.0f), F4((float)(kGrainTabN - 1)));
    const F4 q = vmin(p, F4((float)(kGrainTabN - 2)));
    int32_t i[4]; F4 f; index4(q, i, f); f = f + (p - q);                           // the last sample: f = 1 in the last interval
    const float a[4] = {t[i[0]], t[i[1]], t[i[2]], t[i[3]]}, b[4] = {t[i[0] + 1], t[i[1] + 1], t[i[2] + 1], t[i[3] + 1]};
    const F4 c0 = loadN(a, 4), c1 = loadN(b, 4);
    return c0 + (c1 - c0) * f;
}
struct DensityGrain {
    float dMin[3], slope[3], F[3], Fm[3], vGrey[3], greyD1;
    float baseAmp, sh, mid, hi, silv, sfine, sat, norm, gb, gd, rough, chan[3], sa;
    float ap0, ap1;                              // variance in the 48 um aperture: ap0 + ap1 w0 (not charted: 1)
    const MeasuredGrain* chart;                  // nullptr: the model above
    int toneStyle;
    bool mono, dye, streak;
};
inline DensityGrain makeDensityGrain(const Params& P, const PhysNeg& n, const Stock& s, float stockGrainMul) {
    DensityGrain g;
    g.dye = grainChromogenic(s);
    for (int c = 0; c < 3; ++c) {
        const float iGrey = std::max(n.greyD[c] - n.dMin[c], 0.05f);
        g.dMin[c] = n.dMin[c];
        g.slope[c] = n.sslope[c];
        g.F[c] = kGrainFastSat * iGrey;
        g.Fm[c] = std::max(n.dMax[c] - n.dMin[c] - g.F[c], 0.3f);
        g.vGrey[c] = grainDensityVar(iGrey, g.dye, g.F[c], g.Fm[c]);
        g.chan[c] = P.chan[c];
    }
    g.greyD1 = n.greyD[1];
    const Gauge& gg = kGauge[clampi(P.grainGauge, 0, kNumGauges - 1)];
    g.baseAmp = gg.grainAmp * grainIsoAmp(P) * P.grainStrength * stockGrainMul;
    g.sh = P.gSh; g.mid = P.gMid; g.hi = P.gHi;
    g.ap0 = 1.0f; g.ap1 = 0.0f;
    g.chart = measuredGrain(n);
    if (g.chart) {
        g.baseAmp = gg.grainAmp / kGauge[kGrainChartGauge].grainAmp * grainIsoAmp(P) * P.grainStrength;
        g.hi = P.gHi / kGrainToneHi;
        g.ap0 = 0.5f * (kGrainAp48[0] + kGrainAp48[2]); g.ap1 = 0.5f * (kGrainAp48[1] - kGrainAp48[0]);   // default Saturation: half luma, half colour
    }
    g.silv = grainSilverGain(P); g.sfine = grainSilverFine(P);
    g.sat = effectiveGrainSat(P);
    g.norm = 1.0f / std::sqrt((1.0f - g.sat) * (1.0f - g.sat) + g.sat * g.sat);
    g.gb = P.granuleBright; g.gd = P.granuleDark; g.rough = P.grainRough; g.toneStyle = P.grainToneStyle;
    g.sa = P.grainStreaks * 0.25f; g.streak = P.grainStreaks > 0.0f;
    g.mono = n.mono;
    return g;
}
// Density to add so that the mean transmission stays when the grain k * st is added (st: noise in stops with spread sp above
// and sm below zero; k: density per stop, negative for a reversal stock)
// rising: k's sign, which is the stock's (its slope), the same for every pixel.
template <class F>
FILM_INLINE F grainDensityShift(F k, bool rising, F sp, F sm) {
    const F a = vabs(k) * F(kPhysLog2of10);
    return grainMeanShiftLinear(a * (rising ? sm : sp), a * (rising ? sp : sm)) * F(-1.0f / kPhysLog2of10);
}
// d: negative density (in and out); the noise samples of this pixel (one float, or F4: four pixels)
template <class F>
FILM_INLINE void grainDensity(const DensityGrain& g, F* d, F nL, F nF, F nR, F nG, F nB, F sL, F sC) {
    const F one(1.0f), zero(0.0f);
    // tone proxy: the exposure (stops from the grey) the green record's density stands for
    const F lx = (d[1] - F(g.greyD1)) * F(1.0f / g.slope[1]);
    const F v = one / (one + vexp(F(0.2f) - F(0.6f) * lx));
    const F zg = toneGain3(v, g.sh, g.mid, g.hi, g.toneStyle);
    // coarse / fine luma texture from the green record's density above D-min (grainFineShare, measured here)
    const F w0 = vtanh(F(0.5756463f) * (vmax(d[1] - F(g.dMin[1]), zero) + F(0.03f)));
    F amp = F(g.baseAmp) * zg * (one + F(g.silv) * w0);
    if (g.chart) amp = amp / vsqrt(F(g.ap0) + F(g.ap1) * w0);
    const F w = grainRoughShare(w0 + F(g.sfine) * (one - w0), g.rough);
    const F nl = vsqrt(one - w) * nL + vsqrt(w) * nF;
    F o[3];
    // black-and-white: the green record's grain for all three (worked out once and copied: every input is the same)
    const int k0 = g.mono ? 1 : 0, k1 = g.mono ? 2 : 3;
    for (int k = k0; k < k1; ++k) {
        const F nc = k == 0 ? nR : (k == 1 ? nG : nB);
        F n = (nl * F(1.0f - g.sat) + nc * F(g.sat)) * F(g.norm);
        n = n * vselect(vgt(n, zero), F(1.0f + g.gb), F(1.0f + g.gd));
        const F I = vmax(d[k] - F(g.dMin[k]), zero);
        // charted: the noise is in density already (kd: only the stock's sign), the streaks in stops x the slope
        const F sg = g.chart ? amp * F(g.chan[k]) * grainChartAt(g.chart->sigma[k], I) : amp * F(g.chan[k]);
        const float sa = g.chart ? g.sa * std::fabs(g.slope[k]) : g.sa;
        F st = sg * n, sp = vabs(sg * F(1.0f + g.gb)), sm = vabs(sg * F(1.0f + g.gd));
        if (g.streak) {
            st = st + F(sa) * sL + F(sa * 0.5f * (k == 0 ? 1.0f : (k == 2 ? -1.0f : 0.0f))) * sC;
            const float ss = sa * (k == 1 ? 1.0f : 1.118034f);
            sp = vsqrt(sp * sp + F(ss * ss)); sm = vsqrt(sm * sm + F(ss * ss));
        }
        const F kd = g.chart ? F(g.slope[k] > 0.0f ? 1.0f : -1.0f) : F(g.slope[k]) * vsqrt(grainDensityVar(I, g.dye, g.F[k], g.Fm[k]) * F(1.0f / g.vGrey[k]));   // density per stop
        o[k] = vclamp(d[k] + kd * st + grainDensityShift(kd, g.slope[k] > 0.0f, sp, sm), zero, F(4.5f));
    }
    if (g.mono) { d[0] = d[1] = d[2] = o[1]; return; }
    d[0] = o[0]; d[1] = o[1]; d[2] = o[2];
}

// ------------------------------------------------------------------ display
// y: Rec.709 display code values (gamma 2.4) -> the chosen Output
inline void writeDisplay(const Params& P, const M3& toDisp, const float y[3], float* d) {
    if (P.display == DISP_REC709) {
        d[0] = y[0]; d[1] = y[1]; d[2] = y[2];
    } else {
        float lin[3] = {g24_dec(y[0]), g24_dec(y[1]), g24_dec(y[2])};
        if (P.display == DISP_REC2020_PQ && P.hdrUnroll > 0.0f)
            for (int k = 0; k < 3; ++k) lin[k] *= 1.0f + P.hdrUnroll * 4.0f * lin[k] * lin[k] * lin[k] * lin[k];
        float o[3];
        apply(toDisp, lin, o);
        for (int k = 0; k < 3; ++k) {
            float v = o[k] > 0.0f ? o[k] : 0.0f;
            if (P.display == DISP_SRGB) d[k] = srgb_enc(v);
            else if (P.display == DISP_P3D65) d[k] = std::pow(v, 1.0f / 2.6f);
            else d[k] = pq_enc(v * 203.0f);
        }
    }
}

// the same for four pixels
FILM_INLINE void writeDisplay(const Params& P, const M3f& toDisp, F4* y) {
    if (P.display == DISP_REC709) return;
    F4 lin[3] = {g24_dec(y[0]), g24_dec(y[1]), g24_dec(y[2])}, o[3];
    if (P.display == DISP_REC2020_PQ && P.hdrUnroll > 0.0f)
        for (int k = 0; k < 3; ++k) { const F4 l2 = lin[k] * lin[k]; lin[k] = lin[k] * (F4(1.0f) + F4(P.hdrUnroll * 4.0f) * l2 * l2); }
    apply(toDisp, lin, o);
    for (int k = 0; k < 3; ++k) {
        if (P.display == DISP_SRGB) y[k] = srgb_enc(o[k]);
        else if (P.display == DISP_P3D65) y[k] = powPos(o[k], 1.0f / 2.6f);
        else { float t[4]; store4(t, vmax(o[k], F4(0.0f))); for (int j = 0; j < 4; ++j) t[j] = pq_enc(t[j] * 203.0f); y[k] = load4(t); }   // (PQ's exponents need libm's pow)
    }
}

// Output of the print stage by kind (PhysicalFilm.h PhysOutKind): display code values go through writeDisplay(); scene-linear
// light only takes the Output's primaries (no transfer function, no HDR unroll); Cineon code values are written as they are.
inline void writeOutput(const Params& P, const M3& toDisp, int kind, const float y[3], float* d) {
    if (kind == PHYS_OUT_CINEON) { d[0] = y[0]; d[1] = y[1]; d[2] = y[2]; return; }
    if (kind == PHYS_OUT_LINEAR) {
        float o[3]; apply(toDisp, y, o);
        d[0] = o[0]; d[1] = o[1]; d[2] = o[2];
        return;
    }
    writeDisplay(P, toDisp, y, d);
}
FILM_INLINE void writeOutput(const Params& P, const M3f& toDisp, int kind, F4* y) {
    if (kind == PHYS_OUT_CINEON) return;
    if (kind == PHYS_OUT_LINEAR) { const F4 v[3] = {y[0], y[1], y[2]}; apply(toDisp, v, y); return; }
    writeDisplay(P, toDisp, y);
}
// q (1 .. 4) pixels of the output frame
FILM_INLINE void storePixels(float* d, const F4* c, F4 alpha, int q) {
    if (q == 4) { storeRGBA(d, c[0], c[1], c[2], alpha); return; }
    float t[16]; storeRGBA(t, c[0], c[1], c[2], alpha); std::memcpy(d, t, sizeof(float) * 4 * (size_t)q);
}

// adds the glow (one blurred plane, or the mix of n) times t per channel (aura, bloom)
inline void addGlow(const ReducedPlane* l, int n, const float* mix, const float t[3], Plane& R, Plane& G, Plane& B, int W, int H) {
    parallelFor((size_t)H, [&](size_t y0, size_t y1) {
        std::vector<float> buf((size_t)W), tmp((size_t)W), sum((size_t)W);
        for (size_t y = y0; y < y1; ++y) {
            const float* a = l[0].row((int)y, buf.data(), tmp.data());
            if (mix) {
                for (int x = 0; x < W; ++x) sum[(size_t)x] = a[x] * mix[0];
                for (int j = 1; j < n; ++j) { const float* b = l[j].row((int)y, buf.data(), tmp.data()); for (int x = 0; x < W; ++x) sum[(size_t)x] += b[x] * mix[j]; }
                a = sum.data();
            }
            float* px[3] = {&R[y * (size_t)W], &G[y * (size_t)W], &B[y * (size_t)W]};
            for (int c = 0; c < 3; ++c) { float* p = px[c]; const float q = t[c]; for (int x = 0; x < W; ++x) p[x] += a[x] * q; }
        }
    }, 8);
}

// Box radius (whole part + fraction) of the Fine Detail blur along an axis of len pixels, in a frame W wide. sigma = 0.8 px at 1920
// and Fine Size 1, which rounds to a whole radius of 0: with whole radii the control did nothing on HD. The fraction is the one that
// gives the 3 box passes exactly the variance sigma^2.
inline void fineDetailRadius(float fineSize, int W, int len, int& r, float& f) {
    const float s = 0.8f * fineSize * (float)W / 1920.0f, s2 = s * s;
    r = (int)std::floor((std::sqrt(4.0f * s2 + 1.0f) - 1.0f) * 0.5f);
    const float r1 = (float)(r + 1), w = (float)(2 * r + 1);
    f = clampf((s2 * w - (float)r * r1 * w) / (6.0f * r1 * r1 - 2.0f * s2), 0.0f, 1.0f);   // box variance r (r + 1) / 3 per pass
    if (r > len - 1) { r = len - 1; f = 0.0f; }
}

// ------------------------------------------------------------------ camcorder stage (after decode + Camera)
// one block of the compression: the N x N pixels (N = 8 luma, 16 colour) at bx, by -> 8 x 8 DCT -> quantiser -> back, in place
inline void camcBlock(float* a, int w, int h, int bx, int by, int N, const float* basis, const float* q, float qs, float act) {
    float t[128], F[64];
    for (int y = 0; y < N; ++y) {
        const float* r = a + (size_t)std::min(by + y, h - 1) * w;
        for (int u = 0; u < 8; ++u) { float s = 0.0f; for (int x = 0; x < N; ++x) s += r[std::min(bx + x, w - 1)] * basis[u * N + x]; t[y * 8 + u] = s; }
    }
    const float g = 64.0f / (float)(N * N);                    // the 16-point sums hold 4 x the light of the halved picture
    float ac = 0.0f;
    for (int v = 0; v < 8; ++v) for (int u = 0; u < 8; ++u) {
        float s = 0.0f; for (int y = 0; y < N; ++y) s += t[y * 8 + u] * basis[v * N + y];
        F[v * 8 + u] = s * g; if (u + v > 0) ac += std::fabs(F[v * 8 + u]);
    }
    const float k = qs * (1.0f + act * ac / (ac + 1.5f));      // a fixed bit rate: busy blocks get the coarser steps
    for (int i = 0; i < 64; ++i) { const float st = q[i] * k; F[i] = camcQuant(F[i] / st) * st; }
    for (int y = 0; y < N; ++y) for (int u = 0; u < 8; ++u) { float s = 0.0f; for (int v = 0; v < 8; ++v) s += F[v * 8 + u] * basis[v * N + y]; t[y * 8 + u] = s; }
    for (int y = 0; y < N && by + y < h; ++y) for (int x = 0; x < N && bx + x < w; ++x) {
        float s = 0.0f; for (int u = 0; u < 8; ++u) s += t[y * 8 + u] * basis[u * N + x];
        a[(size_t)(by + y) * w + bx + x] = s;
    }
}
inline void renderCamcorder(const Params& P, const Plane& inR, const Plane& inG, const Plane& inB, const Plane& A, float* dst, int W, int H) {
    const CamcCfg cc = makeCamc(P, W, H);
    const int w = cc.w, h = cc.h;
    const size_t n = (size_t)w * h;
    const uint32_t base = P.instanceSeed;
    const uint32_t fseed = hash32((uint32_t)(int64_t)std::floor(P.time) ^ base);
    Plane R(n), G(n), B(n), T(n);
    // the raster's line 0 is the top of the picture (P.bottomUp: the last row in memory)
    // sensor: each raster pixel is the mean light of its area (weights are whole numbers of 1 / w and 1 / h pixels)
    parallelFor((size_t)h, [&](size_t y0_, size_t y1_) {
    for (int y = (int)y0_; y < (int)y1_; ++y) {
        const int64_t ya = (int64_t)y * H, yb = ya + H;
        for (int x = 0; x < w; ++x) {
            const int64_t xa = (int64_t)x * W, xb = xa + W;
            float s[3] = {0.0f, 0.0f, 0.0f};
            for (int64_t j = ya / h; j * h < yb; ++j) {
                const float wy = (float)(std::min((j + 1) * h, yb) - std::max(j * h, ya)) / (float)H;
                float l[3] = {0.0f, 0.0f, 0.0f};
                for (int64_t i = xa / w; i * w < xb; ++i) {
                    const float wx = (float)(std::min((i + 1) * w, xb) - std::max(i * w, xa)) / (float)W;
                    const size_t q = (size_t)(P.bottomUp ? H - 1 - j : j) * W + (size_t)i;
                    l[0] += inR[q] * wx; l[1] += inG[q] * wx; l[2] += inB[q] * wx;
                }
                for (int c = 0; c < 3; ++c) s[c] += l[c] * wy;
            }
            const size_t o = (size_t)y * w + x;
            R[o] = s[0]; G[o] = s[1]; B[o] = s[2];
        }
    }
    }, 4);
    std::vector<float> sm((size_t)w, 0.0f);
    if (cc.smear > 0.0f)
        parallelFor((size_t)w, [&](size_t x0, size_t x1) {
        for (size_t x = x0; x < x1; ++x) {
            float c = 0.0f, e = 0.0f;
            for (int y = 0; y < h; ++y) {
                const size_t i = (size_t)y * w + x;
                const float L = 0.2126f * R[i] + 0.7152f * G[i] + 0.0722f * B[i];
                c += clampf((L - 0.85f) / 0.15f, 0.0f, 1.0f); e += clampf(L - 2.0f, 0.0f, 30.0f);
            }
            sm[x] = camcSmear(c / (float)h, e / (float)h, cc.smear);
        }
        }, 64);
    // video curve and Y'CbCr, in place: R = Y', G = Cb, B = Cr
    parallelFor(n, [&](size_t i0_, size_t i1_) {
    for (size_t i = i0_; i < i1_; ++i) {
        const float s = sm[i % (size_t)w];
        const float c[3] = {R[i] + s, G[i] + 0.86f * s, B[i] + s};
        float o[3];
        camcVideo(c, cc, o);
        R[i] = o[0]; G[i] = o[1]; B[i] = o[2];
    }
    });
    // sensor noise: a new pattern every frame, strongest in the dark; fine in luma, blotchy in colour
    if (cc.na > 0.0f || cc.cna > 0.0f) {
        Plane nY(n), nCb(n), nCr(n);
        makeNoise(nY, T, w, h, base ^ 0x7101u, fseed ^ 0x71u, 1.0f, cc.noiseX, cc.noiseY);
        makeNoise(nCb, T, w, h, base ^ 0x7202u, fseed ^ 0x72u, 1.0f, cc.streakX, 0.8f);
        makeNoise(nCr, T, w, h, base ^ 0x7303u, fseed ^ 0x73u, 1.0f, cc.streakX, 0.8f);
        parallelFor(n, [&](size_t i0_, size_t i1_) {
        for (size_t i = i0_; i < i1_; ++i) {
            const float g = 1.0f - 0.65f * clampf(R[i], 0.0f, 1.0f);
            R[i] += nY[i] * cc.na * g; G[i] += nCb[i] * cc.cna * g; B[i] += nCr[i] * cc.cna * g;
        }
        });
    }
    // bandwidth of the format, then the camera's edge enhancement
    auto blurR = [&](const float* src, float* out, float sx, float sy) {
        int rx, ry; float fx, fy; camcRadii(sx, sy, w, h, rx, fx, ry, fy);
        boxPasses(src, out, T.data(), w, h, rx, fx, ry, fy);
    };
    blurR(R.data(), R.data(), cc.softX, cc.softY);
    if (cc.detail > 0.0f) {
        Plane Bd(n);
        blurR(R.data(), Bd.data(), cc.detX, cc.detY);
        parallelFor(n, [&](size_t i0_, size_t i1_) { for (size_t i = i0_; i < i1_; ++i) R[i] = camcDetail(R[i], Bd[i], cc.detail, cc.core, cc.lim); });
    }
    blurR(G.data(), G.data(), cc.cx, cc.cy);
    blurR(B.data(), B.data(), cc.cx, cc.cy);
    if (cc.line) {                                             // tape
        const std::vector<float> L = camcLines(P, cc);
        Plane nT(n), Y2(n), Cb2(n), Cr2(n);
        makeNoise(nT, T, w, h, base ^ 0x7404u, fseed ^ 0x74u, 1.0f, 3.0f * cc.s, 0.0f);
        parallelFor((size_t)h, [&](size_t y0_, size_t y1_) {
        for (int y = (int)y0_; y < (int)y1_; ++y) {
            const float* l = &L[(size_t)y * CAMC_LINE_N];
            const float* a = &R[(size_t)y * w];
            const size_t yc = (size_t)std::max(y - cc.drop, 0) * w;
            const float* cb = &G[yc]; const float* cr = &B[yc];
            auto at = [w](const float* p, float x) {
                x = clampf(x, 0.0f, (float)(w - 1));
                const int i = (int)x, k = i + 1 < w ? i + 1 : w - 1; const float f = x - (float)i;
                return p[i] + (p[k] - p[i]) * f; };
            for (int x = 0; x < w; ++x) {
                const size_t i = (size_t)y * w + x;
                const float xs = (float)x - l[0];
                float v = at(a, xs);
                v += cc.ring * (v - at(a, xs - 3.0f));         // overshoot that trails the edge (tape equaliser)
                v += cc.tna * nT[i] + l[4] * gaussHash(fseed ^ 0x75u, (uint32_t)i);
                if ((float)x >= l[1] && (float)x < l[2]) { const float t = 1.0f - ((float)x - l[1]) / (l[2] - l[1]); v += (l[3] - v) * t; }
                Y2[i] = v; Cb2[i] = at(cb, xs - cc.delay); Cr2[i] = at(cr, xs - cc.delay);
            }
        }
        }, 8);
        R.swap(Y2); G.swap(Cb2); B.swap(Cr2);
    }
    const float* tb = camcTables().data();
    if (cc.qs > 0.0f) {                                        // block compression: 8 x 8 luma, 4:2:0 colour
        parallelFor((size_t)((h + 7) / 8), [&](size_t b0, size_t b1) {
            for (size_t b = b0; b < b1; ++b) for (int x = 0; x < w; x += 8) camcBlock(R.data(), w, h, x, (int)b * 8, 8, tb, tb + CAMC_TQY, cc.qs, cc.act);
        }, 1);
        parallelFor((size_t)((h + 15) / 16), [&](size_t b0, size_t b1) {
            for (size_t b = b0; b < b1; ++b) for (int x = 0; x < w; x += 16) {
                camcBlock(G.data(), w, h, x, (int)b * 16, 16, tb + CAMC_T16, tb + CAMC_TQC, cc.qsC, cc.act);
                camcBlock(B.data(), w, h, x, (int)b * 16, 16, tb + CAMC_T16, tb + CAMC_TQC, cc.qsC, cc.act);
            }
        }, 1);
    }
    const std::vector<float> M = camcBlocks(P, cc);
    if (!M.empty()) {                                          // damaged blocks
        Plane Y2(n), Cb2(n), Cr2(n);
        const int bw = (w + 15) / 16;
        parallelFor((size_t)h, [&](size_t y0_, size_t y1_) {
        for (int y = (int)y0_; y < (int)y1_; ++y) for (int x = 0; x < w; ++x) {
            const float* m = &M[(size_t)((y / 16) * bw + x / 16) * CAMC_BLOCK_N];
            const size_t i = (size_t)y * w + x;
            const size_t q = (size_t)clampi(y + (int)m[1], 0, h - 1) * w + (size_t)clampi(x + (int)m[0], 0, w - 1);
            Y2[i] = R[q] + m[2] + m[7] * tb[(int)m[5] * 8 + (x & 7)] * tb[(int)m[6] * 8 + (y & 7)];
            Cb2[i] = G[q] + m[3]; Cr2[i] = B[q] + m[4];
        }
        }, 8);
        R.swap(Y2); G.swap(Cb2); B.swap(Cr2);
    }
    // the player: every second line is (partly) the line above it (one field shown twice), then scaled up to the frame
    const M3& toDisp = mats().workToDisp[clampi(P.display, 0, DISP_COUNT - 1)];
    std::vector<float> wx((size_t)W * 4); std::vector<int> ix((size_t)W);
    for (int x = 0; x < W; ++x) { const float sx = ((float)x + 0.5f) * (float)w / (float)W - 0.5f, f = std::floor(sx); ix[(size_t)x] = (int)f; camcCubic(sx - f, &wx[(size_t)x * 4]); }
    parallelFor((size_t)H, [&](size_t y0_, size_t y1_) {
    std::vector<float> row((size_t)(w + 3) * 3);
    for (int y = (int)y0_; y < (int)y1_; ++y) {
        const float sy = ((float)(P.bottomUp ? H - 1 - y : y) + 0.5f) * (float)h / (float)H - 0.5f, f = std::floor(sy);
        float wy[4]; camcCubic(sy - f, wy);
        const Plane* pl[3] = {&R, &G, &B};
        for (int c = 0; c < 3; ++c) {
            float* o = &row[(size_t)c * (w + 3)];
            for (int x = 0; x < w + 3; ++x) o[x] = 0.0f;
            for (int k = 0; k < 4; ++k) {
                const int r = clampi((int)f - 1 + k, 0, h - 1);
                const float s1 = (r & 1) ? cc.scan : 0.0f, w0 = wy[k] * (1.0f - s1), w1 = wy[k] * s1;
                const float* a = pl[c]->data() + (size_t)r * w; const float* b = r > 0 ? a - w : a;
                for (int x = 0; x < w; ++x) o[x + 1] += a[x] * w0 + b[x] * w1;
            }
            o[0] = o[1]; o[w + 1] = o[w]; o[w + 2] = o[w];
        }
        for (int x = 0; x < W; ++x) {
            const float* q = &wx[(size_t)x * 4]; const int i = ix[(size_t)x];
            float v[3];
            for (int c = 0; c < 3; ++c) {
                const float* o = &row[(size_t)c * (w + 3)];
                v[c] = 0.0f;
                for (int k = 0; k < 4; ++k) v[c] += o[clampi(i + k, 0, w + 2)] * q[k];
            }
            const float r = v[0] + 1.5748f * v[2], b = v[0] + 1.8556f * v[1], g = (v[0] - 0.2126f * r - 0.0722f * b) / 0.7152f;
            const float yv[3] = {clampf(r, 0.0f, 1.0f), clampf(g, 0.0f, 1.0f), clampf(b, 0.0f, 1.0f)};
            float* d = dst + ((size_t)y * W + x) * 4;
            writeDisplay(P, toDisp, yv, d);
            d[3] = A[(size_t)y * W + x];
        }
    }
    }, 8);
}

// ------------------------------------------------------------------ main entry
// src / dst: interleaved RGBA float, W*H pixels
inline void renderFrame(const Params& P, const float* src, float* dst, int W, int H) {
    const size_t N = (size_t)W * H;
    if (N == 0) return;
    const float scale = (float)W / 1920.0f;
    const ColorMats& CM = mats();

    Plane R(N), G(N), B(N), A(N), T(N);
    float* ch[3] = {R.data(), G.data(), B.data()};

    // ---------------------------------------------------------- decode
    {
    const M3f toWork(CM.toWork[P.srcSpace]);
    parallelFor(N, [&](size_t i0_, size_t i1_) {
        forFours(i0_, i1_, [&](size_t i, int q) {
            float t[16] = {0.0f}; const float* s = src + 4 * i;
            if (q < 4) { std::memcpy(t, s, sizeof(float) * 4 * (size_t)q); s = t; }
            F4 v[3], a, o[3];
            loadRGBA(s, v[0], v[1], v[2], a);
            const F4 z(0.0f), ones(-1.0f);
            if (P.mode == MODE_HG_ONLY || P.mode == MODE_PRINT_ONLY) {
                for (int c = 0; c < 3; ++c) o[c] = vselect(vgt(vabs(v[c]), ones), P.mode == MODE_HG_ONLY ? srcDecode(P.srcSpace, v[c]) : di2lin(v[c]), z);
            } else {
                const M4 num = vgt(vabs(v[0]) + vabs(v[1]) + vabs(v[2]), ones);       // false: one of them is NaN
                for (int c = 0; c < 3; ++c) v[c] = srcDecode(P.srcSpace, v[c]);
                apply(toWork, v, o);
                for (int c = 0; c < 3; ++c) o[c] = vselect(num, o[c], z);
            }
            for (int c = 0; c < 3; ++c) storeN(ch[c] + i, finiteIn(o[c]), q);
            storeN(&A[i], a, q);
        });
    });
    }

    const int64_t frameI = (int64_t)std::floor(P.time);

    // the stock scales how grainy / halated the image is (not in Halation & Grain Only, which has no stock)
    const Stock& stockRef = kStocks[clampi(P.negStock, 0, kNumStocks - 1)];
    const float stockGrainMul = P.mode == MODE_HG_ONLY ? 1.0f : stockRef.grainMul;
    const float stockHalMul = P.mode == MODE_HG_ONLY ? 1.0f : stockRef.halMul;

    if (P.mode != MODE_PRINT_ONLY) {
        // ------------------------------------------------------ camera + film breath (exposure-type gains)
        float stopsR = 0, stopsG = 0, stopsB = 0;
        if (P.mode != MODE_HG_ONLY) {
            stopsR = P.camExposure + P.camTemp * 0.00035f;
            stopsB = P.camExposure - P.camTemp * 0.00035f;
            stopsG = P.camExposure - P.camTint * 0.004f;
        }
        { float bs[3]; breathStops(P, bs); stopsR += bs[0]; stopsG += bs[1]; stopsB += bs[2]; }
        if (stopsR != 0 || stopsG != 0 || stopsB != 0) {
            float gr = std::exp2(stopsR), gg = std::exp2(stopsG), gb = std::exp2(stopsB);
            parallelFor(N, [&](size_t i0_, size_t i1_) { for (size_t i = i0_; i < i1_; ++i) { R[i] *= gr; G[i] *= gg; B[i] *= gb; } });
        }
        // Camcorder: no film stages at all, only the video camera
        if (P.mode == MODE_CAMCORDER) { renderCamcorder(P, R, G, B, A, dst, W, H); return; }

        // ------------------------------------------------------ gate weave (bilinear resample)
        if (P.weaveStyle > 0 && P.weaveStrength > 0.0f) {
            static const float wamp[5] = {0.0f, 0.9f, 1.8f, 3.5f, 0.35f};
            float A0 = wamp[P.weaveStyle] * P.weaveStrength * scale;
            float ox = A0 * (0.7f * vnoise(P.time * 0.9, 3.1) + 0.3f * vnoise(P.time * 2.3, 5.7));
            float oy = 0.6f * A0 * (0.7f * vnoise(P.time * 0.9, 7.7) + 0.3f * vnoise(P.time * 2.3, 9.3));
            float rot = 0.02f * 0.0174533f * P.weaveStrength * weaveRotMul(P.weaveStyle) * vnoise(P.time * 0.7, 13.0);
            float zoom = 1.0f + std::max(2.6f * A0 / (float)W, 2.6f * 0.6f * A0 / (float)H) + std::fabs(rot);
            const float cx = W * 0.5f, cy = H * 0.5f, cr = std::cos(rot), sr = std::sin(rot);
            Plane D0(N), D1(N), D2(N);
            float* dd[3] = {D0.data(), D1.data(), D2.data()};
            parallelFor((size_t)H, [&](size_t y0_, size_t y1_) {
            for (int y = (int)y0_; y < (int)y1_; ++y)
                for (int x = 0; x < W; ++x) {
                    float dx = (x + 0.5f - cx) / zoom, dy = (y + 0.5f - cy) / zoom;
                    float sx = cx + cr * dx - sr * dy + ox - 0.5f, sy = cy + sr * dx + cr * dy + oy - 0.5f;
                    int x0 = (int)std::floor(sx), y0 = (int)std::floor(sy);
                    float fx = sx - x0, fy = sy - y0;
                    int xa = clampi(x0, 0, W - 1), xb = clampi(x0 + 1, 0, W - 1);
                    int ya = clampi(y0, 0, H - 1), yb = clampi(y0 + 1, 0, H - 1);
                    for (int c = 0; c < 3; ++c) {
                        const float* p = ch[c];
                        dd[c][(size_t)y * W + x] = lerpf(lerpf(p[(size_t)ya * W + xa], p[(size_t)ya * W + xb], fx),
                                                         lerpf(p[(size_t)yb * W + xa], p[(size_t)yb * W + xb], fx), fy);
                    }
                }
            }, 4);
            R.swap(D0); G.swap(D1); B.swap(D2);
            ch[0] = R.data(); ch[1] = G.data(); ch[2] = B.data();
        }

        // ------------------------------------------------------ acutance (log-luma unsharp, two scales)
        if (P.fineDetail != 0.0f || P.coarseDetail != 0.0f) {
            Plane Lg(N), Bf, Bc;
            parallelFor(N, [&](size_t i0_, size_t i1_) {
                forFours(i0_, i1_, [&](size_t i, int q) {
                    const F4 c3[3] = {loadN(&R[i], q), loadN(&G[i], q), loadN(&B[i], q)};
                    storeN(&Lg[i], vlog2(vmax(luma3(c3), F4(1e-5f))), q);
                });
            });
            if (P.fineDetail != 0.0f) {
                int rx, ry; float fx, fy;
                fineDetailRadius(P.fineSize, W, W, rx, fx); fineDetailRadius(P.fineSize, W, H, ry, fy);
                Bf.resize(N); boxPasses(Lg.data(), Bf.data(), T.data(), W, H, rx, fx, ry, fy);
            }
            if (P.coarseDetail != 0.0f) { Bc.resize(N); gaussBlurFast(Lg.data(), Bc.data(), T.data(), W, H, 8.0f * P.coarseSize * scale, 8.0f * P.coarseSize * scale); }
            const float limF = lerpf(0.12f, 4.0f, P.fineEdge), limC = lerpf(0.12f, 4.0f, P.coarseEdge);
            parallelFor(N, [&](size_t i0_, size_t i1_) {
                forFours(i0_, i1_, [&](size_t i, int q) {
                    const F4 lg = loadN(&Lg[i], q);
                    F4 delta(0.0f);
                    if (P.fineDetail != 0.0f) { const F4 d = (lg - loadN(&Bf[i], q)) * F4(P.fineDetail * 0.8f); delta = delta + F4(limF) * vtanh(d / F4(limF)); }
                    if (P.coarseDetail != 0.0f) { const F4 d = (lg - loadN(&Bc[i], q)) * F4(P.coarseDetail * 0.8f); delta = delta + F4(limC) * vtanh(d / F4(limC)); }
                    const F4 g = vexp2(delta);
                    storeN(&R[i], loadN(&R[i], q) * g, q); storeN(&G[i], loadN(&G[i], q) * g, q); storeN(&B[i], loadN(&B[i], q) * g, q);
                });
            });
        }

        // ------------------------------------------------------ halation + aura (additive glow in linear light)
        const float pushHal = 1.0f + 0.25f * P.pushPull;
        float halRadMul, halStrMul; halationMods(P, halRadMul, halStrMul);
        if (P.halEnable && (P.halStrength > 0.0f || P.auraStrength > 0.0f)) {
            const Gauge& gg = kGauge[clampi(P.halGauge, 0, kNumGauges - 1)];
            Plane H0(N);
            const float lo = 1.5f - 4.0f * (1.0f - P.halSharp);
            parallelFor(N, [&](size_t i0_, size_t i1_) {
                forFours(i0_, i1_, [&](size_t i, int q) {        // halSource()
                    const F4 l = F4(kHalSrcW[0]) * loadN(&R[i], q) + F4(kHalSrcW[1]) * loadN(&G[i], q) + F4(kHalSrcW[2]) * loadN(&B[i], q);
                    storeN(&H0[i], highlight4(l, lo, lo + 3.0f), q);
                });
            });
            const float sat = clampf(P.halSat, 0.0f, 2.0f);
            const float bal[3] = {P.halR, P.halG, P.halB};

            if (P.halStrength > 0.0f) {
                const float Rr = gg.halRadiusFrac * W * P.halRadius * halRadMul;
                const float k = kHalK * P.halStrength * gg.halStrength * pushHal * stockHalMul * halStrMul;
                ReducedPlane layer[kHalLayers];
                float w[kHalLayers][3];
                for (int j = 0; j < kHalLayers; ++j) {
                    gaussReduced(H0.data(), layer[j], T.data(), W, H, kHalLayerMult[j] * Rr, kHalLayerMult[j] * Rr);
                    for (int c = 0; c < 3; ++c) w[j][c] = k * lerpf(kHalLayerW[j][0], kHalLayerW[j][c], sat) * bal[c];
                }
                parallelFor((size_t)H, [&](size_t y0, size_t y1) {
                std::vector<float> buf((size_t)W), tmp((size_t)W);
                for (size_t y = y0; y < y1; ++y) {
                    const size_t o0 = y * (size_t)W;
                    float* px[3] = {&R[o0], &G[o0], &B[o0]};
                    const float* h0 = &H0[o0];
                    for (int j = 0; j < kHalLayers; ++j) {       // one layer after the other: each takes from / adds to the last
                        const float* l = layer[j].row((int)y, buf.data(), tmp.data());
                        forFours(0, (size_t)W, [&](size_t x, int n) {
                            // glow only where the blurred highlight is brighter than the highlight itself: around bright areas, not inside them
                            const F4 o = loadN(l + x, n) - loadN(h0 + x, n);
                            const M4 on = vgt(o, F4(0.0f));
                            for (int c = 0; c < 3; ++c) { const F4 v = loadN(px[c] + x, n); storeN(px[c] + x, vselect(on, halAdd4(v, o * F4(w[j][c]), w[j][c]), v), n); }
                        });
                    }
                }
                }, 8);
            }
            if (P.auraStrength > 0.0f) {
                const float Ra = 0.045f * W * P.auraSize;
                ReducedPlane layer;
                gaussReduced(H0.data(), layer, T.data(), W, H, Ra, Ra);   // the same source as the halation, taken before it
                const float at[3] = {1.0f, 0.10f + 0.5f * P.auraGreen, 0.03f};
                const float k = 0.10f * P.auraStrength * pushHal * stockHalMul;
                float t[3]; for (int c = 0; c < 3; ++c) t[c] = k * lerpf(1.0f, at[c], sat) * bal[c];
                addGlow(&layer, 1, nullptr, t, R, G, B, W, H);
            }
        }

        // ------------------------------------------------------ bloom (neutral optical glow, wider and softer than halation)
        if (P.bloomEnable && P.bloomStrength > 0.0f) {
            const BloomGauge& bg = kBloom[clampi(P.bloomGauge, 0, kNumGauges - 1)];
            Plane H0(N);
            parallelFor(N, [&](size_t i0_, size_t i1_) {
                forFours(i0_, i1_, [&](size_t i, int q) {
                    const F4 c3[3] = {loadN(&R[i], q), loadN(&G[i], q), loadN(&B[i], q)};
                    storeN(&H0[i], highlight4(luma3(c3), kBloomLo, kBloomHi), q);
                });
            });
            const float Rb = bg.radiusFrac * W * P.bloomRadius;
            ReducedPlane l[2];
            gaussReduced(H0.data(), l[0], T.data(), W, H, Rb, Rb);
            gaussReduced(H0.data(), l[1], T.data(), W, H, 2.2f * Rb, 2.2f * Rb);
            const float k = 0.06f * P.bloomStrength * bg.strength, t[3] = {k, k, k}, mix[2] = {0.6f, 0.4f};
            addGlow(l, 2, mix, t, R, G, B, W, H);
        }

        // ------------------------------------------------------ negative colour & tone (not in H&G Only)
        if (P.mode != MODE_HG_ONLY) {
            if (usesPhysicalFilm(P)) {
                // Physical density: the negative is exposed after grain and dust (below), which act on the exposure like
                // the Look-based engine's (grain in stops, dust on the image), so their tone weights, exposure preservation
                // and dust polarity stay right.
            } else {
            const Stock& st = stockRef;
            const float nz = 1.0f - P.neutralize;
            const float fog = st.fog * (1.0f - P.defog);
            const float gAmt = P.gamutComp, gS = gAmt > 0.0f ? gamutScale(gAmt) : 0.0f;
            parallelFor(N, [&](size_t i0_, size_t i1_) {
                forFours(i0_, i1_, [&](size_t i, int q) {
                    F4 c[3] = {loadN(&R[i], q), loadN(&G[i], q), loadN(&B[i], q)};
                    if (gAmt > 0.0f) gamutCompress4(c, gAmt, gS);
                    const F4 tilt = vtanh(stopsOf(luma3(c)) * F4(1.0f / 3.0f));
                    for (int k = 0; k < 3; ++k) c[k] = fromStops(stopsOf(c[k]) * F4(st.slope[k]) + tilt * F4(st.cast[k] * nz)) + F4(fog * 0.18f);
                    const F4 avg = (c[0] + c[1] + c[2]) * F4(1.0f / 3.0f);
                    F4 v[3]; for (int k = 0; k < 3; ++k) v[k] = c[k] * F4(1.0f - st.crosstalk) + avg * F4(st.crosstalk);
                    physicalMat3(st.mix, v, c);
                    if (st.mono) {
                        c[0] = c[1] = c[2] = F4(st.monoW[0]) * c[0] + F4(st.monoW[1]) * c[1] + F4(st.monoW[2]) * c[2];
                    } else {
                        const F4 L = luma3(c);
                        for (int k = 0; k < 3; ++k) c[k] = L + (c[k] - L) * F4(st.sat);
                        if (st.satComp > 0.0f) {
                            const F4 f = satCompFactor(c[0], c[1], c[2], st.satComp);
                            for (int k = 0; k < 3; ++k) c[k] = L + (c[k] - L) * f;
                        }
                        chromaFloor(c);
                        if (st.bleach > 0.0f) {
                            const F4 Lb = fromStops(stopsOf(L) * F4(1.35f)), a(0.45f * st.bleach);
                            for (int k = 0; k < 3; ++k) c[k] = c[k] + (Lb - c[k]) * a;
                        }
                    }
                    storeN(&R[i], c[0], q); storeN(&G[i], c[1], q); storeN(&B[i], c[2], q);
                });
            });
            }
        }

        // ------------------------------------------------------ grain (+ streaks) and dust
        // Grain Model = Density (physical engine): the noise fields are made here and put on the negative's density after it
        // is developed (below); Exposure: applied here, on the exposure in stops
        Plane nL, nF, nR, nG, nB, sL, sC;
        bool densGrain = false;
        if (P.grainEnable && P.grainStrength > 0.0f) {
            const Gauge& gg = kGauge[clampi(P.grainGauge, 0, kNumGauges - 1)];
            const float sig = 0.5f * gg.grainSize * grainIsoSize(P) * scale;                    // blur sigma at the default Softness
            const uint32_t base = P.grainAutoTime ? P.instanceSeed : (uint32_t)(P.grainTimeOffset * 7919.0f);
            const uint32_t fseed = hash32((uint32_t)(frameI + (P.grainAutoTime ? 0 : (int64_t)P.grainTimeOffset)) ^ base);
            const float desq = std::max(P.grainDesq, 1.0f);
            const float sat = effectiveGrainSat(P);
            const float gm = grainSizeMul(P) * grainSoftMul(P);
            const float rrx = grainRadiusReal(sig, gm), rry = grainRadiusReal(sig * desq, gm), shp = grainShape(P);
            nL.resize(N); nF.resize(N);
            // luma grain: a coarse and a fine field (texture follows the negative density, see grainFineShare)
            makeNoiseRad(nL, T, W, H, base ^ 0x1111u, fseed ^ 0xA1u, 1.0f, grainRadiusReal(sig * kGrainCoarse, gm), grainRadiusReal(sig * desq * kGrainCoarse, gm), shp);
            makeNoiseRad(nF, T, W, H, base ^ 0x7777u, fseed ^ 0xA7u, 1.0f, grainRadiusReal(sig * kGrainFine, gm), grainRadiusReal(sig * desq * kGrainFine, gm), shp);
            if (sat > 0.001f) {
                nR.resize(N); nG.resize(N); nB.resize(N);
                makeNoiseRad(nR, T, W, H, base ^ 0x2222u, fseed ^ 0xB2u, 1.0f, rrx, rry, shp);
                makeNoiseRad(nG, T, W, H, base ^ 0x3333u, fseed ^ 0xC3u, 1.0f, rrx, rry, shp);
                makeNoiseRad(nB, T, W, H, base ^ 0x4444u, fseed ^ 0xD4u, 1.0f, rrx, rry, shp);
            }
            if (P.grainStreaks > 0.0f) {
                sL.resize(N); sC.resize(N);
                makeNoise(sL, T, W, H, base ^ 0x5555u, fseed ^ 0xE5u, 1.0f, 18.0f * scale, 18.0f * scale);
                makeNoise(sC, T, W, H, base ^ 0x6666u, fseed ^ 0xF6u, 1.0f, 24.0f * scale, 24.0f * scale);
            }
            const float norm = 1.0f / std::sqrt((1.0f - sat) * (1.0f - sat) + sat * sat);
            const float baseAmp = gg.grainAmp * grainIsoAmp(P) * P.grainStrength * stockGrainMul;
            const float gb = P.granuleBright, gd = P.granuleDark;
            const float sa = P.grainStreaks * 0.25f;
            const float silv = grainSilverGain(P), sfine = grainSilverFine(P);
            if (usesDensityGrain(P)) densGrain = true; else {
            const std::shared_ptr<const GrainLut> glutP = grainLutCached(P, baseAmp * (1.0f + silv), sa);   // the table covers the silver gain
            const GrainLut& glut = *glutP;
            parallelFor(N, [&](size_t i0_, size_t i1_) {
                forFours(i0_, i1_, [&](size_t i, int q) {
                    F4 c[3] = {loadN(&R[i], q), loadN(&G[i], q), loadN(&B[i], q)};
                    const F4 one(1.0f), l = luma3(c), w0 = grainFineShare(stopsOf(l));
                    const F4 amp = F4(baseAmp) * toneGain3(toneProxy(l), P.gSh, P.gMid, P.gHi, P.grainToneStyle) * (one + F4(silv) * w0);
                    const F4 w = grainRoughShare(w0 + F4(sfine) * (one - w0), P.grainRough);
                    const F4 nl = vsqrt(one - w) * loadN(&nL[i], q) + vsqrt(w) * loadN(&nF[i], q);
                    const Plane* nC[3] = {&nR, &nG, &nB};
                    for (int k = 0; k < 3; ++k) {
                        const F4 nc = sat > 0.001f ? loadN(&(*nC[k])[i], q) : F4(0.0f), sg = amp * F4(P.chan[k]);
                        F4 n = (nl * F4(1.0f - sat) + nc * F4(sat)) * F4(norm);
                        n = n * vselect(vgt(n, F4(0.0f)), F4(1.0f + gb), F4(1.0f + gd));
                        F4 st = sg * n + glut.at(k, stopsOf(c[k]), sg);
                        if (P.grainStreaks > 0.0f) st = st + F4(sa) * loadN(&sL[i], q) + F4(sa * 0.5f * (k == 0 ? 1.0f : (k == 2 ? -1.0f : 0.0f))) * loadN(&sC[i], q);
                        c[k] = c[k] * vexp2(st);
                    }
                    storeN(&R[i], c[0], q); storeN(&G[i], c[1], q); storeN(&B[i], c[2], q);
                });
            });
            }
        }
        if (P.dustStyle > 0 || P.hairStyle > 0 || P.scratchStyle > 0) {
            std::vector<DustParticle> dust;
            damageParticles(P, W, H, scale, dust);
            for (size_t n = 0; n < dust.size(); ++n) {
                const DustParticle& dp = dust[n];
                for (int y = std::max(0, dp.y0 - dp.r); y <= std::min(H - 1, dp.y0 + dp.r); ++y)
                    for (int x = std::max(0, dp.x0 - dp.r); x <= std::min(W - 1, dp.x0 + dp.r); ++x) {
                        float d = std::sqrt((float)((x - dp.x0) * (x - dp.x0) + (y - dp.y0) * (y - dp.y0)));
                        float w = clampf(clampf(1.0f - (d - dp.rad * 0.5f) / (dp.rad * 0.8f + 0.5f), 0.0f, 1.0f) * dp.str, 0.0f, 1.0f);
                        if (w <= 0) continue;
                        size_t i = (size_t)y * W + x;
                        if (dp.bright) { float add = w * 0.18f * 8.0f; R[i] += add; G[i] += add; B[i] += add; }
                        else { float m = 1.0f - 0.85f * w; R[i] *= m; G[i] *= m; B[i] *= m; }
                    }
            }
        }

        // ------------------------------------------------------ physical density: develop the negative (scene -> density)
        // From here the planes hold negative density (the output stage prints or scans it).
        if (usesPhysicalFilm(P)) {
            PhysNeg n = physicalNegSetup(P, stockRef); physicalNegSetupGrey(n);
            // Gamut Comp acts here as it does in the Look-based engine: saturated camera colours (stage lights in S-Gamut3, ...)
            // land outside Rec.709 with a negative channel, which the layers would read as "no light" (hard-clipped pure red)
            const float gAmt = P.gamutComp, gS = gAmt > 0.0f ? gamutScale(gAmt) : 0.0f;
            const PhysMtf mt = physicalMtfSetup(P, n, W, H);
            const bool perPixel = !(mt.on || mt.dirOn);          // no blur between the exposure and the density
            // f(c, i, n): four pixels of the three planes, in place
            auto fours = [&](const std::function<void(size_t, size_t)>& range) { parallelFor(N, [&](size_t i0_, size_t i1_) { range(i0_, i1_); }); };
            fours([&](size_t i0_, size_t i1_) {
                forFours(i0_, i1_, [&](size_t i, int q) {
                    F4 c[3] = {loadN(&R[i], q), loadN(&G[i], q), loadN(&B[i], q)};
                    if (gAmt > 0.0f) gamutCompress4(c, gAmt, gS);
                    if (perPixel) physicalNegLayers(n, c); else physicalNegExpose(n, c);
                    storeN(&R[i], c[0], q); storeN(&G[i], c[1], q); storeN(&B[i], c[2], q);
                });
            });
            Plane* lay[3] = {&R, &G, &B};
            if (mt.on) {
                // film MTF: light scatter in each layer blurs its exposure (w G1 + (1 - w) G2); development follows, then the
                // adjacency effect sharpens each layer's density against its own surroundings (same order as the GPU)
                Plane t1(N), t2(N);
                for (int k = 0; k < 3; ++k) {
                    Plane& L = *lay[k];
                    const MtfBox& b1 = mt.s1[k]; const MtfBox& b2 = mt.s2[k];
                    boxPasses(L.data(), t1.data(), T.data(), W, H, b1.rx, b1.fx, b1.ry, b1.fy);
                    boxPasses(L.data(), t2.data(), T.data(), W, H, b2.rx, b2.fx, b2.ry, b2.fy);
                    const float w = mt.w, w2 = 1.0f - mt.w;
                    fours([&](size_t i0_, size_t i1_) { forFours(i0_, i1_, [&](size_t i, int q) { storeN(&L[i], loadN(&t2[i], q) * F4(w2) + loadN(&t1[i], q) * F4(w), q); }); });
                }
            }
            if (mt.dirOn) {
                // development with the interimage inhibitor diffusing between the layers: log exposures and the field, the
                // field blurred, then the curves
                Plane f0[3]; for (int k = 0; k < 3; ++k) f0[k].resize(N);
                fours([&](size_t i0_, size_t i1_) {
                    forFours(i0_, i1_, [&](size_t i, int q) {
                        F4 c[3] = {loadN(&R[i], q), loadN(&G[i], q), loadN(&B[i], q)}, f[3];
                        physicalNegLog(n, c); physicalNegField(n, c, f);
                        for (int k = 0; k < 3; ++k) { storeN(&(*lay[k])[i], c[k], q); storeN(&f0[k][i], f[k], q); }
                    });
                });
                for (int k = 0; k < 3; ++k) { Plane o(N); boxPasses(f0[k].data(), o.data(), T.data(), W, H, mt.dir.rx, mt.dir.fx, mt.dir.ry, mt.dir.fy); f0[k].swap(o); }
                fours([&](size_t i0_, size_t i1_) {
                    forFours(i0_, i1_, [&](size_t i, int q) {
                        F4 c[3] = {loadN(&R[i], q), loadN(&G[i], q), loadN(&B[i], q)};
                        const F4 f[3] = {loadN(&f0[0][i], q), loadN(&f0[1][i], q), loadN(&f0[2][i], q)};
                        physicalNegCurves(n, c, f);
                        for (int k = 0; k < 3; ++k) storeN(&(*lay[k])[i], c[k], q);
                    });
                });
            } else if (mt.on) {
                fours([&](size_t i0_, size_t i1_) {
                    forFours(i0_, i1_, [&](size_t i, int q) {
                        F4 c[3] = {loadN(&R[i], q), loadN(&G[i], q), loadN(&B[i], q)};
                        physicalNegDevelop(n, c);
                        for (int k = 0; k < 3; ++k) storeN(&(*lay[k])[i], c[k], q);
                    });
                });
            }
            if (mt.on) {
                Plane t1(N);
                for (int k = 0; k < 3; ++k) {
                    if (!(mt.k[k] > 0.0f)) continue;
                    Plane& L = *lay[k];
                    const MtfBox& bs = mt.adj[k];
                    boxPasses(L.data(), t1.data(), T.data(), W, H, bs.rx, bs.fx, bs.ry, bs.fy);
                    const float kk = mt.k[k], dm = n.dMin[k];
                    fours([&](size_t i0_, size_t i1_) { forFours(i0_, i1_, [&](size_t i, int q) { storeN(&L[i], physicalNegAdjacency(loadN(&L[i], q), loadN(&t1[i], q), kk, dm), q); }); });
                }
            }
            // dyes, then the grain on the developed negative (Grain Model = Density, see grainDensity)
            const DensityGrain dg = makeDensityGrain(P, n, stockRef, stockGrainMul);
            const bool col = dg.sat > 0.001f, str = P.grainStreaks > 0.0f;
            fours([&](size_t i0_, size_t i1_) {
                forFours(i0_, i1_, [&](size_t i, int q) {
                    F4 c[3] = {loadN(&R[i], q), loadN(&G[i], q), loadN(&B[i], q)};
                    physicalNegFinish(n, c);
                    if (densGrain) {
                        const F4 z(0.0f);
                        grainDensity(dg, c, loadN(&nL[i], q), loadN(&nF[i], q), col ? loadN(&nR[i], q) : z, col ? loadN(&nG[i], q) : z, col ? loadN(&nB[i], q) : z,
                                     str ? loadN(&sL[i], q) : z, str ? loadN(&sC[i], q) : z);
                    }
                    for (int k = 0; k < 3; ++k) storeN(&(*lay[k])[i], c[k], q);
                });
            });
        }

        // ------------------------------------------------------ lab (Full / Negative Only)
        if ((P.mode == MODE_FULL || P.mode == MODE_NEG_ONLY) && !usesPhysicalFilm(P) && !labIsIdentity(P)) {
            const LabCfg lab = makeLab(P);
            parallelFor(N, [&](size_t i0_, size_t i1_) {
            for (size_t i = i0_; i < i1_; ++i) {
                float c[3] = {R[i], G[i], B[i]};
                labColor(P, lab, c);
                R[i] = c[0]; G[i] = c[1]; B[i] = c[2];
            }
            });
        }
    }

    // ---------------------------------------------------------- output stage
    // f(c): four pixels, planes -> output values
    auto output = [&](const std::function<void(size_t, size_t)>& range) { parallelFor(N, [&](size_t i0_, size_t i1_) { range(i0_, i1_); }); };
    if (P.mode == MODE_HG_ONLY) {
        output([&](size_t i0_, size_t i1_) {
            forFours(i0_, i1_, [&](size_t i, int q) {
                F4 c[3] = {loadN(&R[i], q), loadN(&G[i], q), loadN(&B[i], q)};
                for (int k = 0; k < 3; ++k) c[k] = srcEncode(P.srcSpace, c[k]);
                storePixels(dst + 4 * i, c, loadN(&A[i], q), q);
            });
        });
        return;
    }
    if (P.mode == MODE_NEG_ONLY) {
        const bool phys = usesPhysicalFilm(P);     // physical: a positive scan of the negative (Print mode reads it back)
        const PhysNeg sn = physicalNegSetup(P, stockRef);   // scan pivot: the stock's grey
        output([&](size_t i0_, size_t i1_) {
            forFours(i0_, i1_, [&](size_t i, int q) {
                F4 c[3] = {loadN(&R[i], q), loadN(&G[i], q), loadN(&B[i], q)};
                for (int k = 0; k < 3; ++k) c[k] = lin2di(phys ? physicalScanLinear(c[k], 0.0f, sn.sref[k], sn.sslope[k]) : c[k]);   // planes hold negative density
                storePixels(dst + 4 * i, c, loadN(&A[i], q), q);
            });
        });
        return;
    }

    // print + display
    const PrintCfg pc = makePrint(P);
    const float tiltAmt = (1.0f - pc.color) * (1.0f - pc.neutral);
    const float printSat = 0.88f + 0.12f * pc.color - 0.06f * pc.printLike;
    const M3f toDisp(CM.workToDisp[clampi(P.display, 0, DISP_COUNT - 1)]);
    const bool physOut = usesPhysicalFilm(P);
    const int lookOut = lookOutKind(P.printSystem);
    const PhysPrint php = physOut ? physicalPrintSetup(P, stockRef) : lookPrintSetup(P);
    output([&](size_t i0_, size_t i1_) {
        forFours(i0_, i1_, [&](size_t i, int q) {
            F4 c[3] = {loadN(&R[i], q), loadN(&G[i], q), loadN(&B[i], q)};
            if (physOut) {
                if (P.mode == MODE_PRINT_ONLY)          // input: the Negative mode's scan -> back to the negative's density
                    for (int k = 0; k < 3; ++k) c[k] = physicalScanDensity(c[k], php.sref[k], php.sslope[k]);
                physicalPrintDensity(php, c);
                writeOutput(P, toDisp, php.kind, c);
            } else if (lookOut == LOOK_OUT_PRINT) {     // Look-based: a measured print film, Cineon Film Log or Linear
                for (int k = 0; k < 3; ++k) c[k] = lookRefDensity(c[k]);
                physicalPrintDensity(php, c);
                writeOutput(P, toDisp, PHYS_OUT_PRINT, c);
            } else if (lookOut == LOOK_OUT_CINEON) {
                for (int k = 0; k < 3; ++k) c[k] = lookCineonCode(c[k]);
                writeOutput(P, toDisp, PHYS_OUT_CINEON, c);
            } else if (lookOut == LOOK_OUT_LINEAR) {
                writeOutput(P, toDisp, PHYS_OUT_LINEAR, c);
            } else {                                    // the parametric print curve
                const F4 s = vtanh(stopsOf(luma3(c)) * F4(1.0f / 3.0f)) * F4(tiltAmt);
                const F4 cast[3] = {F4(0.25f) * s, F4(0.06f) * vmax(s, F4(0.0f)), F4(-0.25f) * s};
                for (int k = 0; k < 3; ++k) c[k] = printY(pc, stopsOf(c[k]) + cast[k]);
                const F4 L = luma3(c);
                for (int k = 0; k < 3; ++k) c[k] = L + (c[k] - L) * F4(printSat);
                writeDisplay(P, toDisp, c);
            }
            storePixels(dst + 4 * i, c, loadN(&A[i], q), q);
        });
    });
}

} // namespace film

/* CoGem Pro - OpenCL C 1.2 kernels (GPU path).
   Mirrors src/FilmEngine.h stage by stage. The same text is compiled as C++ by the unit tests
   (tests/gpu_emulation.h) and compared against the CPU engine.
   Rules: every float literal has an f suffix (no fp64 needed), no pointers to pointers,
   helper functions that take buffers carry explicit address-space qualifiers. */

/* ------------------------------------------------------------------ tables */
/* cast r,g,b | slope r,g,b | sat | fog | crosstalk | bleach | mono | pad */


/* ------------------------------------------------------------------ helpers */
static float clampf(float v, float a, float b) { return v < a ? a : (v > b ? b : v); }
/* table position clamped to 0..hi; NaN (a NaN pixel from the host) gives 0, so it can never index outside the table */
static float clampIdx(float v, float hi) { return v > 0.0f ? (v < hi ? v : hi) : 0.0f; }
/* decoded input: NaN -> 0, +-Inf and huge values -> +-65504 (FilmEngine.h finiteIn) */
static float finiteIn(float v) { return v == v ? (v < -65504.0f ? -65504.0f : (v > 65504.0f ? 65504.0f : v)) : 0.0f; }
static float lerpf(float a, float b, float t) { return a + (b - a) * t; }
static float smooth01(float a, float b, float x) {
    float t = clampf((x - a) / (b - a), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}
static float luma3(float r, float g, float b) { return 0.2126f * r + 0.7152f * g + 0.0722f * b; }
static float stopsOf(float lin) { return log2((lin > 1e-6f ? lin : 1e-6f) / 0.18f); }
static float fromStops(float x) { return 0.18f * exp2(x); }

static uint hash32(uint x) {
    x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16;
    return x;
}
static float u01(uint h) { return (float)(h >> 8) * (1.0f / 16777216.0f); }
static float gaussHash(uint seed, uint idx) {
    uint h1 = hash32(seed ^ hash32(idx * 2654435761u + 0x9e3779b9u));
    uint h2 = hash32(h1 + 0x9e3779b9u);
    float s = (float)(h1 & 0xFFFFu) + (float)(h1 >> 16) + (float)(h2 & 0xFFFFu) + (float)(h2 >> 16);
    return (s * (1.0f / 65536.0f) - 2.0f) * 1.7320508f;
}

/* ------------------------------------------------------------------ colour transfer functions */
static float di2lin(float v) { return v <= 0.02740668f ? v / 10.44426855f : exp2(v / 0.07329248f - 7.0f) - 0.0075f; }
static float lin2di(float l) { return l <= 0.00262409f ? l * 10.44426855f : (log2(l + 0.0075f) + 7.0f) * 0.07329248f; }

/* ---- more camera log curves (same formulas and constants as Color.h) */
static float vlog_dec(float y) { return y < 0.181f ? (y - 0.125f) / 5.6f : exp2((y - 0.598206f) / 0.241514f * 3.32192809f) - 0.00873f; }
static float vlog_enc(float x) { return x < 0.01f ? 5.6f * x + 0.125f : 0.241514f * 0.30102999f * log2(x + 0.00873f) + 0.598206f; }
static float clog_dec(float y) {
    float x = y < 0.12512248f ? -(exp2((0.12512248f - y) / 0.45310179f * 3.32192809f) - 1.0f) / 10.1596f
                                    :  (exp2((y - 0.12512248f) / 0.45310179f * 3.32192809f) - 1.0f) / 10.1596f;
    return x * 0.9f;
}
static float clog_enc(float l) {
    float x = l / 0.9f;
    return x < 0.0f ? 0.12512248f - 0.45310179f * 0.30102999f * log2(-x * 10.1596f + 1.0f)
                    : 0.45310179f * 0.30102999f * log2(x * 10.1596f + 1.0f) + 0.12512248f;
}
static float clog2_dec(float y) {
    float x = y < 0.092864125f ? -(exp2((0.092864125f - y) / 0.24136077f * 3.32192809f) - 1.0f) / 87.09937546f
                                     :  (exp2((y - 0.092864125f) / 0.24136077f * 3.32192809f) - 1.0f) / 87.09937546f;
    return x * 0.9f;
}
static float clog2_enc(float l) {
    float x = l / 0.9f;
    return x < 0.0f ? 0.092864125f - 0.24136077f * 0.30102999f * log2(-x * 87.09937546f + 1.0f)
                    : 0.24136077f * 0.30102999f * log2(x * 87.09937546f + 1.0f) + 0.092864125f;
}
static float clog3_dec(float y) {
    float x;
    if (y < 0.097465473f) x = -(exp2((0.12783901f - y) / 0.36726845f * 3.32192809f) - 1.0f) / 14.98325f;
    else if (y <= 0.15277891f) x = (y - 0.12512219f) / 1.9754798f;
    else x = (exp2((y - 0.12240537f) / 0.36726845f * 3.32192809f) - 1.0f) / 14.98325f;
    return x * 0.9f;
}
static float clog3_enc(float l) {
    float x = l / 0.9f;
    if (x < -0.014f) return -0.36726845f * 0.30102999f * log2(-x * 14.98325f + 1.0f) + 0.12783901f;
    if (x <= 0.014f) return 1.9754798f * x + 0.12512219f;
    return 0.36726845f * 0.30102999f * log2(x * 14.98325f + 1.0f) + 0.12240537f;
}
static float flog_dec(float y) { return y < 0.100537775223865f ? (y - 0.092864f) / 8.735631f : exp2((y - 0.790453f) / 0.344676f * 3.32192809f) / 0.555556f - 0.009468f / 0.555556f; }
static float flog_enc(float x) { return x < 0.00089f ? 8.735631f * x + 0.092864f : 0.344676f * 0.30102999f * log2(0.555556f * x + 0.009468f) + 0.790453f; }
static float flog2_dec(float y) { return y < 0.100686685370811f ? (y - 0.092864f) / 8.799461f : exp2((y - 0.384316f) / 0.245281f * 3.32192809f) / 5.555556f - 0.064829f / 5.555556f; }
static float flog2_enc(float x) { return x < 0.000889f ? 8.799461f * x + 0.092864f : 0.245281f * 0.30102999f * log2(5.555556f * x + 0.064829f) + 0.384316f; }
static float applelog_dec(float p) {
    float R0 = -0.05641088f, Rt = 0.01f, c = 47.28711236f, beta = 0.00964052f, gamma = 0.08550479f, delta = 0.69336945f;
    float Pt = c * (Rt - R0) * (Rt - R0);
    if (p >= Pt) return exp2((p - delta) / gamma) - beta;
    if (p >= 0.0f) return sqrt(p / c) + R0;
    return R0;
}
static float applelog_enc(float r) {
    float R0 = -0.05641088f, Rt = 0.01f, c = 47.28711236f, beta = 0.00964052f, gamma = 0.08550479f, delta = 0.69336945f;
    if (r >= Rt) return gamma * log2(r + beta) + delta;
    if (r > R0) return c * (r - R0) * (r - R0);
    return 0.0f;
}
static float bmd5_dec(float y) {
    float A = 0.08692876065491224f, B = 0.005494072432257808f, C = 0.5300133392291939f, D = 8.283605932402494f, E = 0.09246575342465753f;
    return y < D * 0.005f + E ? (y - E) / D : exp((y - C) / A) - B;
}
static float bmd5_enc(float x) {
    float A = 0.08692876065491224f, B = 0.005494072432257808f, C = 0.5300133392291939f, D = 8.283605932402494f, E = 0.09246575342465753f;
    return x < 0.005f ? D * x + E : A * 0.69314718f * log2(x + B) + C;
}

/* Sony S-Log2 (S-Log2 technical summary; colour-science sony.py): S-Log on 155/219 scaled light, 90 % white reflection */
/* normalisation, video-range code values. 18 % grey = 0.33953 (347). */
static float slog2_dec(float v) {
    float y = (v * 1023.0f - 64.0f) / 876.0f;
    float t = y >= 0.030001222851889303f ? exp2((y - 0.646596f) / 0.432699f * 3.32192809f) - 0.037584f
                                               : (y - 0.030001222851889303f) / 5.0f;
    return t * 0.9f * (219.0f / 155.0f);
}
static float slog2_enc(float l) {
    float t = l * (155.0f / 219.0f) / 0.9f;
    float y = t >= 0.0f ? 0.432699f * 0.30102999f * log2(t + 0.037584f) + 0.646596f : t * 5.0f + 0.030001222851889303f;
    return (64.0f + 876.0f * y) / 1023.0f;
}
/* Nikon N-Log (N-Log specification 1.0.0): 10-bit code / 1023. 18 % grey = 0.36367 (372). */
static float nlog_dec(float v) {
    if (v < 452.0f / 1023.0f) { float r = v * (1023.0f / 650.0f); return r * r * r - 0.0075f; }
    return exp((v * 1023.0f - 619.0f) / 150.0f);
}
static float nlog_enc(float l) {
    if (l < 0.328f) { float a = l + 0.0075f; return 650.0f / 1023.0f * (a > 0.0f ? exp2(log2(a) * (1.0f / 3.0f)) : -exp2(log2(-a) * (1.0f / 3.0f))); }
    return (150.0f * 0.69314718f * log2(l) + 619.0f) / 1023.0f;
}
/* DJI D-Log (D-Log / D-Gamut white paper). 18 % grey = 0.39876 (408). */
static float dlog_dec(float y) { return y <= 0.14f ? (y - 0.0929f) / 6.025f : (exp2((3.89616f * y - 2.27752f) * 3.32192809f) - 0.0108f) / 0.9892f; }
static float dlog_enc(float x) { return x <= 0.0078f ? 6.025f * x + 0.0929f : 0.256663f * 0.30102999f * log2(x * 0.9892f + 0.0108f) + 0.584555f; }
/* Leica L-Log (L-Log reference manual). 18 % grey = 0.43531 (445). */
static float llog_dec(float y) { return y <= 0.138f ? (y - 0.09f) / 8.0f : (exp2((y - 0.6f) / 0.27f * 3.32192809f) - 0.0115f) / 1.3f; }
static float llog_enc(float x) { return x <= 0.006f ? 8.0f * x + 0.09f : 0.27f * 0.30102999f * log2(1.3f * x + 0.0115f) + 0.6f; }

static float srcDecode(int s, float v, __constant float* P) {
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

static float srcEncode(int s, float l, __constant float* P) {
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

static float srgb_enc(float l) {
    l = l > 0.0f ? l : 0.0f;
    return l <= 0.0031308f ? 12.92f * l : 1.055f * pow(l, 1.0f / 2.4f) - 0.055f;
}
static float pq_enc(float nits) {
    float y = pow((nits > 0.0f ? nits : 0.0f) / 10000.0f, 0.1593017578125f);
    return pow((0.8359375f + 18.8515625f * y) / (1.0f + 18.6875f * y), 78.84375f);
}

/* ------------------------------------------------------------------ pixel helpers (private pointers only) */
static void gamutCompress(float* c, float amount) {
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

static float printY(float tone, float black, float rolloff, int tele, float x) {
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
__kernel void k_decode(__global const float* src, __global float* R, __global float* G, __global float* B,
                       __global float* A, __constant float* P) {
    uint i = (uint)get_global_id(0);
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
    r = finiteIn(r); g = finiteIn(g); b = finiteIn(b);
    if (mode != 2) { r *= P[PI_GAIN_R]; g *= P[PI_GAIN_G]; b *= P[PI_GAIN_B]; }
    R[i] = r; G[i] = g; B[i] = b;
}

__kernel void k_weave(__global const float* Ri, __global const float* Gi, __global const float* Bi,
                      __global float* Ro, __global float* Go, __global float* Bo, __constant float* P) {
    uint i = (uint)get_global_id(0);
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
static void kadd(float* s, float* c, float v) {
    float y = v - *c;
    float t = *s + y;
    *c = (t - *s) - y;
    *s = t;
}

/* Box blur with several work-items per row / column: each work-item sums its own window start and then slides.
   segs = number of segments per line; global size = lines * segs. */
/* fr = fractional radius: weight fr on the two taps at +-(r+1) besides the window [-r, r]; fr = 0 is the plain box. */
__kernel void k_boxH(__global const float* in, __global float* out, int W, int H, int r, float fr, int segs) {
    int g = (int)get_global_id(0);
    int y = g % H, sg = g / H;
    if (sg >= segs) return;
    int x0 = (sg * W) / segs, x1 = ((sg + 1) * W) / segs;
    float inv = 1.0f / ((float)(2 * r + 1) + 2.0f * fr);
    __global const float* a = in + (size_t)y * (size_t)W;
    __global float* o = out + (size_t)y * (size_t)W;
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

__kernel void k_boxV(__global const float* in, __global float* out, int W, int H, int r, float fr, int segs) {
    int g = (int)get_global_id(0);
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

/* The whole 3-pass box blur along one axis as one weighted sum per pixel, for small and medium radii (one work-item per pixel,
   neighbours read neighbouring pixels). One pass over the plane instead of three: the taps read are the same number, but the plane
   is written, and the kernel launched, once. w: the weight table of Blur.h makeBoxFir (row k: the pixel at distance k from the end
   of the line, over the 2m + 1 pixels at that end; row m: every pixel further in), a gain included. Lines have at least 2m + 1 pixels. */
__kernel void k_firH(__global const float* in, __global float* out, __constant float* w, int W, int H, int m) {
    int i = (int)get_global_id(0);
    if (i >= W * H) return;
    int y = i / W, x = i - y * W, e = W - 1 - x, n = 2 * m + 1;
    int nearest = x < e ? x : e, row = nearest < m ? nearest : m, first = x - m;
    first = first < 0 ? 0 : (first > W - n ? W - n : first);
    int step = e < x ? -1 : 1, t = row * n + (e < x ? n - 1 : 0);          /* the far end reads its weights backwards */
    __global const float* a = in + (size_t)y * (size_t)W + (size_t)first;
    float s = 0.0f;
    for (int k = 0; k < n; ++k) { s += w[t] * a[k]; t += step; }
    out[i] = s;
}

__kernel void k_firV(__global const float* in, __global float* out, __constant float* w, int W, int H, int m) {
    int i = (int)get_global_id(0);
    if (i >= W * H) return;
    int y = i / W, x = i - y * W, e = H - 1 - y, n = 2 * m + 1;
    int nearest = y < e ? y : e, row = nearest < m ? nearest : m, first = y - m;
    first = first < 0 ? 0 : (first > H - n ? H - n : first);
    int step = e < y ? -1 : 1, t = row * n + (e < y ? n - 1 : 0);
    __global const float* a = in + (size_t)first * (size_t)W + (size_t)x;
    float s = 0.0f;
    for (int k = 0; k < n; ++k) { s += w[t] * a[(size_t)k * (size_t)W]; t += step; }
    out[i] = s;
}

/* reduced-resolution blur helpers: block-average down by f, bilinear up */
__kernel void k_down(__global const float* in, __global float* out, int W, int H, int w, int h, int f) {
    int i = (int)get_global_id(0);
    int y = i / w, x = i - y * w;
    int xa = x * f, ya = y * f, xb = xa + f < W ? xa + f : W, yb = ya + f < H ? ya + f : H;
    float s = 0.0f;
    for (int yy = ya; yy < yb; ++yy)
        for (int xx = xa; xx < xb; ++xx) s += in[(size_t)yy * (size_t)W + (size_t)xx];
    out[i] = s / (float)((xb - xa) * (yb - ya));
}

/* a plane at 1/f resolution (k_down) read at full-resolution pixel (x, y), bilinear; f = 1: the plane itself */
static float upAt(__global const float* in, int x, int y, int W, int H, int f) {
    if (f <= 1) return in[(size_t)y * (size_t)W + (size_t)x];
    int w = (W + f - 1) / f, h = (H + f - 1) / f;
    float sy = ((float)y + 0.5f) / (float)f - 0.5f, sx = ((float)x + 0.5f) / (float)f - 0.5f;
    int ya0 = (int)floor(sy), xa0 = (int)floor(sx);
    float fy = sy - (float)ya0, fx = sx - (float)xa0;
    int ya = ya0 < 0 ? 0 : (ya0 > h - 1 ? h - 1 : ya0), yb = ya0 + 1 < 0 ? 0 : (ya0 + 1 > h - 1 ? h - 1 : ya0 + 1);
    int xa = xa0 < 0 ? 0 : (xa0 > w - 1 ? w - 1 : xa0), xb = xa0 + 1 < 0 ? 0 : (xa0 + 1 > w - 1 ? w - 1 : xa0 + 1);
    float top = in[(size_t)ya * (size_t)w + (size_t)xa] + (in[(size_t)ya * (size_t)w + (size_t)xb] - in[(size_t)ya * (size_t)w + (size_t)xa]) * fx;
    float bot = in[(size_t)yb * (size_t)w + (size_t)xa] + (in[(size_t)yb * (size_t)w + (size_t)xb] - in[(size_t)yb * (size_t)w + (size_t)xa]) * fx;
    return top + (bot - top) * fy;
}
__kernel void k_up(__global const float* in, __global float* out, int W, int H, int f) {
    int i = (int)get_global_id(0);
    int y = i / W;
    out[i] = upAt(in, i - y * W, y, W, H, f);
}

__kernel void k_copy(__global float* dst, __global const float* src) {
    uint i = (uint)get_global_id(0);
    dst[i] = src[i];
}
__kernel void k_fill(__global float* dst, float v) {
    uint i = (uint)get_global_id(0);
    dst[i] = v;
}
/* dst = (dst * a + b * src) * c in one pass (before 1.5.0: k_scale, k_madd and k_scale, up to three passes over the plane;
   same operations in the same order) */
__kernel void k_mix(__global float* dst, __global const float* src, float a, float b, float c) {
    uint i = (uint)get_global_id(0);
    float v = dst[i] * a;
    v += b * src[i];
    dst[i] = v * c;
}

/* ------------------------------------------------------------------ acutance */
__kernel void k_logluma(__global const float* R, __global const float* G, __global const float* B, __global float* Lg) {
    uint i = (uint)get_global_id(0);
    Lg[i] = log2(fmax(luma3(R[i], G[i], B[i]), 1e-5f));
}

__kernel void k_acut_apply(__global float* R, __global float* G, __global float* B, __global const float* Lg,
                           __global const float* Bf, __global const float* Bc, __constant float* P) {
    uint i = (uint)get_global_id(0);
    float fd = P[PI_ACUT_FD], cd = P[PI_ACUT_CD], limF = P[PI_ACUT_LIMF], limC = P[PI_ACUT_LIMC];
    float delta = 0.0f;
    if (fd != 0.0f) { float d = (Lg[i] - Bf[i]) * fd * 0.8f; delta += limF * tanh(d / limF); }
    if (cd != 0.0f) { float d = (Lg[i] - Bc[i]) * cd * 0.8f; delta += limC * tanh(d / limC); }
    float g = exp2(delta);
    R[i] *= g; G[i] *= g; B[i] *= g;
}

/* ------------------------------------------------------------------ halation / aura */
__kernel void k_hal_src(__global const float* R, __global const float* G, __global const float* B,
                        __global float* H0, float lo, float hi) {
    uint i = (uint)get_global_id(0);
    float l = luma3(R[i], G[i], B[i]);
    H0[i] = l > 0.0f ? l * smooth01(lo, hi, stopsOf(l)) : 0.0f;
}

/* halation (and aura) source: the light that reaches the base is mostly red (FilmEngine.h kHalSrcW / halSource); a neutral light
   gives its luma, as the bloom source k_hal_src does */
__kernel void k_halbase_src(__global const float* R, __global const float* G, __global const float* B, __global float* H0, float lo) {
    uint i = (uint)get_global_id(0);
    float l = 0.72f * R[i] + 0.23f * G[i] + 0.05f * B[i];
    H0[i] = l > 0.0f ? l * smooth01(lo, lo + 3.0f, stopsOf(l)) : 0.0f;
}

static float hal_add(float v, float d) { return d < 0.0f ? fmin(v, fmax(v + d, 0.0f)) : v + d; }

/* the four halation layers, one after the other: glow only where the blurred highlight is brighter than the highlight itself (around
   bright areas, not inside them); the weights of a layer may be negative (takes light away, never below zero). The layers are read
   at the resolution they were blurred at (P[PI_HAL_F]). */
__kernel void k_hal_apply(__global float* R, __global float* G, __global float* B, __global const float* H0,
                          __global const float* l0, __global const float* l1, __global const float* l2, __global const float* l3,
                          __constant float* P) {
    uint i = (uint)get_global_id(0);
    int W = (int)P[PI_W], H = (int)P[PI_H], y = (int)i / W, x = (int)i - y * W;
    float h0 = H0[i], r = R[i], g = G[i], b = B[i], o[4];
    o[0] = upAt(l0, x, y, W, H, (int)P[PI_HAL_F]) - h0;
    o[1] = upAt(l1, x, y, W, H, (int)P[PI_HAL_F + 1]) - h0;
    o[2] = upAt(l2, x, y, W, H, (int)P[PI_HAL_F + 2]) - h0;
    o[3] = upAt(l3, x, y, W, H, (int)P[PI_HAL_F + 3]) - h0;
    for (int j = 0; j < 4; ++j) {
        if (o[j] > 0.0f) {
            r = hal_add(r, o[j] * P[PI_HAL_W + 3 * j]);
            g = hal_add(g, o[j] * P[PI_HAL_W + 3 * j + 1]);
            b = hal_add(b, o[j] * P[PI_HAL_W + 3 * j + 2]);
        }
    }
    R[i] = r; G[i] = g; B[i] = b;
}

/* glow added with the strength at P[off] and the tint at P[off+1..3] (aura and bloom share this kernel) */
__kernel void k_aura_apply(__global float* R, __global float* G, __global float* B, __global const float* layer,
                           __constant float* P, int off) {
    uint i = (uint)get_global_id(0);
    float a = layer[i] * P[off];
    R[i] += a * P[off + 1];
    G[i] += a * P[off + 2];
    B[i] += a * P[off + 3];
}

/* ------------------------------------------------------------------ negative colour & tone */
__kernel void k_negcolor(__global float* R, __global float* G, __global float* B, __constant float* P) {
    uint i = (uint)get_global_id(0);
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

/* ------------------------------------------------------------------ physical density-domain negative stage.
   Datasheet stocks (P[PI_PHY_MEAS]): exposure matrix + measured curve tables (FilmProfiles.h); the others: the preset
   translation (logistic layer curves). */
/* Monotone cubic interpolation of sampled sensitometric curves: one cubic per interval, worked out on the host
   (PhysicalFilm.h physicalCurveCells / physicalCurveAt). o: first coefficient in P, n: samples of the curve. */
static float physTab(__constant float* P, int o, int n, float x0, float dx, float x) {
    float f = clampIdx((x - x0) / dx, (float)(n - 1));
    int i = (int)f; if (i > n - 2) i = n - 2;
    f -= (float)i;
    o += 4 * i;
    return P[o] + f * (P[o + 1] + f * (P[o + 2] + f * P[o + 3]));
}
/* physical density engine, negative (PhysicalFilm.h): 1a) layer exposure, [film MTF scatter: blurs on the host],
   1b) development with interimage (k_phys_develop per pixel, or k_phys_log -> the field blurred on the host -> k_phys_curves),
   [1c) adjacency: k_phys_adj], 3) dyes + retained silver. The planes hold scene-linear light before and negative density after. */
/* 1a) scene -> layer exposure: PhysicalFilm.h physicalRootPolyExposure */
static void physRootPoly(__constant float* P, const float* v, float* e) {
    float r = fmax(v[0], 0.0f), g = fmax(v[1], 0.0f), b = fmax(v[2], 0.0f);
    float f[6] = {v[0], v[1], v[2], sqrt(r * g), sqrt(g * b), sqrt(r * b)};
    for (int c = 0; c < 3; ++c) {
        int o = PI_PHY_RPOLY + 6 * c;
        e[c] = P[o] * f[0] + P[o + 1] * f[1] + P[o + 2] * f[2] + P[o + 3] * f[3] + P[o + 4] * f[4] + P[o + 5] * f[5];
    }
}
__kernel void k_phys_expose(__global float* R, __global float* G, __global float* B, __constant float* P) {
    uint i = (uint)get_global_id(0);
    float v[3] = {R[i], G[i], B[i]};
    gamutCompress(v, P[PI_NEG_GAMUT]);                  /* as the CPU: Gamut Comp before the layers */
    if (P[PI_PHY_MEAS] > 0.5f) {
        float e[3];
        physRootPoly(P, v, e);
        for (int c = 0; c < 3; ++c) v[c] = e[c];
    }
    R[i] = fmax(v[0], 0.0f); G[i] = fmax(v[1], 0.0f); B[i] = fmax(v[2], 0.0f);   /* no negative light */
}
/* 1b) PhysicalFilm.h physicalNegLog / physicalNegCurve / physicalNegField / physicalNegCurves (same arithmetic) */
static void physNegLog(__constant float* P, float* v) {
    float st[3];
    for (int c = 0; c < 3; ++c) st[c] = fmax(log2(fmax(v[c], 1.0e-6f) / 0.18f) + P[PI_PHY_EXPOSURE], P[PI_PHY_NTOE + c] / fmax(P[PI_PHY_NEG_CONTRAST], 0.05f));   /* layer floor (physicalExposureFloor) */
    float avg = (st[0] + st[1] + st[2]) / 3.0f, xt = P[PI_PHY_NXT];
    for (int c = 0; c < 3; ++c) v[c] = st[c] * (1.0f - xt) + avg * xt;
}
static float physNegCurve(__constant float* P, int c, float x) {
    if (P[PI_PHY_MEAS] > 0.5f)
        return physTab(P, PI_PHY_NCURVE + c * 4 * (PHY_NEG_N - 1), PHY_NEG_N, P[PI_PHY_NX0], P[PI_PHY_NDX], x * P[PI_PHY_NEG_CONTRAST]) + P[PI_PHY_FOG];
    float z = clampf((x * P[PI_PHY_NEG_CONTRAST] - P[PI_PHY_NMID + c]) / fmax(0.25f, P[PI_PHY_NSCALE + c]), -18.0f, 18.0f);
    return P[PI_PHY_NDMIN + c] + (P[PI_PHY_NDMAX + c] - P[PI_PHY_NDMIN + c]) / (1.0f + exp(-z));
}
static void physNegField(__constant float* P, const float* x, float* F) {
    float s = (x[0] + x[1] + x[2]) / 3.0f;
    for (int c = 0; c < 3; ++c) F[c] = physNegCurve(P, c, x[c]) - physNegCurve(P, c, s);
}
static void physNegCurves(__constant float* P, float* x, const float* Fb) {
    float sum = Fb[0] + Fb[1] + Fb[2], ii = P[PI_PHY_II];
    for (int c = 0; c < 3; ++c) x[c] = physNegCurve(P, c, x[c] - ii * (sum - Fb[c]));
}
__kernel void k_phys_develop(__global float* R, __global float* G, __global float* B, __constant float* P) {
    uint i = (uint)get_global_id(0);
    float v[3] = {R[i], G[i], B[i]}, F[3] = {0.0f, 0.0f, 0.0f};
    physNegLog(P, v);
    if (P[PI_PHY_II] != 0.0f) physNegField(P, v, F);
    physNegCurves(P, v, F);
    R[i] = v[0]; G[i] = v[1]; B[i] = v[2];
}
__kernel void k_phys_log(__global float* R, __global float* G, __global float* B,
                         __global float* fR, __global float* fG, __global float* fB, __constant float* P) {
    uint i = (uint)get_global_id(0);
    float v[3] = {R[i], G[i], B[i]}, F[3];
    physNegLog(P, v);
    physNegField(P, v, F);
    R[i] = v[0]; G[i] = v[1]; B[i] = v[2]; fR[i] = F[0]; fG[i] = F[1]; fB[i] = F[2];
}
__kernel void k_phys_curves(__global float* R, __global float* G, __global float* B,
                            __global const float* fR, __global const float* fG, __global const float* fB, __constant float* P) {
    uint i = (uint)get_global_id(0);
    float v[3] = {R[i], G[i], B[i]}, F[3] = {fR[i], fG[i], fB[i]};
    physNegCurves(P, v, F);
    R[i] = v[0]; G[i] = v[1]; B[i] = v[2];
}
/* adjacency (edge) effect of development on one layer (PhysicalFilm.h physicalNegAdjacency): b = the density blurred over
   the diffusion length */
__kernel void k_phys_adj(__global float* D, __global const float* b, float k, float dmin) {
    uint i = (uint)get_global_id(0);
    float d = D[i];
    D[i] = fmax(dmin, d + k * (d - b[i]));
}

__kernel void k_phys_finish(__global float* R, __global float* G, __global float* B, __constant float* P) {
    uint i = (uint)get_global_id(0);
    float d[3] = {R[i], G[i], B[i]}, o[3];
    for (int c = 0; c < 3; ++c) o[c] = P[PI_PHY_NMIX + c * 3] * d[0] + P[PI_PHY_NMIX + c * 3 + 1] * d[1] + P[PI_PHY_NMIX + c * 3 + 2] * d[2];
    if (P[PI_STK_MONO] > 0.5f) {
        float m = P[PI_STK_MONOW] * o[0] + P[PI_STK_MONOW + 1] * o[1] + P[PI_STK_MONOW + 2] * o[2]; o[0] = m; o[1] = m; o[2] = m;
    } else {
        float L = 0.2126f * o[0] + 0.7152f * o[1] + 0.0722f * o[2], sat = P[PI_PHY_NSAT] * (1.0f - 0.35f * P[PI_PHY_NBLEACH]);
        for (int c = 0; c < 3; ++c) o[c] = L + (o[c] - L) * sat;
    }
    float nb = P[PI_PHY_NBLEACH];
    if (nb > 0.0f) {          /* retained silver, minus the grey's (timing) */
        float silver = nb * 0.45f * fmax(0.0f, (o[0] - P[PI_PHY_NDMIN] + o[1] - P[PI_PHY_NDMIN + 1] + o[2] - P[PI_PHY_NDMIN + 2]) / 3.0f) - P[PI_PHY_NBREF];
        for (int c = 0; c < 3; ++c) o[c] += silver;
    }
    R[i] = fmax(P[PI_PHY_NDMIN], clampf(o[0], 0.0f, 4.5f));
    G[i] = fmax(P[PI_PHY_NDMIN + 1], clampf(o[1], 0.0f, 4.5f));
    B[i] = fmax(P[PI_PHY_NDMIN + 2], clampf(o[2], 0.0f, 4.5f));
}

/* ------------------------------------------------------------------ grain */
__kernel void k_noise(__global float* out, uint seedStatic, uint seedFrame, float a, float b) {
    uint i = (uint)get_global_id(0);
    out[i] = a == 0.0f ? b * gaussHash(seedFrame, i) : a * gaussHash(seedStatic, i) + b * gaussHash(seedFrame, i);
}

__kernel void k_scale(__global float* a, float g) {
    uint i = (uint)get_global_id(0);
    a[i] *= g;
}

/* grain: exposure-preserving shift table (FilmEngine.h GrainLut: 193 exposures x 24 grain sigmas per channel, bilinear) */
static float grainLutAt(__global const float* lut, int k, float x, float sg, __constant float* P) {
    float fx = clampIdx((x - P[PI_GL_X0]) / P[PI_GL_DX], 192.0f);
    float fs = P[PI_GL_SMAX] > 0.0f ? clampIdx(sg / P[PI_GL_SMAX] * 23.0f, 23.0f) : 0.0f;
    int ix = (int)fx, is = (int)fs;
    ix = ix < 191 ? ix : 191; is = is < 22 ? is : 22;
    fx -= (float)ix; fs -= (float)is;
    int o = (k * 24 + is) * 193 + ix;
    float a = lut[o] + (lut[o + 1] - lut[o]) * fx, b = lut[o + 193] + (lut[o + 194] - lut[o + 193]) * fx;
    return a + (b - a) * fs;
}

/* FilmEngine.h toneGain3 (style 0 linear, 1 quadratic) and grainRoughShare */
static float grainToneGain(float v, float hi, __constant float* P) {
    float sh = P[PI_GR_TONE0], mid = P[PI_GR_TONE1];
    if (P[PI_GR_TONESTYLE] > 0.5f) { float u = 1.0f - v; return u * u * sh + 2.0f * u * v * mid + v * v * hi; }
    return v < 0.5f ? lerpf(sh, mid, v / 0.5f) : lerpf(mid, hi, (v - 0.5f) / 0.5f);
}
static float grainRough(float w, float r) { return r >= 0.0f ? w * (1.0f - r) : w + (1.0f - w) * (-r); }
__kernel void k_grain_apply(__global float* R, __global float* G, __global float* B,
                            __global const float* nL, __global const float* nF, __global const float* nR, __global const float* nG,
                            __global const float* nB, __global const float* sL, __global const float* sC,
                            __global const float* glut, __constant float* P) {
    uint i = (uint)get_global_id(0);
    float c[3];
    c[0] = R[i]; c[1] = G[i]; c[2] = B[i];
    float lx = stopsOf(luma3(c[0], c[1], c[2]));
    float v = clampf(1.0f / (1.0f + exp(-(0.6f * lx - 0.2f))), 0.0f, 1.0f);
    float zg = grainToneGain(v, P[PI_GR_TONE2], P);
    float sat = P[PI_GR_SAT], norm = P[PI_GR_NORM], gb = P[PI_GR_GB], gd = P[PI_GR_GD];
    int hasColor = sat > 0.001f, hasStreak = P[PI_GR_HASSTREAK] > 0.5f;
    float dl = 0.67f + 0.18f * lx;
    float D = 0.03f + 0.1f * log(1.0f + exp(dl / 0.1f));
    float w0 = tanh(0.5756463f * D);
    float amp = P[PI_GR_AMP] * zg * (1.0f + P[PI_GR_SILVER] * w0);   /* Bleach Bypass: silver granularity follows the density */
    float w = grainRough(w0 + P[PI_GR_SFINE] * (1.0f - w0), P[PI_GR_ROUGH]);
    float nl = sqrt(1.0f - w) * nL[i] + sqrt(w) * nF[i];
    float sa = P[PI_GR_STREAK];
    float sh[3];
    for (int k = 0; k < 3; ++k) sh[k] = grainLutAt(glut, k, stopsOf(c[k]), amp * P[PI_GR_CH0 + k], P);
    for (int k = 0; k < 3; ++k) {
        float nc = hasColor ? (k == 0 ? nR[i] : (k == 1 ? nG[i] : nB[i])) : 0.0f;
        float n = (nl * (1.0f - sat) + nc * sat) * norm;
        n = n > 0.0f ? n * (1.0f + gb) : n * (1.0f + gd);
        float st = amp * P[PI_GR_CH0 + k] * n + sh[k];
        if (hasStreak) st += sa * sL[i] + sa * 0.5f * sC[i] * (k == 0 ? 1.0f : (k == 2 ? -1.0f : 0.0f));
        c[k] *= exp2(st);
    }
    R[i] = c[0]; G[i] = c[1]; B[i] = c[2];
}

/* grain, Grain Model = Density (1.5.0, physical engine): on the developed negative's density (FilmEngine.h grainDensity) */
static float grainShiftLin(float sp, float sm) {          /* FilmEngine.h grainMeanShiftLinear */
    if (!(sp > 1e-5f || sm > 1e-5f)) return 0.0f;
    const float n1 = 0.269484f, n2 = 1.199609f, n3 = 2.545268f, w1 = 0.2516455f, w2 = 0.2236835f, w3 = 0.0246715f;
    return -log2(w1 * (exp2(n1 * sp) + exp2(-n1 * sm)) + w2 * (exp2(n2 * sp) + exp2(-n2 * sm)) +
                 w3 * (exp2(n3 * sp) + exp2(-n3 * sm)));
}
static float grainDensVar(float I, int dye, float F, float Fm) {   /* FilmEngine.h grainDensityVar */
    if (!dye) return I + 0.08f;
    float e = exp(-I / F), Ic = F * (1.0f - e);
    float If = fmax(I - Ic, 0.0f);
    return 10.0f * (Ic * e + 0.02f) + If * fmax(1.0f - If / Fm, 0.0f);
}
static float grainChartAt(__constant float* P, int k, float I) {   /* FilmEngine.h grainChartAt: datasheet granularity (kMeasuredGrain) */
    float f = clampIdx(sqrt(I * P[PI_GRD_TABK]) * (float)(GRD_TAB_N - 1), (float)(GRD_TAB_N - 1));
    int i = (int)f, o;
    i = i < GRD_TAB_N - 2 ? i : GRD_TAB_N - 2;
    o = PI_GRD_TAB + k * GRD_TAB_N + i;
    return P[o] + (P[o + 1] - P[o]) * (f - (float)i);
}
__kernel void k_grain_density(__global float* R, __global float* G, __global float* B,
                              __global const float* nL, __global const float* nF, __global const float* nR, __global const float* nG,
                              __global const float* nB, __global const float* sL, __global const float* sC, __constant float* P) {
    uint i = (uint)get_global_id(0);
    float d[3], o[3];
    d[0] = R[i]; d[1] = G[i]; d[2] = B[i];
    float lx = (d[1] - P[PI_GRD_GREY1]) / P[PI_GRD_SLOPE + 1];
    float v = clampf(1.0f / (1.0f + exp(-(0.6f * lx - 0.2f))), 0.0f, 1.0f);
    float zg = grainToneGain(v, P[PI_GRD_HI], P);
    float sat = P[PI_GR_SAT], norm = P[PI_GR_NORM], gb = P[PI_GR_GB], gd = P[PI_GR_GD], sa = 0.0f;
    int hasColor = sat > 0.001f, hasStreak = P[PI_GR_HASSTREAK] > 0.5f, mono = P[PI_GRD_MONO] > 0.5f, dye = P[PI_GRD_DYE] > 0.5f, chart = P[PI_GRD_CHART] > 0.5f;
    float w0 = tanh(0.5756463f * (fmax(d[1] - P[PI_GRD_DMIN + 1], 0.0f) + 0.03f));
    float amp = P[PI_GRD_AMP] * zg * (1.0f + P[PI_GR_SILVER] * w0);
    if (chart) amp /= sqrt(P[PI_GRD_AP0] + P[PI_GRD_AP1] * w0);
    float w = grainRough(w0 + P[PI_GR_SFINE] * (1.0f - w0), P[PI_GR_ROUGH]);
    float nl = sqrt(1.0f - w) * nL[i] + sqrt(w) * nF[i];
    /* black-and-white: the green record's grain for all three (worked out once and copied: every input is the same) */
    for (int k = mono ? 1 : 0; k < (mono ? 2 : 3); ++k) {
        float nc = hasColor ? (k == 0 ? nR[i] : (k == 1 ? nG[i] : nB[i])) : 0.0f;
        float n = (nl * (1.0f - sat) + nc * sat) * norm;
        n = n > 0.0f ? n * (1.0f + gb) : n * (1.0f + gd);
        float I = fmax(d[k] - P[PI_GRD_DMIN + k], 0.0f);
        /* charted: the noise is in density already (kd: only the stock's sign), the streaks in stops x the slope */
        float sg = amp * P[PI_GR_CH0 + k] * (chart ? grainChartAt(P, k, I) : 1.0f);
        sa = P[PI_GR_STREAK] * (chart ? fabs(P[PI_GRD_SLOPE + k]) : 1.0f);
        float st = sg * n, ss = 0.0f;
        if (hasStreak) {
            st += sa * sL[i] + sa * 0.5f * sC[i] * (k == 0 ? 1.0f : (k == 2 ? -1.0f : 0.0f));
            ss = sa * (k == 1 ? 1.0f : 1.118034f);
        }
        float kd = chart ? (P[PI_GRD_SLOPE + k] > 0.0f ? 1.0f : -1.0f) : P[PI_GRD_SLOPE + k] * sqrt(grainDensVar(I, dye, P[PI_GRD_F + k], P[PI_GRD_FM + k]) / P[PI_GRD_VGREY + k]);
        float sp = sqrt(sg * (1.0f + gb) * sg * (1.0f + gb) + ss * ss), sm = sqrt(sg * (1.0f + gd) * sg * (1.0f + gd) + ss * ss);
        float a = fabs(kd) * 3.321928095f;
        float shift = -grainShiftLin(a * (kd > 0.0f ? sm : sp), a * (kd > 0.0f ? sp : sm)) / 3.321928095f;
        o[k] = clampf(d[k] + kd * st + shift, 0.0f, 4.5f);
    }
    if (mono) { o[0] = o[1]; o[2] = o[1]; }
    R[i] = o[0]; G[i] = o[1]; B[i] = o[2];
}

/* one work-item per dust particle: x, y, radius, opacity (positive = bright, negative = dark) */
__kernel void k_dust(__global float* R, __global float* G, __global float* B, __global const float* parts,
                     __constant float* P) {
    uint n = (uint)get_global_id(0);
    int x0 = (int)parts[4 * n], y0 = (int)parts[4 * n + 1];
    float rad = parts[4 * n + 2];
    float pv = parts[4 * n + 3];
    int bright = pv > 0.0f;
    int W = (int)P[PI_W], H = (int)P[PI_H];
    float strength = fabs(pv);
    int r = (int)ceil(rad) + 1;
    int ya = y0 - r < 0 ? 0 : y0 - r, yb = y0 + r > H - 1 ? H - 1 : y0 + r;
    int xa = x0 - r < 0 ? 0 : x0 - r, xb = x0 + r > W - 1 ? W - 1 : x0 + r;
    for (int y = ya; y <= yb; ++y)
        for (int x = xa; x <= xb; ++x) {
            float d = sqrt((float)((x - x0) * (x - x0) + (y - y0) * (y - y0)));
            float w = clampf(clampf(1.0f - (d - rad * 0.5f) / (rad * 0.8f + 0.5f), 0.0f, 1.0f) * strength, 0.0f, 1.0f);
            if (w <= 0.0f) continue;
            uint i = (uint)(y * W + x);
            if (bright) { float add = w * 0.18f * 8.0f; R[i] += add; G[i] += add; B[i] += add; }
            else { float m = 1.0f - 0.85f * w; R[i] *= m; G[i] *= m; B[i] *= m; }
        }
}

/* ------------------------------------------------------------------ lab */
__kernel void k_lab(__global float* R, __global float* G, __global float* B, __constant float* P) {
    uint i = (uint)get_global_id(0);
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

/* physical density engine (PhysicalFilm.h): positive scan around the stock's grey density (ref, slope), and its inverse */
static float physScan(float negD, float light, float ref, float slope) {
    return 0.18f * exp2(clampf((negD - ref) / slope - light, -30.0f, 30.0f));
}
static float physScanDensity(float lin, float ref, float slope) {
    return clampf(ref + slope * log2(fmax(lin, 1.0e-9f) / 0.18f), 0.0f, 4.5f);
}

/* ------------------------------------------------------------------ display: Rec.709 display code values -> the Output */
static void dispEncode(float y0, float y1, float y2, __constant float* P, float* e) {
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

/* print films (PhysicalFilm.h physicalViewDensity + physicalPrintDensity, kind PRINT): negative density -> display code */
static void physPrintView(__constant float* P, const float* d, int rev, float* out) {
    float a[3], v[3], t[3];
    if (rev) {
        for (int k = 0; k < 3; ++k) a[k] = d[k] - P[PI_PHY_PDMIN + k];
        for (int k = 0; k < 3; ++k) v[k] = P[PI_PHY_Q + k * 3] * a[0] + P[PI_PHY_Q + k * 3 + 1] * a[1] + P[PI_PHY_Q + k * 3 + 2] * a[2];
        for (int k = 0; k < 3; ++k) v[k] = (v[k] - P[PI_PHY_PEGREY + k]) * P[PI_PHY_PRINT_CONTRAST] + P[PI_PHY_PEGREY + k] + P[PI_PHY_PLIGHT_R + k];
    } else {
        float e[3], pb = P[PI_PHY_PBLEACH];
        for (int k = 0; k < 3; ++k) {
            float pd = P[PI_PHY_TMAT + k * 3] * d[0] + P[PI_PHY_TMAT + k * 3 + 1] * d[1] + P[PI_PHY_TMAT + k * 3 + 2] * d[2];
            float pe = 2.20f - pd * 3.321928095f + P[PI_PHY_PLIGHT_R + k];
            if (P[PI_PHY_FLASH + k] > 0.0f) pe = log2(exp2(pe) + P[PI_PHY_FLASH + k]);
            float pc = (pe - P[PI_PHY_PEGREY + k]) * P[PI_PHY_PRINT_CONTRAST] + P[PI_PHY_PEGREY + k];
            e[k] = physTab(P, PI_PHY_PCURVE + k * 4 * (PHY_PRINT_N - 1), PHY_PRINT_N, P[PI_PHY_PX0], P[PI_PHY_PDX], pc);
        }
        if (pb > 0.0f) {      /* retained silver */
            float silver = pb * 0.35f * fmax(0.0f, (e[0] - P[PI_PHY_PDMIN] + e[1] - P[PI_PHY_PDMIN + 1] + e[2] - P[PI_PHY_PDMIN + 2]) / 3.0f);
            for (int k = 0; k < 3; ++k) e[k] += silver;
        }
        for (int k = 0; k < 3; ++k) a[k] = e[k] - P[PI_PHY_PDMIN + k];
        for (int k = 0; k < 3; ++k) v[k] = P[PI_PHY_Q + k * 3] * a[0] + P[PI_PHY_Q + k * 3 + 1] * a[1] + P[PI_PHY_Q + k * 3 + 2] * a[2];
    }
    for (int k = 0; k < 3; ++k) t[k] = pow(10.0f, -clampf(v[k], -1.0f, 6.0f));
    for (int k = 0; k < 3; ++k) out[k] = pow(fmax(P[PI_PHY_M + k * 3] * t[0] + P[PI_PHY_M + k * 3 + 1] * t[1] + P[PI_PHY_M + k * 3 + 2] * t[2], 0.0f), 1.0f / 2.4f);
}
/* Cineon code values (PhysicalFilm.h physicalCineonCode / lookCineonCode) and the Look-based print film's reference negative */
static float cineonCode(float dFromGrey) { return (467.84f + dFromGrey * 500.0f) * (1.0f / 1023.0f); }
static float lookCineonCode(float lin) {
    float b = 0.010797752f;
    return (685.0f + 300.0f * log10(fmax(lin * (1.0f - b) + b, 1.0e-6f))) * (1.0f / 1023.0f);
}
static float lookRefDensity(float lin) {
    float x = log2(fmax(lin, 1.0e-6f) / 0.18f);
    if (x < 0.0f) return 0.035f + 1.445f / (1.0f + exp(-fmax(x, -18.0f) / 1.38f));   /* toe down to D-min (PhysicalFilm.h) */
    return clampf(0.7575f + 0.261775f * x, 0.0f, 4.5f);
}
/* FilmEngine.h writeOutput: display code -> the Output; scene-linear -> the Output's primaries only; Cineon as it is */
static void outEncode(int kind, float y0, float y1, float y2, __constant float* P, float* e) {
    if (kind == 3) { e[0] = y0; e[1] = y1; e[2] = y2; return; }
    if (kind == 2) {
        e[0] = P[PI_TODISP + 0] * y0 + P[PI_TODISP + 1] * y1 + P[PI_TODISP + 2] * y2;
        e[1] = P[PI_TODISP + 3] * y0 + P[PI_TODISP + 4] * y1 + P[PI_TODISP + 5] * y2;
        e[2] = P[PI_TODISP + 6] * y0 + P[PI_TODISP + 7] * y1 + P[PI_TODISP + 8] * y2;
        return;
    }
    dispEncode(y0, y1, y2, P, e);
}

/* ------------------------------------------------------------------ output (HG / negative / print + display) */
__kernel void k_output(__global const float* R, __global const float* G, __global const float* B,
                       __global const float* A, __global float* dst,
                       __constant float* P) {
    uint i = (uint)get_global_id(0);
    int mode = (int)P[PI_MODE], sp = (int)P[PI_SRC];
    float c0 = R[i], c1 = G[i], c2 = B[i];
    int Wd = (int)P[PI_W], yy = (int)i / Wd, xx = (int)i - yy * Wd;
    size_t o = (size_t)yy * (size_t)(int)P[PI_DST_ROW] + 4 * (size_t)xx;
    dst[o + 3] = A[i];
    if (mode == 3) {
        dst[o] = srcEncode(sp, c0, P); dst[o + 1] = srcEncode(sp, c1, P); dst[o + 2] = srcEncode(sp, c2, P);
        return;
    }
    int phys = P[PI_ENGINE_MODE] > 0.5f;
    if (mode == 1) {
        if (phys) {                                                    /* density -> positive scan */
            c0 = physScan(c0, 0.0f, P[PI_PHY_SREF], P[PI_PHY_SSLOPE]);
            c1 = physScan(c1, 0.0f, P[PI_PHY_SREF + 1], P[PI_PHY_SSLOPE + 1]);
            c2 = physScan(c2, 0.0f, P[PI_PHY_SREF + 2], P[PI_PHY_SSLOPE + 2]);
        }
        dst[o] = lin2di(c0); dst[o + 1] = lin2di(c1); dst[o + 2] = lin2di(c2);
        return;
    }
    if (phys) {          /* PhysicalFilm.h physicalPrintDensity: print film (datasheet), scan, linear, Cineon or reversal projection */
        float cc[3] = {c0, c1, c2}, d[3], out[3];
        int kind = (int)P[PI_OUT_KIND];
        for (int k = 0; k < 3; ++k) d[k] = mode == 2 ? physScanDensity(cc[k], P[PI_PHY_SREF + k], P[PI_PHY_SSLOPE + k]) : cc[k];   /* Print mode: input is the scan */
        if (kind == 1 || kind == 2) {                                  /* scan (display gamma) / scene-linear */
            for (int k = 0; k < 3; ++k) {
                float l = physScan(d[k], P[PI_PHY_PLIGHT_R + k], P[PI_PHY_SREF + k], P[PI_PHY_SSLOPE + k]);
                out[k] = kind == 1 ? pow(fmax(l, 0.0f), 1.0f / 2.4f) : l;
            }
        } else if (kind == 3) {                                        /* Cineon printing density */
            for (int k = 0; k < 3; ++k) {
                float pd = P[PI_PHY_TMAT + k * 3] * d[0] + P[PI_PHY_TMAT + k * 3 + 1] * d[1] + P[PI_PHY_TMAT + k * 3 + 2] * d[2];
                out[k] = cineonCode((P[PI_PHY_REV] > 0.5f ? -1.0f : 1.0f) * (pd - P[PI_PHY_PLIGHT_R + k] * P[PI_PHY_SSLOPE + k] - P[PI_CIN_GREY + k]));   /* a slide's density falls with exposure: the code still rises */
            }
            if (P[PI_PHY_PMONO] > 0.5f) { out[0] = out[1]; out[2] = out[1]; }
        } else {
            physPrintView(P, d, P[PI_PHY_REV] > 0.5f, out);
            if (P[PI_PHY_PMONO] > 0.5f) { out[0] = out[1]; out[2] = out[1]; }      /* black-and-white: neutral */
        }
        float e[3]; outEncode(kind, out[0], out[1], out[2], P, e);
        dst[o] = e[0]; dst[o + 1] = e[1]; dst[o + 2] = e[2]; return;
    }
    {
        int lookOut = (int)P[PI_LOOK_OUT];
        if (lookOut != 0) {                                            /* Look-based: Linear, Cineon Film Log or a print film */
            float out[3], e[3];
            if (lookOut == 3) {
                float d[3] = {lookRefDensity(c0), lookRefDensity(c1), lookRefDensity(c2)};
                physPrintView(P, d, 0, out);
                outEncode(0, out[0], out[1], out[2], P, e);
            } else if (lookOut == 2) {
                outEncode(3, lookCineonCode(c0), lookCineonCode(c1), lookCineonCode(c2), P, e);
            } else {
                outEncode(2, c0, c1, c2, P, e);
            }
            dst[o] = e[0]; dst[o + 1] = e[1]; dst[o + 2] = e[2]; return;
        }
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

/* ------------------------------------------------------------------ camcorder (Mode = Camcorder; see FilmEngine.h)
   Everything between k_camc_down and k_camc_out works on the format's raster (PI_CAMC_W x PI_CAMC_H). */
/* mean light of the raster pixel's area (whole-number weights, like the CPU) */
__kernel void k_camc_down(__global const float* R, __global const float* G, __global const float* B,
                          __global float* oR, __global float* oG, __global float* oB, __constant float* P) {
    uint i = (uint)get_global_id(0);
    int W = (int)P[PI_W], H = (int)P[PI_H], w = (int)P[PI_CAMC_W], h = (int)P[PI_CAMC_H];
    int y = (int)i / w, x = (int)i - y * w;
    int ya = y * H, yb = ya + H, xa = x * W, xb = xa + W;
    float s0 = 0.0f, s1 = 0.0f, s2 = 0.0f;
    for (int j = ya / h; j * h < yb; ++j) {
        int j0 = j * h, j1 = j0 + h;
        float wy = (float)((j1 < yb ? j1 : yb) - (j0 > ya ? j0 : ya)) / (float)H;
        float l0 = 0.0f, l1 = 0.0f, l2 = 0.0f;
        for (int k = xa / w; k * w < xb; ++k) {
            int k0 = k * w, k1 = k0 + w;
            float wx = (float)((k1 < xb ? k1 : xb) - (k0 > xa ? k0 : xa)) / (float)W;
            int q = (P[PI_CAMC_FLIP] > 0.5f ? H - 1 - j : j) * W + k;
            l0 += R[q] * wx; l1 += G[q] * wx; l2 += B[q] * wx;
        }
        s0 += l0 * wy; s1 += l1 * wy; s2 += l2 * wy;
    }
    oR[i] = s0; oG[i] = s1; oB[i] = s2;
}

/* CCD smear of each raster column */
__kernel void k_camc_smear(__global const float* R, __global const float* G, __global const float* B, __global float* sm, __constant float* P) {
    uint x = (uint)get_global_id(0);
    int w = (int)P[PI_CAMC_W], h = (int)P[PI_CAMC_H];
    float c = 0.0f, e = 0.0f;
    for (int y = 0; y < h; ++y) {
        int i = y * w + (int)x;
        float L = 0.2126f * R[i] + 0.7152f * G[i] + 0.0722f * B[i];
        c += clampf((L - 0.85f) / 0.15f, 0.0f, 1.0f); e += clampf(L - 2.0f, 0.0f, 30.0f);
    }
    c /= (float)h; e /= (float)h;
    sm[x] = P[PI_CAMC_SMEAR] * 0.03f * (1.0f - exp(-(0.8f * c * exp(-25.0f * c) + 0.02f * e) / 0.03f));
}

static float camcCurve(float x, float kp, float slope, float nat) {
    x = x > 0.0f ? x : 0.0f;
    float v = nat > 0.5f ? pow(x, 1.0f / 2.4f) : (x < 0.018f ? 4.5f * x : 1.099f * pow(x, 0.45f) - 0.099f);
    if (v > kp) v = kp + slope * (v - kp);
    return v < 1.0f ? v : 1.0f;
}
static float camcStep(float a, float b, float x) { float t = clampf((x - a) / (b - a), 0.0f, 1.0f); return t * t * (3.0f - 2.0f * t); }

/* video tone and colour, then Y'CbCr in place: R = Y', G = Cb, B = Cr */
__kernel void k_camc_video(__global float* R, __global float* G, __global float* B, __global const float* sm, __constant float* P) {
    uint i = (uint)get_global_id(0);
    float s = P[PI_CAMC_SMEAR] > 0.0f ? sm[(int)i % (int)P[PI_CAMC_W]] : 0.0f;
    float kp = P[PI_CAMC_KP], sl = P[PI_CAMC_SLOPE], nat = P[PI_CAMC_NAT], ped = P[PI_CAMC_PED], gate = P[PI_CAMC_GATE];
    float r = camcCurve(R[i] + s, kp, sl, nat), g = camcCurve(G[i] + 0.86f * s, kp, sl, nat), b = camcCurve(B[i] + s, kp, sl, nat);
    float y = 0.2126f * r + 0.7152f * g + 0.0722f * b;
    float cb = (b - y) / 1.8556f, cr = (r - y) / 1.5748f;
    float m = P[PI_CAMC_SAT] * (gate + (1.0f - gate) * camcStep(0.0f, 0.22f, y)) * (1.0f - 0.75f * camcStep(0.88f, 1.0f, y));
    float t = 1.0f - y, u = t * t, hc = P[PI_CAMC_HC], hs = P[PI_CAMC_HS];
    R[i] = ped + (1.0f - ped) * y;
    G[i] = (cb * hc - cr * hs) * m + P[PI_CAMC_CASTB] * u;
    B[i] = (cb * hs + cr * hc) * m + P[PI_CAMC_CASTR] * u;
}

/* sensor noise */
__kernel void k_camc_noise(__global float* Y, __global float* Cb, __global float* Cr,
                           __global const float* nY, __global const float* nCb, __global const float* nCr, __constant float* P) {
    uint i = (uint)get_global_id(0);
    float g = 1.0f - 0.65f * clampf(Y[i], 0.0f, 1.0f), na = P[PI_CAMC_NA], cna = P[PI_CAMC_CNA];
    Y[i] += nY[i] * na * g; Cb[i] += nCb[i] * cna * g; Cr[i] += nCr[i] * cna * g;
}

/* edge enhancement with coring and a limit */
__kernel void k_camc_detail(__global float* Y, __global const float* bl, __constant float* P) {
    uint i = (uint)get_global_id(0);
    float y = Y[i], d = y - bl[i], core = P[PI_CAMC_CORE], lim = P[PI_CAMC_LIM];
    d *= d * d / (d * d + core * core + 1e-12f);
    d *= P[PI_CAMC_DETAIL];
    Y[i] = y + d / sqrt(1.0f + d * d / (lim * lim));
}

/* tape: L holds CAMC_LINE_N floats per line (camcLines) */
static float camcAt(__global const float* p, int row, int w, float x) {
    x = clampf(x, 0.0f, (float)(w - 1));
    int i = (int)x, k = i + 1 < w ? i + 1 : w - 1; float f = x - (float)i;
    return p[row + i] + (p[row + k] - p[row + i]) * f;
}
__kernel void k_camc_tape(__global const float* Y, __global const float* Cb, __global const float* Cr, __global const float* nT,
                          __global const float* L, __global float* oY, __global float* oCb, __global float* oCr, uint seed, __constant float* P) {
    uint i = (uint)get_global_id(0);
    int w = (int)P[PI_CAMC_W], y = (int)i / w, x = (int)i - y * w, l = y * CAMC_LINE_N, yc = y - (int)P[PI_CAMC_DROP];
    int row = y * w, rowc = (yc > 0 ? yc : 0) * w;
    float xs = (float)x - L[l], fx = (float)x;
    float v = camcAt(Y, row, w, xs);
    v += P[PI_CAMC_RING] * (v - camcAt(Y, row, w, xs - 3.0f));
    v += P[PI_CAMC_TNA] * nT[i] + L[l + 4] * gaussHash(seed, i);
    if (fx >= L[l + 1] && fx < L[l + 2]) { float t = 1.0f - (fx - L[l + 1]) / (L[l + 2] - L[l + 1]); v += (L[l + 3] - v) * t; }
    oY[i] = v; oCb[i] = camcAt(Cb, rowc, w, xs - P[PI_CAMC_DELAY]); oCr[i] = camcAt(Cr, rowc, w, xs - P[PI_CAMC_DELAY]);
}

/* block compression, one block of n x n pixels per work-item, in place (FilmEngine.h camcBlock): T = camcTables, tb / tq = where
   the DCT basis and the quantisation steps start */
static float camcQuant(float x) {
    float f = floor(x), t = clampf((x - f - 0.44f) / 0.12f, 0.0f, 1.0f);
    return f + t * t * (3.0f - 2.0f * t);
}
__kernel void k_camc_dct(__global float* a, __global const float* T, int w, int h, int n, int tb, int tq, float qs, float act) {
    int i = (int)get_global_id(0), bw = (w + n - 1) / n;
    int by = (i / bw) * n, bx = (i % bw) * n;
    float t[128], F[64];
    for (int y = 0; y < n; ++y) {
        int row = (by + y < h ? by + y : h - 1) * w;
        for (int u = 0; u < 8; ++u) {
            float s = 0.0f;
            for (int x = 0; x < n; ++x) s += a[row + (bx + x < w ? bx + x : w - 1)] * T[tb + u * n + x];
            t[y * 8 + u] = s;
        }
    }
    float g = 64.0f / (float)(n * n), ac = 0.0f;
    for (int v = 0; v < 8; ++v) for (int u = 0; u < 8; ++u) {
        float s = 0.0f;
        for (int y = 0; y < n; ++y) s += t[y * 8 + u] * T[tb + v * n + y];
        F[v * 8 + u] = s * g;
        if (u + v > 0) ac += fabs(F[v * 8 + u]);
    }
    float k = qs * (1.0f + act * ac / (ac + 1.5f));
    for (int j = 0; j < 64; ++j) { float st = T[tq + j] * k; F[j] = camcQuant(F[j] / st) * st; }
    for (int y = 0; y < n; ++y) for (int u = 0; u < 8; ++u) {
        float s = 0.0f;
        for (int v = 0; v < 8; ++v) s += F[v * 8 + u] * T[tb + v * n + y];
        t[y * 8 + u] = s;
    }
    for (int y = 0; y < n && by + y < h; ++y) for (int x = 0; x < n && bx + x < w; ++x) {
        float s = 0.0f;
        for (int u = 0; u < 8; ++u) s += t[y * 8 + u] * T[tb + u * n + x];
        a[(by + y) * w + bx + x] = s;
    }
}

/* damaged blocks: M holds CAMC_BLOCK_N floats per 16 x 16 block (camcBlocks) */
__kernel void k_camc_broken(__global const float* Y, __global const float* Cb, __global const float* Cr, __global const float* M,
                            __global const float* T, __global float* oY, __global float* oCb, __global float* oCr, __constant float* P) {
    uint i = (uint)get_global_id(0);
    int w = (int)P[PI_CAMC_W], h = (int)P[PI_CAMC_H], y = (int)i / w, x = (int)i - y * w;
    int m = ((y / 16) * ((w + 15) / 16) + x / 16) * CAMC_BLOCK_N;
    int sx = x + (int)M[m], sy = y + (int)M[m + 1];
    sx = sx < 0 ? 0 : (sx > w - 1 ? w - 1 : sx); sy = sy < 0 ? 0 : (sy > h - 1 ? h - 1 : sy);
    int q = sy * w + sx;
    oY[i] = Y[q] + M[m + 2] + M[m + 7] * T[(int)M[m + 5] * 8 + (x & 7)] * T[(int)M[m + 6] * 8 + (y & 7)];
    oCb[i] = Cb[q] + M[m + 3]; oCr[i] = Cr[q] + M[m + 4];
}

/* the player: line doubling, scaling up to the frame (Catmull-Rom), back to R'G'B' and the Output */
static void camcCubic(float t, float* w) {
    float t2 = t * t, t3 = t2 * t;
    w[0] = -0.5f * t + t2 - 0.5f * t3; w[1] = 1.0f - 2.5f * t2 + 1.5f * t3; w[2] = 0.5f * t + 2.0f * t2 - 1.5f * t3; w[3] = -0.5f * t2 + 0.5f * t3;
}
__kernel void k_camc_out(__global const float* Y, __global const float* Cb, __global const float* Cr,
                         __global const float* A, __global float* dst, __constant float* P) {
    uint i = (uint)get_global_id(0);
    int Wd = (int)P[PI_W], Hd = (int)P[PI_H], yy = (int)i / Wd, xx = (int)i - yy * Wd;
    int w = (int)P[PI_CAMC_W], h = (int)P[PI_CAMC_H];
    size_t o = (size_t)yy * (size_t)(int)P[PI_DST_ROW] + 4 * (size_t)xx;
    float sx = ((float)xx + 0.5f) * (float)w / (float)Wd - 0.5f, sy = ((float)(P[PI_CAMC_FLIP] > 0.5f ? Hd - 1 - yy : yy) + 0.5f) * (float)h / (float)Hd - 0.5f;
    float fx = floor(sx), fy = floor(sy), wx[4], wy[4], scan = P[PI_CAMC_SCAN];
    camcCubic(sx - fx, wx); camcCubic(sy - fy, wy);
    float y = 0.0f, cb = 0.0f, cr = 0.0f;
    for (int k = 0; k < 4; ++k) {
        int r = (int)fy - 1 + k;
        r = r < 0 ? 0 : (r > h - 1 ? h - 1 : r);
        int up = r > 0 ? w : 0;
        float s1 = (r & 1) ? scan : 0.0f, s0 = 1.0f - s1;
        float a = 0.0f, b = 0.0f, c = 0.0f;
        for (int j = 0; j < 4; ++j) {
            int q = (int)fx - 1 + j;
            q = r * w + (q < 0 ? 0 : (q > w - 1 ? w - 1 : q));
            a += (Y[q] * s0 + Y[q - up] * s1) * wx[j]; b += (Cb[q] * s0 + Cb[q - up] * s1) * wx[j]; c += (Cr[q] * s0 + Cr[q - up] * s1) * wx[j];
        }
        y += a * wy[k]; cb += b * wy[k]; cr += c * wy[k];
    }
    float r = y + 1.5748f * cr, b = y + 1.8556f * cb, g = (y - 0.2126f * r - 0.0722f * b) / 0.7152f;
    float e[3];
    dispEncode(clampf(r, 0.0f, 1.0f), clampf(g, 0.0f, 1.0f), clampf(b, 0.0f, 1.0f), P, e);
    dst[o] = e[0]; dst[o + 1] = e[1]; dst[o + 2] = e[2]; dst[o + 3] = A[i];
}

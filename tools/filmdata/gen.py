"""CoGem Pro - turns the digitized datasheet curves (data/*.json) into the engine's tables: src/FilmProfiles.h.

Usage: python3 -I gen.py            (writes ../../src/FilmProfiles.h and prints a report)

Per measured negative / reversal stock:
  curve[3][N]  density per channel (R, G, B) at log2 exposure relative to the 18 % grey, from the characteristic curves.
               Beyond the measured range: flat toe; the shoulder continues with its end slope fading over one stop.
  expMat[9]    working Rec.709 scene-linear -> per-layer exposure (rows sum to 1, so neutrals stay neutral). Fitted from the
               spectral sensitivities: ColorChecker 24 reflectances under the stock's balance illuminant, scene colour as a
               camera white-balanced to that light would record it (Bradford to D65), layer exposure = integral of
               illuminant x reflectance x sensitivity; least squares in log exposure.
  printMat[P][9]  per print film P: negative density (Status M, as charted) -> printing density of the print film (rows: print layers B, G, R
               read by the print's blue / green / red sensitive layers). Diagonal 1 (Status M is taken as the printing-density
               scale on the neutral); off-diagonal: the unwanted absorptions of the negative dyes that the coloured-coupler mask
               does not cancel (yellow dye in the green / red printing bands, magenta dye in the red band), each as the
               printing-band average of the dye's spectral density relative to its own band's. Printing band = printer lamp
               (3200 K) x print layer sensitivity.
  viewMat[9], viewRgb[9]   reversal stocks only: as the print's, from the stock's own dye spectra (peak-normalized).
  mtf[3][4]    per layer R, G, B: {a, g, k, s} in micrometres on the film, fitted (log response, least squares) to the sheet's
               MTF chart (data/mtf.json, mtf.py): M(f) = S(f) (1 + k (1 - A(f))); per-layer charts jointly, through the
               stock's interimage (layers inhibiting each other, after the scatter; see interimage, mtf_layers). S = 1 / (1 + (2 pi a f)^2) exp(-2 pi^2 g^2 f^2):
               light scatter in the emulsion (an exponential line spread of length a, the classic turbid-layer form, times a
               gaussian g), acting on the layer's exposure; 1 + k (1 - A), A = exp(-2 pi^2 s^2 f^2): the adjacency (edge)
               effect of development, acting on the developed density: d + k (d - blur_s(d)) - responses above 100 % at low
               frequencies. Bounds: k <= 1, 10 <= s <= 150 um. A chart with one (visual) curve gives all three layers.
  specRgb[kSpecN][3], specSens[kSpecN][3], rootPoly[3][6]   the Exposure Model menu's Spectral and Root-polynomial
               models (see "exposure models" below; the report compares them with expMat on real reflectances).
Print films (stocks.py PRINTS, in the engine's order; 2383 first, its sensitivities also give printMat):
  curve[3][NP] END per channel at log2 printer exposure (lux-seconds, absolute; the engine times it per stock).
  viewMat[9], viewRgb[9]   END above D-min -> Rec.709 linear: rgb = viewRgb . 10^-(viewMat . END), fitted (CIELAB least
               squares) to the exact projection of the dye spectra (normalized to a visual neutral of 1.0) under D65 (the
               projector's white is shown as the display's white) through the CIE 1931 observer. See view_fit().
"""
import json
import os
import re
import sys

import numpy as np
import colour
from scipy.optimize import least_squares

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
ROOT = os.path.normpath(os.path.join(HERE, "..", ".."))
LOG2_10 = 3.321928094887362

NEG_X0, NEG_DX, NEG_N = -10.0, 0.25, 89          # stops relative to grey: -10 .. +12
PR_X0, PR_DX, PR_N = -4.0, 0.25, 73               # log2 lux-seconds: -4 .. +14

WL = np.arange(360.0, 781.0, 1.0)
SHAPE = colour.SpectralShape(360, 780, 1)
CMF = colour.MSDS_CMFS["CIE 1931 2 Degree Standard Observer"].copy().align(SHAPE).values
D65 = colour.SDS_ILLUMINANTS["D65"].copy().align(SHAPE).values
XYZ_TO_709 = colour.models.RGB_COLOURSPACE_BT709.matrix_XYZ_to_RGB


def illuminant(name):
    if name.startswith("BB"):
        return colour.sd_blackbody(float(name[2:]), SHAPE).values
    return colour.SDS_ILLUMINANTS[name].copy().align(SHAPE).values


def load(sid):
    with open(os.path.join(HERE, "data", sid + ".json")) as f:
        return json.load(f)


def on_grid(curve, fill_lo=0.0, fill_hi=0.0):
    c = np.asarray(curve, float)
    return np.interp(WL, c[:, 0], c[:, 1], left=fill_lo, right=fill_hi)


def smooth(v, k=5):
    """Median then a short box filter (raster-digitized curves carry a pixel of jitter at line crossings)."""
    if k <= 1:
        return v
    pad = np.pad(v, k // 2, mode="edge")
    med = np.array([np.median(pad[i:i + k]) for i in range(len(v))])
    pad = np.pad(med, 1, mode="edge")
    return (pad[:-2] + pad[1:-1] + pad[2:]) / 3.0


# --------------------------------------------------------------------------------------------------- curve tables
def table(curve, x0, dx, n, fade=1.0, direction=+1):
    """Samples a characteristic curve (x, D) on the engine grid; flat beyond the toe end, the shoulder end's slope fading
    (exponentially, over 'fade' stops) beyond it. direction -1: reversal (density falls with exposure)."""
    c = np.asarray(curve, float)
    c = c[np.argsort(c[:, 0])]
    xs = x0 + dx * np.arange(n)
    y = np.interp(xs, c[:, 0], c[:, 1])
    lo_x, hi_x = c[0, 0], c[-1, 0]
    span = min(1.0, 0.25 * (hi_x - lo_x))
    sel = c[:, 0] >= hi_x - span
    s_hi = np.polyfit(c[sel, 0], c[sel, 1], 1)[0] if sel.sum() >= 2 else 0.0
    if direction > 0:
        s_hi = max(s_hi, 0.0)
    else:
        s_hi = min(s_hi, 0.0)
    hi = xs > hi_x
    y[hi] = c[-1, 1] + s_hi * fade * (1.0 - np.exp(-(xs[hi] - hi_x) / fade))
    y[xs < lo_x] = c[0, 1]
    return y


# --------------------------------------------------------------------------------------------------- spectral fits
def layer_sens(src):
    """Linear spectral sensitivity per layer (R, G, B) on WL; zero outside the charted range."""
    out = {}
    for k in "RGB":
        c = np.asarray(src["sens"][k], float)
        v = np.interp(WL, c[:, 0], c[:, 1], left=-np.inf, right=-np.inf)
        out[k] = np.where(np.isfinite(v), 10.0 ** v, 0.0)
    return out


def scene_rgb(refl, illum):
    """Rec.709 linear of reflectances under illum, as a camera white-balanced to illum records it (Bradford to D65)."""
    XYZ = (refl * illum) @ CMF
    W = illum @ CMF
    XYZ = XYZ / W[1]
    Wn = W / W[1]
    wD65 = (D65 @ CMF) / (D65 @ CMF)[1]
    M = colour.adaptation.matrix_chromatic_adaptation_VonKries(Wn, wD65, transform="Bradford")
    return (XYZ @ M.T) @ XYZ_TO_709.T


def checker():
    sds = colour.characterisation.SDS_COLOURCHECKERS["BabelColor Average"]
    return np.array([sd.copy().align(SHAPE, extrapolator_kwargs={"method": "Constant"}).values for sd in sds.values()])


def fit_expmat(sens, illum):
    """3x3, rows sum to 1, from scene Rec.709 to relative layer exposure; least squares on log exposure (ColorChecker 24)."""
    R = checker()
    rgb = scene_rgb(R, illum)
    S = np.column_stack([sens[k] for k in "RGB"])
    e = (R * illum) @ S
    e = e / (illum @ S)                         # a perfect white exposes every layer to 1
    w = np.ones(len(R)); w[18:] = 3.0           # the grey row: neutrals matter most
    def resid(p):
        M = np.zeros((3, 3))
        for r in range(3):
            M[r, :2] = p[2 * r:2 * r + 2]; M[r, 2] = 1.0 - p[2 * r] - p[2 * r + 1]
        pe = np.maximum(rgb @ M.T, 1e-4)
        return ((np.log2(pe) - np.log2(np.maximum(e, 1e-4))) * w[:, None]).ravel()
    p0 = np.array([1, 0, 0, 1, 0, 0], float)
    r = least_squares(resid, p0)
    M = np.zeros((3, 3))
    for i in range(3):
        M[i, :2] = r.x[2 * i:2 * i + 2]; M[i, 2] = 1.0 - r.x[2 * i] - r.x[2 * i + 1]
    err = np.abs(resid(r.x).reshape(-1, 3) / w[:, None])
    return M, float(err.mean()), float(err.max())


# --------------------------------------------------------------------------------------------------- exposure models
# Three ways from the working Rec.709 scene-linear pixel to the layer exposures (Physical Film Engine > Exposure Model):
#   Matrix           expMat (fit_expmat), linear.
#   Spectral         each pixel's colour is given a smooth reflectance spectrum, the sigmoid of a quadratic in wavelength,
#                    S(l) = 1/2 + x / (2 sqrt(1 + x^2)), x = c0 t^2 + c1 t + c2, t = (l - 360 nm) / 370 nm (the form of
#                    Jakob and Hanika, "A Low-Dimensional Function Space for Efficient Spectral Upsampling", 2019; own
#                    implementation). c0..c2 are solved per pixel (Newton, PhysicalFilm.h physicalSpectralExposure) so that
#                    the spectrum reproduces the pixel's colour exactly (specRgb . S = rgb, the colour as a camera
#                    white-balanced to the stock's light sees it: scene_rgb), then integrated against the layers'
#                    sensitivities (specSens . S). Flat spectra (neutrals) expose every layer equally.
#   Root-polynomial  e = R . (r, g, b, sqrt(rg), sqrt(gb), sqrt(rb)) (Finlayson et al.'s root-polynomial colour correction:
#                    exposure-invariant, rows sum to 1 so neutrals stay neutral), fitted in log exposure to real reflectances
#                    (ColorChecker 24, CIE 13.3 and CIE 224 test colour samples, NIST CQS samples).
# The report compares them per stock against the true layer exposures of reflectances left out of the fit (leave one set
# out).
SPEC_L0, SPEC_DL, SPEC_N = 360.0, 10.0, 38           # 360 .. 730 nm (sensitivities and the observer beyond: on the end samples)
SPEC_LAM = SPEC_L0 + SPEC_DL * np.arange(SPEC_N)


def spec_bins():
    """Integration weights of the 1 nm grid (WL) onto SPEC_LAM: the exact integral of a spectrum linearly interpolated
    between the samples (triangle weights); everything beyond the ends goes to the end samples."""
    W = np.zeros((SPEC_N, len(WL)))
    for i, l in enumerate(SPEC_LAM):
        w = np.maximum(0.0, 1.0 - np.abs(WL - l) / SPEC_DL)
        if i == 0:
            w[WL < l] = 1.0
        if i == SPEC_N - 1:
            w[WL > l] = 1.0
        W[i] = w
    return W


def bradford_to_d65(illum):
    W = illum @ CMF
    Wn = W / W[1]
    wD65 = (D65 @ CMF) / (D65 @ CMF)[1]
    return colour.adaptation.matrix_chromatic_adaptation_VonKries(Wn, wD65, transform="Bradford")


def spec_weights(sens, illum):
    """specRgb (SPEC_N x 3): spectrum samples -> the Rec.709 colour scene_rgb gives it; specSens (SPEC_N x 3): -> relative
    layer exposure. Each column sums to 1: a flat spectrum is white, and exposes every layer to 1."""
    Wb = spec_bins()
    M = bradford_to_d65(illum)
    A = Wb @ (((illum[:, None] * CMF) @ M.T) @ XYZ_TO_709.T)
    B = Wb @ (illum[:, None] * np.column_stack([sens[k] for k in "RGB"]))
    return A / A.sum(0), B / B.sum(0)


def spec_sigmoid(x):
    return 0.5 + 0.5 * x / np.sqrt(1.0 + x * x)


def spec_solve(A, tgt, iters=40):
    """Coefficients c (n x 3) of the sigmoid-quadratic spectra with A . S = tgt (rows: colours, max channel 0.5), damped
    Newton from the flat spectrum (the engine's solver, in double precision and without its iteration limit)."""
    t = (SPEC_LAM - SPEC_L0) / (SPEC_LAM[-1] - SPEC_L0)
    T = np.stack([t * t, t, np.ones_like(t)], 1)
    c = np.zeros((len(tgt), 3))
    for _ in range(iters):
        x = c @ T.T
        q = 1.0 / np.sqrt(1.0 + x * x)
        r = spec_sigmoid(x) @ A - tgt
        J = np.einsum('nk,kj,ki->nji', 0.5 * q ** 3, A, T)
        d = np.linalg.solve(J, r[..., None])[..., 0]
        d *= np.minimum(1.0, 10.0 / np.maximum(np.abs(d).max(1, keepdims=True), 1e-12))
        c -= d
    return spec_sigmoid(c @ T.T)


def spec_exposure(A, B, E, rgb):
    """The engine's Spectral exposure (physicalSpectralExposure) of Rec.709 colours, in double precision."""
    m = np.maximum(rgb.max(1, keepdims=True), 1e-12)
    tgt = rgb * (0.5 / m)
    S = spec_solve(A, tgt)
    return 2.0 * m * (S @ B - (S @ A - tgt) @ E.T)


def reflectance_sets():
    """Real reflectances for the root-polynomial fit and the exposure-model comparison."""
    def arr(sds):
        return np.array([sd.copy().align(SHAPE, extrapolator_kwargs={"method": "Constant"}).values for sd in sds.values()])
    q = colour.quality.datasets
    return {"ColorChecker": checker(), "CIE 13.3 TCS": arr(q.SDS_TCS["CIE 1995"]), "NIST CQS 9.0": arr(q.SDS_VS["NIST CQS 9.0"]),
            "CIE 224 TCS": arr(q.SDS_TCS["CIE 2024"])}


def root_feats(rgb):
    r, g, b = np.maximum(rgb, 0.0).T
    return np.column_stack([rgb, np.sqrt(r * g), np.sqrt(g * b), np.sqrt(r * b)])


def fit_rootpoly(rgb, e):
    """3 x 6 root-polynomial, rows summing to 1, least squares in log exposure."""
    F = root_feats(rgb)
    def full(p):
        R = p.reshape(3, 6).copy()
        R[:, 2] = 1.0 - R[:, [0, 1, 3, 4, 5]].sum(1)
        return R
    def resid(p):
        return (np.log2(np.maximum(F @ full(p).T, 1e-4)) - np.log2(np.maximum(e, 1e-4))).ravel()
    p0 = np.hstack([np.eye(3), np.zeros((3, 3))]).ravel()
    return full(least_squares(resid, p0).x)


def exposure_models(sens, illum, E):
    """specRgb, specSens, root-polynomial (fitted on all reflectance sets) and a report line: mean |log2| error of each
    model against the true layer exposures, each set predicted by a root-polynomial fitted without it."""
    A, B = spec_weights(sens, illum)
    S = np.column_stack([sens[k] for k in "RGB"])
    data = {}
    for k, R in reflectance_sets().items():
        data[k] = (scene_rgb(R, illum), (R * illum) @ S / (illum @ S))
    err = lambda p, t: float(np.abs(np.log2(np.maximum(p, 1e-4) / np.maximum(t, 1e-4))).mean())
    tot = np.zeros(3)
    for k, (rgb, e) in data.items():
        others = [kk for kk in data if kk != k]
        Rk = fit_rootpoly(np.vstack([data[kk][0] for kk in others]), np.vstack([data[kk][1] for kk in others]))
        tot += (err(rgb @ E.T, e), err(spec_exposure(A, B, E, rgb), e), err(root_feats(rgb) @ Rk.T, e))
    Rall = fit_rootpoly(np.vstack([d[0] for d in data.values()]), np.vstack([d[1] for d in data.values()]))
    rep = "exposure models, mean log2 error on held-out reflectances: matrix %.3f spectral %.3f root-polynomial %.3f" % tuple(tot / len(data))
    return A, B, Rall, tot / len(data), rep


def neg_dyes(src):
    """Peak-normalized single-dye spectra Y, M, C of a negative stock (keyed by peak wavelength when charted unnamed)."""
    d = src.get("dyes", {})
    named = {k: d[k] for k in ("Y", "M", "C") if k in d}
    for k, v in d.items():
        if k.startswith("D") and k[1:].isdigit():
            v = np.asarray(v, float); pk = v[np.argmax(v[:, 1]), 0]
            named["Y" if pk < 500 else ("M" if pk < 600 else "C")] = v.tolist()
    if len(named) < 3:
        return None
    out = {}
    for k, v in named.items():
        g = on_grid(v)
        out[k] = np.maximum(g, 0.0) / g.max()
    return out


def print_mat(dyes, print_sens, lamp):
    """See the module notes. dyes: Y / M / C spectra; print_sens: R / G / B layer sensitivities (linear)."""
    T = np.eye(3)
    if dyes is None:
        return T
    band = {k: lamp * print_sens[k] for k in "RGB"}
    avg = lambda dye, k: float((band[k] * dye).sum() / band[k].sum())
    own = {"R": avg(dyes["C"], "R"), "G": avg(dyes["M"], "G"), "B": avg(dyes["Y"], "B")}
    idx = {"R": 0, "G": 1, "B": 2}
    dye_of = {"R": "C", "G": "M", "B": "Y"}
    for k, c in (("G", "B"), ("R", "B"), ("R", "G")):    # print layer k, negative channel c (Y -> G, Y -> R, M -> R)
        T[idx[k], idx[c]] = avg(dyes[dye_of[c]], k) / own[k]
    return T


def _lab709(rgb):
    xyz = colour.RGB_to_XYZ(np.maximum(rgb, 1e-7), colour.RGB_COLOURSPACES["ITU-R BT.709"], apply_cctf_decoding=False)
    return colour.XYZ_to_Lab(xyz)


def view_fit(dyes, illum, amax=3.0, seed=1):
    """Dye amounts a (R, G, B channel's dye: C, M, Y; 0 = clear base) -> Rec.709 linear, as
        rgb = M . 10^(-Q . a)        (M: rows sum to 1, so the base is white)
    fitted (least squares in CIELAB) to the exact result: the projected spectrum illum x 10^-(sum a_j eps_j) through the CIE
    1931 observer. A per-dye linearization alone is far off (the dyes' density varies across each band); the fit keeps the
    runtime model to two 3x3 matrices. Returns Q, M and the fit's CIEDE2000 error (mean, 95th percentile)."""
    eps = np.stack([dyes["C"], dyes["M"], dyes["Y"]])
    white = (illum @ CMF) @ XYZ_TO_709.T
    rng = np.random.default_rng(seed)
    A = np.concatenate([rng.uniform(0, amax, (3000, 3)), np.repeat(np.linspace(0, amax, 31)[:, None], 3, 1)])
    ref = ((illum * 10.0 ** (-(A @ eps))) @ CMF) @ XYZ_TO_709.T / white
    ok = (ref > 1e-4).all(1)
    A, ref = A[ok], ref[ok]
    Lref = _lab709(ref)

    def model(p, a):
        Q = p[:9].reshape(3, 3)
        M = p[9:].reshape(3, 2); M = np.column_stack([M, 1 - M.sum(1)])
        return (10.0 ** (-(a @ Q.T))) @ M.T, Q, M

    r = least_squares(lambda p: (_lab709(model(p, A)[0]) - Lref).ravel(),
                      np.concatenate([np.eye(3).ravel(), [1, 0, 0, 1, 0, 0]]), max_nfev=600)
    rgb, Q, M = model(r.x, A)
    dE = colour.delta_E(_lab709(rgb), Lref, method="CIE 2000")
    return Q, M, float(dE.mean()), float(np.percentile(dE, 95))


DIR_DIFFUSION_UM = 25.0       # how far the inhibitor spreads (gaussian sigma, um on the film): ParamTable physicalDirSize default


def interimage(curves, st, m, sign):
    """Interimage (DIR couplers between layers), first order: where a layer develops more than it would on a neutral of the
    same mean log exposure s^ (U_j(st_j) - U_j(s^): its excess density, from the charted curve; zero on neutrals, small in
    its toe and shoulder) its inhibitor holds back the other two layers: st_c' = st_c - sign m sum_{j != c} (U_j(st_j) -
    U_j(s^)). m: stops per unit density (sign -1 for reversal, whose curves fall: there the first developer's silver, which
    rises with exposure, releases it). Same as PhysicalFilm.h physicalNegCurves without the diffusion."""
    xs = NEG_X0 + NEG_DX * np.arange(NEG_N)
    sh = st.mean(1)
    F = np.stack([np.interp(st[:, c], xs, curves[c]) - np.interp(sh, xs, curves[c]) for c in range(3)], 1)
    return st - sign * m * (F.sum(1, keepdims=True) - F)


def fit_interimage(curves, E, sign):
    """Interimage strength m (see interimage()), so that the negative keeps, on average over the ColorChecker's 18 colour
    patches, the chroma it would have without the layers' spectral overlap (density chroma with E vs with the identity).
    Datasheets chart neutral exposures only; interimage (DIR) effects, which films use to offset the overlap, are not
    published - the strength is the model's estimate, the inhibition matrix uniform (no published layer-to-layer split)."""
    R = checker()
    rgb = np.maximum(scene_rgb(R, illuminant("D65")), 1e-6)    # the patches as a D65-balanced camera sees them
    xs = NEG_X0 + NEG_DX * np.arange(NEG_N)
    dmin = np.array([c.min() for c in curves])

    def neg(st):
        return np.stack([np.interp(st[:, c], xs, curves[c]) for c in range(3)], 1)

    def chroma(D):
        I = D - dmin
        return np.linalg.norm(I - I.mean(1, keepdims=True), axis=1)[:18]

    st0 = np.log2(rgb / 0.18)
    target = chroma(neg(st0))
    stE = np.log2(np.maximum(rgb @ E.T, 1e-6) / 0.18)

    def ratio(m):
        return float((chroma(neg(interimage(curves, stE, m, sign))) / np.maximum(target, 1e-6)).mean())

    lo, hi = 0.0, 20.0
    if ratio(lo) >= 1.0:
        return 0.0, ratio(0.0)
    for _ in range(50):
        mid = 0.5 * (lo + hi)
        if ratio(mid) < 1.0:
            lo = mid
        else:
            hi = mid
    return 0.5 * (lo + hi), ratio(0.0)


def interimage_small(curves, m, sign):
    """small-signal form of interimage() around the grey: st_c' = st_c - m sum_{j != c} g_j (st_j - mean st), g_j = the
    layer's curve slope at the grey (density per stop, sign applied). Returns (m, g) for mtf_layers."""
    xs = NEG_X0 + NEG_DX * np.arange(NEG_N)
    g = [sign * (np.interp(0.25, xs, c) - np.interp(-0.25, xs, c)) / 0.5 for c in curves]
    return float(m), np.array(g)


GREY_CODE = 0.462                                 # kPhysGreyCode (PhysicalFilm.h)


def reversal_speed(curves, V, VM):
    """A reversal stock is projected balanced on its grey (the grey at the display's grey code); its clear base then shows
    Q . (D_grey - D-min) of display density above the grey. Where that is more than the display's grey sits below its white,
    the projected base would be brighter than the display's white (Rec.709 through viewRgb above 1): the grey is placed that
    much later (more exposure, in stops: the stock's 'speed'), so the base lands on the display's white. 0 where the base
    already fits (Velvia 100)."""
    xs = NEG_X0 + NEG_DX * np.arange(NEG_N)
    dmin = np.array([c.min() for c in curves])
    g = -np.log10(GREY_CODE ** 2.4)
    over = lambda x: float((VM @ 10.0 ** -(g - V @ (np.array([np.interp(x, xs, c) for c in curves]) - dmin))).max()) - 1.0
    if over(0.0) <= 0.0:
        return 0.0
    lo, hi = 0.0, 6.0
    for _ in range(60):
        m = 0.5 * (lo + hi)
        if over(m) > 0.0:
            lo = m
        else:
            hi = m
    return hi


# --------------------------------------------------------------------------------------------------- stocks
MTF_A_MAX, MTF_G_MAX, MTF_K_MAX, MTF_S_MIN, MTF_S_MAX = 15.0, 15.0, 1.0, 10.0, 150.0


def mtf_scatter(p, f):
    a, g = p[0], p[1]
    return np.exp(-2.0 * np.pi ** 2 * (g * 1e-3) ** 2 * f ** 2) / (1.0 + (2.0 * np.pi * a * 1e-3 * f) ** 2)


def mtf_adjacency(p, f):
    return 1.0 + p[2] * (1.0 - np.exp(-2.0 * np.pi ** 2 * (p[3] * 1e-3) ** 2 * f ** 2))


def mtf_layers(P, f, ii):
    """the three layers' responses at f as the engine makes them: scatter on each layer's exposure, then the interimage
    (ii = (m, g): interimage_small; None: none) on the log exposures, its inhibitor spread over DIR_DIFFUSION_UM (small
    signals: S_c - m B(f) sum_{j != c} g_j (S_j - mean S)), then each layer's adjacency effect on its density"""
    S = [mtf_scatter(P[c], f) for c in range(3)]
    if ii is None:
        return [S[c] * mtf_adjacency(P[c], f) for c in range(3)]
    m, g = ii
    mS = (S[0] + S[1] + S[2]) / 3.0
    Bf = np.exp(-2.0 * np.pi ** 2 * (DIR_DIFFUSION_UM * 1e-3) ** 2 * f ** 2)
    X = [g[j] * (S[j] - mS) for j in range(3)]
    tot = X[0] + X[1] + X[2]
    return [(S[c] - m * Bf * (tot - X[c])) * mtf_adjacency(P[c], f) for c in range(3)]


def fit_mtf(curves, ii=None):
    """per layer (a, g, k, s) in um, fitted to the charted curves (c/mm, %) of one stock: a list of three (R, G, B: jointly,
    through the stock's interimage, which mixes the layers' scatter) or of one (a single curve: all layers alike, no mixing).
    Returns the parameters and each curve's rms / max error (log10 response)."""
    cs = [np.asarray(c, float) for c in curves]
    lo, hi = [0.0, 0.0, 0.0, MTF_S_MIN], [MTF_A_MAX, MTF_G_MAX, MTF_K_MAX, MTF_S_MAX]
    n = len(cs)
    def unpack(x):
        return [x[4 * c:4 * c + 4] for c in range(n)] if n == 3 else [x[0:4]] * 3
    def res(x):
        P = unpack(x)
        out = []
        for c in range(n):
            f, r = cs[c][:, 0], cs[c][:, 1] / 100.0
            M = mtf_layers(P, f, ii)[c] if n == 3 else mtf_scatter(P[0], f) * mtf_adjacency(P[0], f)
            out.append(np.log10(np.maximum(M, 1e-4)) - np.log10(r))
        return np.concatenate(out)
    best = None
    for s0 in (12.0, 30.0, 80.0):
        for k0 in (0.05, 0.3):
            for g0 in (0.5, 4.0):
                o = least_squares(res, [3.0, g0, k0, s0] * n, bounds=(lo * n, hi * n))
                if best is None or o.cost < best.cost:
                    best = o
    P = unpack(best.x)
    errs, k = [], 0
    for c in range(n):
        e = best.fun[k:k + len(cs[c])]; k += len(cs[c])
        errs.append((float(np.sqrt(np.mean(e ** 2))), float(np.abs(e).max())))
    return [np.array(p) for p in P], errs


def stock_mtf(st, mono, ii, report):
    """per layer R, G, B: (a, g, k, s); from the stock's own chart or the one named by mtf_from"""
    with open(os.path.join(HERE, "data", "mtf.json")) as fh:
        charts = json.load(fh)
    src = st.get("mtf_from", st["data"])
    if src not in charts:
        raise SystemExit("%s: no MTF chart for %s (add it to mtf.py or give mtf_from)" % (st["name"], src))
    cur = charts[src]["curves"]
    if "N" in cur:
        names = ["N"]
    elif mono:                                   # a dye-image black-and-white (XP2) borrowing a colour sheet: its green layer
        names = ["G"]
    else:
        names = ["R", "G", "B"]
    P, errs = fit_mtf([cur[k] for k in names], None if len(names) == 1 else ii)
    report.append("%-24s MTF from %s%s%s: " % (st["name"], src, "" if src == st["data"] else " (borrowed)",
                                                 " (interimage %.3f)" % ii[0] if len(names) == 3 and ii else "") + "  ".join(
        "%s a %.2f g %.2f k %.3f s %.1f um (rms %.3f max %.3f)" % (k, *P[c if len(names) == 3 else 0], *errs[c if len(names) == 3 else 0])
        for c, k in enumerate(names)))
    return np.array(P)


def lorentz_mix():
    """1 / (1 + x^2) (x = 2 pi a f) as w exp(-(c1 x)^2 / 2) + (1 - w) exp(-(c2 x)^2 / 2): the engine blurs the exponential
    line spread as two gaussians of sigma c1 a and c2 a (fitted for x <= 2.5, where the response is above 14 %)"""
    x = np.linspace(0.0, 2.5, 251)
    L = 1.0 / (1.0 + x ** 2)
    m = lambda p: p[0] * np.exp(-0.5 * (p[1] * x) ** 2) + (1.0 - p[0]) * np.exp(-0.5 * (p[2] * x) ** 2)
    o = least_squares(lambda p: m(p) - L, [0.5, 0.7, 1.9], bounds=([0.0, 0.0, 0.0], [1.0, 10.0, 10.0]))
    return o.x, float(np.abs(m(o.x) - L).max())


def stock_index():
    src = open(os.path.join(ROOT, "src", "FilmEngine.h")).read()
    body = src[src.index("static const Stock kStocks[] = {"):src.index("static const int kNumStocks")]
    return {m.group(1): i for i, m in enumerate(re.finditer(r'^\s*\{"([^"]+)"', body, re.M))}


def cfloat(x):
    if abs(x) < 1e-9:
        return "0.0f"
    t = "%.6g" % x
    if "." not in t and "e" not in t:
        t += ".0"
    return t + "f"


def fmt(v):
    return "{" + ", ".join(cfloat(float(x)) for x in np.ravel(v)) + "}"


def main():
    from stocks import STOCKS, PRINTS
    idx = stock_index()
    lines, report = [], []
    prints = []
    for pid, pr in PRINTS.items():               # menu order (the engine's print index): never reorder, append new ones
        p_src = load(pr["data"])
        d_src = load(pr["dyes_from"]) if "dyes_from" in pr else p_src
        s_src = load(pr["sens_from"]) if "sens_from" in pr else p_src
        p_dyes = {k: np.maximum(smooth(on_grid(d_src["dyes"][k])), 0.0) for k in ("Y", "M", "C")}
        if pr.get("status_a"):                   # Status A curves read each dye near its peak: peak-normalized dye amounts
            p_dyes = {k: v / max(v.max(), 1e-6) for k, v in p_dyes.items()}
        Qp, Mp, de_m, de_p = view_fit(p_dyes, illuminant(pr.get("view", "D65")))
        p_curves = []
        for k in "RGB":
            c = np.asarray(p_src["char"][k], float).copy(); c[:, 0] *= LOG2_10
            p_curves.append(table(c, PR_X0, PR_DX, PR_N, fade=0.5))
        prints.append(dict(id=pid, name=p_src["name"], sens=layer_sens(s_src), lamp=illuminant(pr.get("lamp", "BB3200")),
                           curves=p_curves, Q=Qp, M=Mp))
        report.append("%s view: Q %s M %s, fit CIEDE2000 mean %.2f p95 %.2f" % (pid, np.round(Qp, 4).tolist(), np.round(Mp, 4).tolist(), de_m, de_p))
    generic = {}
    entries, emap = [], {}
    model_err = []
    for st in STOCKS:
        base = load(st["data"])
        if st["name"] not in idx:
            raise SystemExit("unknown stock name %s" % st["name"])
        rev = st.get("reversal", False)
        mono = st.get("mono", False)
        chans = ["N", "N", "N"] if mono else ["R", "G", "B"]
        curves = [table(base["char"][k], NEG_X0, NEG_DX, NEG_N, direction=-1 if rev else 1) for k in chans]
        illum = illuminant(st["illuminant"])
        sbase = load(st["sens_from"]) if "sens_from" in st else base   # no spectral data on the sheet: borrowed (estimate)
        if mono:
            s = layer_sens(dict(sens={"R": sbase["sens"]["N"], "G": sbase["sens"]["N"], "B": sbase["sens"]["N"]}))
        else:
            s = layer_sens(sbase)
        E, emean, emax = fit_expmat(s, illum)
        sA, sB, RP, merr, mrep = exposure_models(s, illum, E)
        model_err.append(merr)
        sign = -1.0 if rev else 1.0
        k_ii, r0 = (0.0, 1.0) if mono else fit_interimage(curves, E, sign)
        dyes = neg_dyes(base) if "dyes_from" not in st else neg_dyes(load(st["dyes_from"]))
        T = [np.eye(3) if (mono or rev) else print_mat(dyes, p["sens"], p["lamp"]) for p in prints]   # per print film
        if rev:
            pk = {k: v / max(v.max(), 1e-6) for k, v in dyes.items()}     # Status A reads each dye near its peak
            V, VM, vm, vp = view_fit(pk, D65, amax=3.5)
        else:
            V, VM = np.eye(3), np.eye(3)
        speed = st.get("speed", 0.0)
        if rev:
            speed = max(speed, reversal_speed(curves, V, VM))
        mtf = stock_mtf(st, mono, None if mono else interimage_small(curves, k_ii, sign), report)
        entries.append(dict(name=st["name"], index=idx[st["name"]], rev=rev, curves=curves, E=E, T=T, V=V, VM=VM, ii=k_ii,
                            speed=speed, src=st["data"], mtf=mtf, sA=sA, sB=sB, RP=RP))
        report.append("%-24s %s" % (st["name"], mrep))
        report.append("%-24s speed %+.3f | exp fit log2 err mean %.3f max %.3f | interimage %.3f (chroma without %.2f) | grey D %s | E rows %s | T %s" % (
            st["name"], entries[-1]["speed"], emean, emax, k_ii, r0, np.round([np.interp(0.0, NEG_X0 + NEG_DX * np.arange(NEG_N), c) for c in curves], 3),
            np.round(E, 3).tolist(), np.round(T[0], 3).tolist()))
    out = []
    out.append("// CoGem Pro - measured film data. GENERATED by tools/filmdata/gen.py from manufacturer datasheet curves "
               "(tools/filmdata/sources.py lists them); do not edit by hand.")
    out.append("// See docs/PHYSICAL_FILM_ENGINE_1.4.0.md for how the curves were digitized and what the matrices mean.")
    out.append("#pragma once\n\nnamespace film {\n")
    out.append("static const int kMeasNegN = %d;          // negative / reversal curve samples" % NEG_N)
    out.append("static const float kMeasNegX0 = %.1ff, kMeasNegDX = %.2ff;   // log2 exposure relative to the 18 %% grey" % (NEG_X0, NEG_DX))
    out.append("static const int kMeasPrintN = %d;        // print curve samples" % PR_N)
    out.append("static const int kMeasPrintCount = %d;    // print films (kMeasuredPrints)" % len(prints))
    out.append("static const float kMeasPrintX0 = %.1ff, kMeasPrintDX = %.2ff;   // log2 printer exposure (lux-seconds)\n" % (PR_X0, PR_DX))
    out.append("static const int kSpecN = %d;             // Exposure Model Spectral: spectrum samples, %.0f nm + %.0f nm steps" % (SPEC_N, SPEC_L0, SPEC_DL))
    out.append("struct MeasuredStock {\n    const char* name;     // the kStocks entry it replaces\n    const char* source;   // tools/filmdata/data/<source>.json\n    bool reversal;\n"
               "    float speed;          // exposure offset in stops (Cinestill: the base stock at its box speed)\n"
               "    float interimage;     // inhibition between layers, stops per unit of excess density (estimate; see gen.py interimage)\n"
               "    float curve[3][kMeasNegN];   // density R, G, B (Status M for negatives, Status A / diffuse for reversal)\n"
               "    float expMat[9];      // Rec.709 scene-linear -> layer exposure\n"
               "    float printMat[kMeasPrintCount][9];   // negative density -> printing density of each print film (layers R, G, B)\n"
               "    float viewMat[9];     // reversal: density above D-min -> display density (Q)\n"
               "    float viewRgb[9];     // reversal: 10^-(Q d) -> Rec.709 linear (M)\n"
               "    float mtf[3][4];      // per layer R, G, B: scatter a, g / adjacency k, s (um on the film; see gen.py)\n"
               "    float specRgb[kSpecN][3];    // Exposure Model Spectral: spectrum sample -> Rec.709 (each column sums to 1)\n"
               "    float specSens[kSpecN][3];   // spectrum sample -> layer exposure R, G, B (each column sums to 1)\n"
               "    float rootPoly[3][6];        // Exposure Model Root-polynomial: (r, g, b, sqrt rg, sqrt gb, sqrt rb) -> layer exposure\n};")
    out.append("static const MeasuredStock kMeasuredStocks[] = {")
    for e in entries:
        out.append("    // %s" % e["name"])
        out.append('    {"%s", "%s", %s, %.4ff, %.4ff,\n     {%s,\n      %s,\n      %s},\n     %s,\n     %s,\n     %s,\n     %s,\n     %s,\n     %s,\n     %s,\n     %s},' % (
            e["name"], e["src"], "true" if e["rev"] else "false", e["speed"], e["ii"], fmt(e["curves"][0]), fmt(e["curves"][1]), fmt(e["curves"][2]),
            fmt(e["E"]), "{" + ", ".join(fmt(t) for t in e["T"]) + "}", fmt(e["V"]), fmt(e["VM"]),
            "{" + ", ".join(fmt(np.round(v, 3)) for v in e["mtf"]) + "}",
            "{" + ", ".join(fmt(v) for v in e["sA"]) + "}", "{" + ", ".join(fmt(v) for v in e["sB"]) + "}",
            "{" + ", ".join(fmt(v) for v in e["RP"]) + "}"))
    out.append("};")
    out.append("static const int kNumMeasuredStocks = (int)(sizeof(kMeasuredStocks) / sizeof(kMeasuredStocks[0]));")
    report.append("exposure models, all datasheet stocks, mean log2 error on held-out reflectances: matrix %.3f spectral %.3f root-polynomial %.3f" % tuple(np.mean(model_err, 0)))
    lm, lerr = lorentz_mix()
    report.append("MTF scatter as two gaussians: w %.4f c1 %.4f c2 %.4f (max error %.4f)" % (lm[0], lm[1], lm[2], lerr))
    out.append("// the exponential line spread of the scatter, 1 / (1 + (2 pi a f)^2), blurred as w G(c1 a) + (1 - w) G(c2 a)")
    out.append("static const float kMtfLorentzW = %s, kMtfLorentzC1 = %s, kMtfLorentzC2 = %s;" % (cfloat(lm[0]), cfloat(lm[1]), cfloat(lm[2])))
    gen = {}
    for nm, st in (("colour", dict(name="(stocks without a datasheet, colour)", data="kodak_5219")),
                   ("mono", dict(name="(stocks without a datasheet, b&w)", data="kodak_trix400"))):
        gen[nm] = stock_mtf(st, nm == "mono", None, report)     # the preset translation: its own crosstalk, not mixed in
    extra = float(np.median([e["ii"] for e in entries if e["ii"] > 0.0]))
    report.append("interimage: generic strength (median of the colour stocks) %.3f, diffusion %.1f um" % (extra, DIR_DIFFUSION_UM))
    out.append("// DIR Couplers at 1 adds this interimage strength (median of the colour datasheet stocks); the inhibitor's diffusion")
    out.append("// (gaussian sigma on the film) the fits assume: the DIR Diffusion default (ParamTable.h)")
    out.append("static const float kInterimageExtra = %s, kInterimageDiffusionUm = %s;" % (cfloat(extra), cfloat(DIR_DIFFUSION_UM)))
    out.append("// stocks without a datasheet (preset translation): Vision3 500T's layers (colour), Tri-X (black-and-white)")
    out.append("static const float kMtfGeneric[2][3][4] = {%s, %s};" % ("{" + ", ".join(fmt(np.round(v, 3)) for v in gen["colour"]) + "}",
                                                                          "{" + ", ".join(fmt(np.round(v, 3)) for v in gen["mono"]) + "}"))
    n = max(idx.values()) + 1
    m = [-1] * n
    for i, e in enumerate(entries):
        m[e["index"]] = i
    out.append("// kStocks index -> kMeasuredStocks index (-1: no datasheet; the stock keeps its preset values)")
    out.append("static const signed char kMeasuredOf[%d] = {%s};" % (n, ", ".join(str(v) for v in m)))
    out.append("\nstruct MeasuredPrint {\n    const char* name;\n    const char* source;           // tools/filmdata/data/<source>.json\n"
               "    float curve[3][kMeasPrintN];   // END R, G, B\n"
               "    float viewMat[9];             // END above D-min -> display density (Q)\n"
               "    float viewRgb[9];             // 10^-(Q d) -> Rec.709 linear (M)\n};")
    out.append("static const MeasuredPrint kMeasuredPrints[] = {")
    for p in prints:
        out.append('    // %s\n    {"%s", "%s",\n     {%s,\n      %s,\n      %s},\n     %s,\n     %s},' % (
            p["name"], p["name"], p["id"], fmt(p["curves"][0]), fmt(p["curves"][1]), fmt(p["curves"][2]), fmt(p["Q"]), fmt(p["M"])))
    out.append("};")
    out.append("static const int kNumMeasuredPrints = (int)(sizeof(kMeasuredPrints) / sizeof(kMeasuredPrints[0]));")
    out.append("static const MeasuredPrint& kPrint2383 = kMeasuredPrints[0];")
    out.append("\n} // namespace film")
    with open(os.path.join(ROOT, "src", "FilmProfiles.h"), "w") as f:
        f.write("\n".join(out) + "\n")
    print("\n".join(report))


if __name__ == "__main__":
    main()

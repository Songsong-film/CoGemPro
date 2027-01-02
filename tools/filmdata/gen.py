"""CoGem Pro - turns the digitized datasheet curves (data/*.json) into the engine's tables: src/FilmProfiles.h.

Usage: python3 -I gen.py            (writes ../../src/FilmProfiles.h and prints a report)

Per measured negative / reversal stock:
  curve[3][N]  density per channel (R, G, B) at log2 exposure relative to the 18 % grey, from the characteristic curves.
               Beyond the measured range: flat toe; the shoulder continues with its end slope fading over one stop.
  rootPoly[3][6]  working Rec.709 scene-linear -> per-layer exposure: e = R . (r, g, b, sqrt rg, sqrt gb, sqrt rb), rows
               sum to 1 (neutrals stay neutral). Fitted (least squares in log exposure) to the true layer exposures of real
               reflectances (ColorChecker 24, CIE 13.3 / CIE 224 test colour samples, NIST CQS) under the stock's balance
               illuminant, scene colour as a camera white-balanced to that light would record it (Bradford to D65), layer
               exposure = integral of illuminant x reflectance x sensitivity. See "exposure" below.
  printMat[P][9]  per print film P: negative density (Status M, as charted) -> printing density of the print film (rows: print layers B, G, R
               read by the print's blue / green / red sensitive layers). Diagonal 1 (Status M is taken as the printing-density
               scale on the neutral); off-diagonal: the unwanted absorptions of the negative dyes that the coloured-coupler mask
               does not cancel (yellow dye in the green / red printing bands, magenta dye in the red band), each as the
               printing-band average of the dye's spectral density relative to its own band's. Printing band = printer lamp
               (3200 K) x print layer sensitivity.
  viewMat[9], viewRgb[9]   reversal stocks only: as the print's, from the stock's own dye spectra (END-scaled, D-max neutral).
  mtf[3][4]    per layer R, G, B: {a, g, k, s} in micrometres on the film, fitted (log response, least squares) to the sheet's
               MTF chart (data/mtf.json, mtf.py): M(f) = S(f) (1 + k (1 - A(f))); per-layer charts jointly, through the
               stock's interimage (layers inhibiting each other, after the scatter; see interimage, mtf_layers). S = 1 / (1 + (2 pi a f)^2) exp(-2 pi^2 g^2 f^2):
               light scatter in the emulsion (an exponential line spread of length a, the classic turbid-layer form, times a
               gaussian g), acting on the layer's exposure; 1 + k (1 - A), A = exp(-2 pi^2 s^2 f^2): the adjacency (edge)
               effect of development, acting on the developed density: d + k (d - blur_s(d)) - responses above 100 % at low
               frequencies. Bounds: k <= 1, 10 <= s <= 150 um. A chart with one (visual) curve gives all three layers.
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


PUSH_STEPS = (-2, -1, 1, 2)                       # kPushSteps (PhysicalFilm.h physicalPushCurves): stops of push / pull


def push_curves(push, chans, base):
    """The characteristic curves of a stock pushed / pulled by PUSH_STEPS stops, from the sheet's curves at several development
    times (data/push.json, sources.PUSH), on the negative grid; one array (channels x samples) per step. Between two charted
    times the density goes linearly with the logarithm of the time (also a little beyond the last one); the change against
    the normal time is added to the stock's own curve (base). Pushed films charted themselves (Portra 800): those curves.
    No time or chart for pull: the mean change per stop over what is charted, the other way (an estimate); for a colour film
    the mean of its layers, since nothing charted says how a pull would tint it."""
    charts = [(t, np.array([table(c[k], NEG_X0, NEG_DX, NEG_N) for k in chans])) for t, c in push["curves"]]
    base = np.array(base)
    if push["kind"] == "frames":
        by = dict(charts)
        d = {p: by[p] - base for p in by}
        m = np.broadcast_to(d[2].mean(0), d[2].shape)
        d[-1], d[-2] = -0.5 * m, -m
    else:
        L = np.log([t for t, _ in charts])

        def at(l):
            i = int(np.clip(np.searchsorted(L, l) - 1, 0, len(L) - 2))
            w = (l - L[i]) / (L[i + 1] - L[i])
            return charts[i][1] * (1.0 - w) + charts[i + 1][1] * w
        stops = {int(p): np.log(t) for p, t in push["stops"].items()}
        d = {p: at(l) - at(0.0) for p, l in stops.items()}
        for p in (-1, -2):
            if p not in d:                       # as many stops of time as the first push, along the whole charted range
                d[p] = p * stops[1] * (charts[-1][1] - at(0.0)) / L[-1]
    return [np.maximum.accumulate(np.maximum(base + d[p], 0.0), 1) for p in PUSH_STEPS]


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


# --------------------------------------------------------------------------------------------------- exposure
# The working Rec.709 scene-linear pixel -> the layer exposures: a root-polynomial,
#   e = R . (r, g, b, sqrt(rg), sqrt(gb), sqrt(rb))
# (Finlayson et al.'s root-polynomial colour correction: exposure-invariant, rows sum to 1 so neutrals stay neutral), fitted
# in log exposure to the true layer exposures (illuminant x reflectance x sensitivity) of real reflectances (ColorChecker 24,
# CIE 13.3 and CIE 224 test colour samples, NIST CQS samples). The report compares it, per stock, with the 3x3 matrix
# (fit_expmat, ColorChecker only; the engine's model before) on each set left out of the fit. (2026-12-15: smooth
# sigmoid-quadratic spectra solved per pixel - spectral upsampling - were tried too and were less accurate than either,
# 0.167 vs matrix 0.093 and root-polynomial 0.059 stops mean over the datasheet stocks: a smooth spectrum fills the short
# and long wavelengths, which the eye hardly sees but the film's blue and red layers do, unlike real objects.)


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


def fit_exposure(sens, illum, E):
    """Root-polynomial (fitted on all reflectance sets) and a report line: mean |log2| error against the true layer
    exposures of each set, predicted by a root-polynomial fitted without it, and by the matrix E."""
    S = np.column_stack([sens[k] for k in "RGB"])
    data = {}
    for k, R in reflectance_sets().items():
        data[k] = (scene_rgb(R, illum), (R * illum) @ S / (illum @ S))
    err = lambda p, t: float(np.abs(np.log2(np.maximum(p, 1e-4) / np.maximum(t, 1e-4))).mean())
    tot = np.zeros(2)
    for k, (rgb, e) in data.items():
        others = [kk for kk in data if kk != k]
        Rk = fit_rootpoly(np.vstack([data[kk][0] for kk in others]), np.vstack([data[kk][1] for kk in others]))
        tot += (err(rgb @ E.T, e), err(root_feats(rgb) @ Rk.T, e))
    Rall = fit_rootpoly(np.vstack([d[0] for d in data.values()]), np.vstack([d[1] for d in data.values()]))
    rep = "exposure, mean log2 error on held-out reflectances: root-polynomial %.3f (matrix %.3f)" % (tot[1] / len(data), tot[0] / len(data))
    return Rall, tot / len(data), rep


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


def end_normalize(dyes, illum):
    """END (equivalent neutral density) curves: a print whose three dyes are each at END 1.0 is a neutral of visual density
    1.0 - the definition of END (Status A charts: see dye_amounts and status_a_dmax). The single-dye spectra as digitized from the datasheet do not quite add up to that (2383: the
    three charted dyes at 1.0 view as density 0.867 under D65, the sheet's own neutral curve as 0.995: the dye charts lose
    density where the dyes overlap), and taken as they were they made every print density about 13 % too low (lifted blacks,
    less contrast). Each dye is scaled so that equal amounts of 1.0 project as the viewing white's chromaticity at visual
    density 1.0 (three conditions, three scales). Returns the scaled dyes and the scales (C, M, Y)."""
    eps = np.stack([dyes["C"], dyes["M"], dyes["Y"]])
    white = illum @ CMF

    def res(ls):
        xyz = (illum * 10.0 ** (-(np.exp(ls) @ eps))) @ CMF
        return np.log10(np.maximum(xyz, 1e-12) / (0.1 * white))
    sc = np.exp(least_squares(res, np.zeros(3)).x)
    return {"C": dyes["C"] * sc[0], "M": dyes["M"] * sc[1], "Y": dyes["Y"] * sc[2]}, sc


def status_a_dmax(Q, M, curves):
    """Status A curves taken as dye amounts (Endura paper only): scaled to END at density 1.0 (end_normalize), then the red and
    blue densities (columns of Q) so that the print's maximum black - every layer at its charted D-max - is a neutral, as
    papers are made to give. Endura stays with this reading: its grey scale already prints neutral within 3 % (R / G, B / G),
    and turning its reflection densities into dye amounts (dye_amounts, below: 3513DI and the reversal films) with the sheet's
    dye curves gives a coloured one. Returns Q and the scales (R, G = 1, B)."""
    a = np.array([c.max() - c.min() for c in curves])

    def res(lk):
        k = np.array([np.exp(lk[0]), 1.0, np.exp(lk[1])])
        rgb = (10.0 ** (-(Q * k[None, :]) @ a)) @ M.T
        return np.log(np.maximum(rgb[[0, 2]], 1e-12) / max(rgb[1], 1e-12))
    lk = least_squares(res, np.zeros(2)).x
    k = np.array([np.exp(lk[0]), 1.0, np.exp(lk[1])])
    return Q * k[None, :], k


# ISO status A densitometer: log10 spectral products (lamp x response, 5.000 at the peak), every 10 nm from the first
# wavelength, with the standard's slopes beyond (ANSI/ISO 5-3-1995 = ANSI/NAPM IT2.18-1996, table 3)
STATUS_A = {"B": (420, [3.602, 4.819, 5.000, 4.912, 4.620, 4.040, 2.989, 1.566, 0.165], 0.380, -0.140),
            "G": (500, [1.650, 3.822, 4.782, 5.000, 4.906, 4.644, 4.221, 3.609, 2.766, 1.579], 0.220, -0.170),
            "R": (600, [2.568, 4.638, 5.000, 4.871, 4.604, 4.286, 3.900, 3.551, 3.165, 2.776, 2.383, 1.970, 1.551, 1.141, 0.741, 0.341],
                  0.270, -0.040)}


def status_a_density(a, eps):
    """Status A densities R, G, B of the dye amounts a (C, M, Y; spectra eps)."""
    out = []
    for k in "RGB":
        w0, v, up, down = STATUS_A[k]
        w1 = w0 + 10.0 * (len(v) - 1)
        y = np.interp(WL, w0 + 10.0 * np.arange(len(v)), v)
        y = np.where(WL < w0, v[0] + up * (WL - w0), np.where(WL > w1, v[-1] + down * (WL - w1), y))
        w = 10.0 ** (y - 5.0)
        out.append(-np.log10((w * 10.0 ** (-(np.asarray(a) @ eps))).sum() / w.sum()))
    return np.array(out)


def dye_amounts(dyes, curves):
    """Charted Status A densities -> amounts of the three dyes (END scale: end_normalize), the classic integral to analytical
    density step. A Status A reading is an integral density: the red one, say, also holds the magenta dye's absorption near
    600 nm. Up to 1.5.0 the charted densities were taken as dye amounts, and these absorptions were counted twice (once in the
    chart, once in the view model): Fujifilm's own aim for a neutral grey on 3513DI (R 1.10, G 1.05, B 1.05) came out cyan
    (CIELAB a* -5). Linear, through the derivatives of the densities at a neutral of density 1 (an exact solution at every
    density breaks down in the blacks, where the dyes' digitized tails decide). Check of the table and the spectra: Kodak's
    grey aim for 2383 (R 1.09, G 1.06, B 1.03 = visual neutral of density 1.0) gives a* -0.3, b* -1.9; Fujifilm's a* -1.5,
    b* -0.6. curves: density above D-min per channel; returns the amounts of C, M, Y, one row each, never below 0 nor
    reversing (the curves' order kept)."""
    eps = np.stack([dyes["C"], dyes["M"], dyes["Y"]])
    h, one = 1e-3, np.ones(3)
    J = np.array([(status_a_density(one + h * e, eps) - status_a_density(one - h * e, eps)) / (2.0 * h) for e in np.eye(3)]).T
    a = np.maximum(np.linalg.solve(J, np.asarray(curves)), 0.0)
    if a[0, -1] >= a[0, 0]:
        return np.maximum.accumulate(a, 1)
    return np.maximum.accumulate(a[:, ::-1], 1)[:, ::-1]


def neutral_scale(A, ag, Q):
    """Dye amounts A (C, M, Y rows) on the scale where two points the film maker makes neutral show neutral through the view
    model Q: the grey (amounts ag) and the maximum black. Per dye a' = a (p + q a), p and q from these two; what lies between
    them is the charted curves' own. The green density is kept: it carries the tone scale. Returns the amounts and the scales
    at the grey and the black."""
    n = np.linalg.solve(Q, np.ones(3))                          # amounts that show equal display densities: a neutral
    scale = lambda a: n * float((Q @ a)[1]) / a
    am = A.max(1)
    kg, km = scale(ag), scale(am)
    q = (km - kg) / (am - ag)
    B = A * ((kg - q * ag)[:, None] + q[:, None] * A)
    step = np.diff(B, axis=1) * (1.0 if A[0, -1] > A[0, 0] else -1.0)
    if (step < -1e-6).any():
        raise SystemExit("neutral_scale: a curve reverses")
    return B, kg, km


def reversal_neutral(curves, dyes, Q, M):
    """A reversal stock's Status A curves -> its dye amounts, on the scale where its own neutrals project neutral: the grey
    and the maximum black (neutral_scale; what a slide film is made to give on the projector: the sheets state no aim).
    Up to 1.5.0 only the black was made neutral this way, and the grey by an offset of the display densities - like a
    coloured filter in the projector, which tinted the clear base and every highlight (Velvia 50: R +27 % of G, E100: B -16 %).
    Now the grey needs no such offset and the base stays the projector's white. The grey is the one at the stock's speed
    offset (reversal_speed), which depends on the curves: solved together. Returns the curves (amounts + D-min), the speed
    and the scales at the grey and the black."""
    xs = NEG_X0 + NEG_DX * np.arange(NEG_N)
    dmin = np.array([c.min() for c in curves])
    A = dye_amounts(dyes, np.array(curves) - dmin[:, None])
    speed = 0.0
    for _ in range(60):
        B, kg, km = neutral_scale(A, np.array([np.interp(speed, xs, a) for a in A]), Q)
        new = reversal_speed(B, Q, M)
        done = abs(new - speed) < 1e-6
        speed = new
        if done:
            break
    return [b + d for b, d in zip(B, dmin)], speed, kg, km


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


def fit_interimage(curves, RP, sign):
    """Interimage strength m (see interimage()), so that the negative keeps, on average over the ColorChecker's 18 colour
    patches, the chroma it would have without the layers' spectral overlap (density chroma with the exposure model RP vs
    with the camera's channels as they are).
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
    stE = np.log2(np.maximum(root_feats(rgb) @ RP.T, 1e-6) / 0.18)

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


PRINT_REF = 2.20                                  # kPhysPrintRef (PhysicalFilm.h): printer exposure through a clear negative


def print_neutral(curves, speed, T, pr, xs_scene):
    """The engine's print of a neutral scene ramp (xs_scene, stops from the grey) from a colour negative (its curves,
    exposure offset speed) through printing-density matrix T on print film pr, timed so the grey prints neutral at the
    display grey (PhysicalFilm.h physicalPrintTime, no lights): Rec.709 linear, one row per exposure."""
    from scipy.interpolate import PchipInterpolator
    xs = NEG_X0 + NEG_DX * np.arange(NEG_N)
    xp = PR_X0 + PR_DX * np.arange(PR_N)
    neg = np.stack([PchipInterpolator(xs, c)(np.maximum(xs_scene + speed, xs[0])) for c in curves], 1)
    grey = np.array([PchipInterpolator(xs, c)(speed) for c in curves])
    Q, M = pr["Q"], pr["M"]
    dmin = np.array([c[0] for c in pr["curves"]])
    g = -np.log10(GREY_CODE ** 2.4)
    end_aim = dmin + np.linalg.inv(Q).sum(1) * g
    pe_aim = np.array([np.interp(end_aim[c], pr["curves"][c], xp) for c in range(3)])
    pd, pdg = neg @ T.T, T @ grey
    pe = pe_aim - (pd - pdg) * LOG2_10
    end = np.stack([PchipInterpolator(xp, pr["curves"][c])(np.clip(pe[:, c], xp[0], xp[-1])) for c in range(3)], 1)
    return (10.0 ** (-((end - dmin) @ Q.T))) @ M.T


NEUTRAL_RANGE = (-7.0, 4.0)                       # scene stops over which a colour negative's grey scale is kept neutral


def fit_print_neutral(curves, speed, T, pr):
    """Status M (the density the negative curves are charted in) is not the print film's printing density: the print's red
    layer, for one, sees the cyan dye near 690 nm, where Status M reads it at about 645 nm. Taken as equal (T's diagonal 1),
    each record printed with its Status M contrast, and the records' contrasts do not match the print's: on 2383 the neutral
    scale of every colour negative crossed over - shadows red (Vision3 500T: R +50 % of G in display light 3 to 10 stops under
    the grey), highlights cyan-green. Camera negatives and print films are made as a system that prints a grey scale
    neutral (the lab only times the grey), so the red and blue printing densities are scaled (rows of T; green, which carries
    the tone scale, stays as charted) to keep the printed grey scale neutral: least squares of log2(R / G) and log2(B / G) in
    display light of the timed print of a neutral ramp over NEUTRAL_RANGE (every stop weighs the same, so the shadows count as
    much as the mid-tones). An estimate standing in for the unpublished printing-density curves. Status A print films
    are first read as dye amounts (3513DI: dye_amounts) or given a neutral D-max (Endura: status_a_dmax): the black's colour is set by the print's own D-max per
    layer, which these scales cannot move. 3513DI (fit "lab"): least squares of CIELAB a*, b* instead. Its three curves differ in
    shape, so no two scales make every stop neutral, and the ratios' equal weights spent them on the stops below L* 1, which
    nobody sees: the visible tones stayed bluish 1 to 3 stops under the grey and yellow-green above it. (2383 and Endura come
    out close to neutral at every stop either way and keep the ratios.) Returns the scaled T, the
    scales (R, B) and the rms channel ratio (stops) before and after."""
    xs = np.arange(NEUTRAL_RANGE[0], NEUTRAL_RANGE[1] + 1e-6, 0.25)

    def ratios(k):
        Tk = T.copy(); Tk[0] *= k[0]; Tk[2] *= k[1]
        rgb = np.maximum(print_neutral(curves, speed, Tk, pr, xs), 1e-9)
        return np.log2(rgb[:, [0, 2]] / rgb[:, [1]]).ravel()
    def chroma(k):
        Tk = T.copy(); Tk[0] *= k[0]; Tk[2] *= k[1]
        return _lab709(np.maximum(print_neutral(curves, speed, Tk, pr, xs), 1e-9))[:, 1:].ravel()
    r = least_squares(chroma if pr.get("fit") == "lab" else ratios, np.ones(2), bounds=([0.6, 0.6], [1.6, 1.6]))
    Tk = T.copy(); Tk[0] *= r.x[0]; Tk[2] *= r.x[1]
    rms = lambda k: float(np.sqrt(np.mean(ratios(k) ** 2)))
    return Tk, r.x, rms(np.ones(2)), rms(r.x)


def look_ref_curve():
    """The Look-based engine's reference negative (PhysicalFilm.h lookRefDensity) on the negative grid, the same for R, G, B."""
    xs = NEG_X0 + NEG_DX * np.arange(NEG_N)
    toe = 0.035 + 1.445 / (1.0 + np.exp(-np.maximum(xs, -18.0) / 1.38))
    return np.where(xs < 0.0, toe, np.clip(0.7575 + 0.261775 * xs, 0.0, 4.5))


# --------------------------------------------------------------------------------------------------- stocks
MTF_A_MAX, MTF_G_MAX, MTF_K_MAX, MTF_S_MIN, MTF_S_MAX = 15.0, 15.0, 1.0, 10.0, 150.0


GRAIN_N, GRAIN_DMAX = 33, 2.2               # granularity table: samples, density above D-min of the last one


def grain_table(curves):
    """sigma D (48 um) per layer at D-min + GRAIN_DMAX (i / (N - 1))^2: squared steps, because granularity changes fastest in the
    toe, where the density has hardly begun to rise. Straight lines between the chart's 21 points, along the root of the density;
    beyond the chart's last density its last value."""
    u = np.linspace(0.0, np.sqrt(GRAIN_DMAX), GRAIN_N)
    rows = []
    for k in "RGB":
        d, s = np.array(curves[k], float).T
        d = d + 1.0e-5 * np.arange(len(d))      # several points on D-min: kept in order of exposure
        rows.append(np.interp(u, np.sqrt(d), s) / 1000.0)
    return np.array(rows)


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
        p_dyes, s_end = end_normalize(p_dyes, illuminant(pr.get("view", "D65")))
        report.append("%s END scale of the charted dyes C, M, Y: %s" % (pid, np.round(s_end, 4).tolist()))
        Qp, Mp, de_m, de_p = view_fit(p_dyes, illuminant(pr.get("view", "D65")))
        p_curves = []
        for k in "RGB":
            c = np.asarray(p_src["char"][k], float).copy(); c[:, 0] *= LOG2_10
            if "aim" in pr:                      # layers charted apart: lined up where the film maker's neutral grey sits
                aim = dict(zip("RGB", pr["aim"]))
                at = lambda ch: float(np.interp(aim[ch], *np.asarray(p_src["char"][ch], float)[:, ::-1].T)) * LOG2_10
                c[:, 0] += at("R") - at(k)
            p_curves.append(table(c, PR_X0, PR_DX, PR_N, fade=0.01 if k in pr.get("clipped", "") else 0.5))
        if "aim" in pr:                          # Status A read as what it is: integral densities (dye_amounts)
            lo = np.array([c[0] for c in p_curves])[:, None]
            d_grey = np.column_stack([np.zeros(3), np.array(pr["aim"]) - lo[:, 0]])     # above the base, as the curves
            p_amt, kg, km = neutral_scale(dye_amounts(p_dyes, np.array(p_curves) - lo), dye_amounts(p_dyes, d_grey)[:, 1], Qp)
            p_curves = list(p_amt + lo)
            report.append("%s Status A -> dye amounts C, M, Y; scales at the aim grey %s: %s, at D-max %s" % (
                pid, pr["aim"], np.round(kg, 3).tolist(), np.round(km, 3).tolist()))
        elif pr.get("status_a"):                 # Status A: the dye amounts per unit of charted density, set by a neutral D-max
            Qp, k_a = status_a_dmax(Qp, Mp, p_curves)
            report.append("%s Status A -> dye amount R x%.4f B x%.4f (D-max neutral)" % (pid, k_a[0], k_a[2]))
        prints.append(dict(id=pid, name=p_src["name"], sens=layer_sens(s_src), lamp=illuminant(pr.get("lamp", "BB3200")),
                           curves=p_curves, Q=Qp, M=Mp, fit=pr.get("fit", "ratio")))
        report.append("%s view: Q %s M %s, fit CIEDE2000 mean %.2f p95 %.2f" % (pid, np.round(Qp, 4).tolist(), np.round(Mp, 4).tolist(), de_m, de_p))
    for p in prints:                             # Look-based engine: its reference negative printed neutral too
        ref = look_ref_curve()
        _, kk, c0, c1 = fit_print_neutral([ref, ref, ref], 0.0, np.eye(3), p)
        p["ref"] = np.array([kk[0], 1.0, kk[1]])
        report.append("%s: Look-based reference negative printing density R x%.3f B x%.3f, grey scale R/G, B/G rms %.3f -> %.3f stops" % (
            p["id"], kk[0], kk[1], c0, c1))
    entries, pushes = [], []
    with open(os.path.join(HERE, "data", "push.json")) as fh:
        push = json.load(fh)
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
        RP, merr, mrep = fit_exposure(s, illum, E)
        model_err.append(merr)
        sign = -1.0 if rev else 1.0
        dyes = neg_dyes(base) if "dyes_from" not in st else neg_dyes(load(st["dyes_from"]))
        speed = st.get("speed", 0.0)
        if rev:                                  # Status A charts, projected: curves as dye amounts, see reversal_neutral
            pk, _ = end_normalize(dyes, D65)
            V, VM, vm, vp = view_fit(pk, D65, amax=3.5)
            curves, speed, kg, km = reversal_neutral(curves, pk, V, VM)
            report.append("%-24s reversal: dye amount scales C, M, Y at the grey %s, at D-max %s" % (
                st["name"], np.round(kg, 3).tolist(), np.round(km, 3).tolist()))
        else:
            V, VM = np.eye(3), np.eye(3)
        k_ii, r0 = (0.0, 1.0) if mono else fit_interimage(curves, RP, sign)
        T = [np.eye(3) if (mono or rev) else print_mat(dyes, p["sens"], p["lamp"]) for p in prints]   # per print film
        if not (mono or rev):                    # each colour negative's grey scale printed neutral on each print film
            for i, p in enumerate(prints):
                T[i], kk, c0, c1 = fit_print_neutral(curves, speed, T[i], p)
                report.append("%-24s on %-12s printing density R x%.3f B x%.3f, grey scale R/G, B/G rms %.3f -> %.3f stops" % (
                    st["name"], p["id"], kk[0], kk[1], c0, c1))
        mtf = stock_mtf(st, mono, None if mono else interimage_small(curves, k_ii, sign), report)
        if st["data"] in push and not any(q["src"] == st["data"] for q in pushes):
            pc = push_curves(push[st["data"]], ["N"] if mono else ["R", "G", "B"], curves[:1] if mono else curves)
            pushes.append(dict(src=st["data"], n=1 if mono else 3, curves=pc))
            i0 = int(round(-NEG_X0 / NEG_DX))
            report.append("%-24s push -2 -1 0 +1 +2: grey D %s" % (st["name"], " ".join(
                "%.3f" % c[1 if len(c) > 1 else 0][i0] for c in (pc[0], pc[1], curves, pc[2], pc[3]))))
        entries.append(dict(name=st["name"], index=idx[st["name"]], rev=rev, curves=curves, E=E, T=T, V=V, VM=VM, ii=k_ii,
                            speed=speed, src=st["data"], mtf=mtf, RP=RP))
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
    out.append("struct MeasuredStock {\n    const char* name;     // the kStocks entry it replaces\n    const char* source;   // tools/filmdata/data/<source>.json\n    bool reversal;\n"
               "    float speed;          // exposure offset in stops (Cinestill: the base stock at its box speed)\n"
               "    float interimage;     // inhibition between layers, stops per unit of excess density (estimate; see gen.py interimage)\n"
               "    float curve[3][kMeasNegN];   // density R, G, B (Status M / diffuse for negatives; reversal: dye amounts + D-min, gen.py reversal_neutral)\n"
               "    float rootPoly[3][6];  // Rec.709 scene-linear (r, g, b, sqrt rg, sqrt gb, sqrt rb) -> layer exposure R, G, B\n"
               "    float printMat[kMeasPrintCount][9];   // negative density -> printing density of each print film (layers R, G, B)\n"
               "    float viewMat[9];     // reversal: density above D-min -> display density (Q)\n"
               "    float viewRgb[9];     // reversal: 10^-(Q d) -> Rec.709 linear (M)\n"
               "    float mtf[3][4];      // per layer R, G, B: scatter a, g / adjacency k, s (um on the film; see gen.py)\n};")
    out.append("static const MeasuredStock kMeasuredStocks[] = {")
    for e in entries:
        out.append("    // %s" % e["name"])
        out.append('    {"%s", "%s", %s, %.4ff, %.4ff,\n     {%s,\n      %s,\n      %s},\n     %s,\n     %s,\n     %s,\n     %s,\n     %s},' % (
            e["name"], e["src"], "true" if e["rev"] else "false", e["speed"], e["ii"], fmt(e["curves"][0]), fmt(e["curves"][1]), fmt(e["curves"][2]),
            "{" + ", ".join(fmt(v) for v in e["RP"]) + "}", "{" + ", ".join(fmt(t) for t in e["T"]) + "}", fmt(e["V"]), fmt(e["VM"]),
            "{" + ", ".join(fmt(np.round(v, 3)) for v in e["mtf"]) + "}"))
    out.append("};")
    out.append("static const int kNumMeasuredStocks = (int)(sizeof(kMeasuredStocks) / sizeof(kMeasuredStocks[0]));")
    out.append("// Push / pull: the curves at %s stops of the stocks whose datasheet charts several development times (gen.py" % ", ".join("%+d" % p for p in PUSH_STEPS))
    out.append("// push_curves); one row per step and channel (1: black-and-white, 3: R, G, B).")
    for q in pushes:
        out.append("static const float kPush_%s[%d][kMeasNegN] = {\n    %s};" % (q["src"], len(PUSH_STEPS) * q["n"], ",\n    ".join(fmt(np.round(r, 4)) for c in q["curves"] for r in c)))
    out.append("struct MeasuredPush { const char* source; int channels; const float (*curve)[kMeasNegN]; };")
    out.append("static const int kPushSteps = %d;" % len(PUSH_STEPS))
    out.append("static const MeasuredPush kMeasuredPush[] = {%s};" % ", ".join('{"%s", %d, kPush_%s}' % (q["src"], q["n"], q["src"]) for q in pushes))
    out.append("static const int kNumMeasuredPush = (int)(sizeof(kMeasuredPush) / sizeof(kMeasuredPush[0]));")
    with open(os.path.join(HERE, "data", "granularity.json")) as fh:
        gran = json.load(fh)
    grains = [(src, grain_table(gran[src]["curves"])) for src in dict.fromkeys(e["src"] for e in entries) if src in gran]
    for src, t in grains:
        report.append("%-24s granularity (48 um, sigma D x 1000) at D-min %s, largest %s, at D-min + 1 %s" % (src, *(np.round(1000 * v, 1).tolist() for v in (
            t[:, 0], t.max(1), np.array([np.interp(1.0, GRAIN_DMAX * np.linspace(0, 1, GRAIN_N) ** 2, r) for r in t])))))
    out.append("// Diffuse rms granularity of the stocks whose datasheet charts it (gran.py, gen.py grain_table): standard deviation of the")
    out.append("// density R, G, B through a 48 um aperture, at D-min + kGrainTabD (i / (kGrainTabN - 1))^2")
    out.append("static const int kGrainTabN = %d;\nstatic const float kGrainTabD = %s;" % (GRAIN_N, cfloat(GRAIN_DMAX)))
    out.append("struct MeasuredGrain { const char* source; float sigma[3][kGrainTabN]; };")
    out.append("static const MeasuredGrain kMeasuredGrain[] = {")
    for src, t in grains:
        out.append('    {"%s",\n     {%s}},' % (src, ",\n      ".join(fmt(np.round(r, 5)) for r in t)))
    out.append("};\nstatic const int kNumMeasuredGrain = (int)(sizeof(kMeasuredGrain) / sizeof(kMeasuredGrain[0]));")
    report.append("exposure, all datasheet stocks, mean log2 error on held-out reflectances: root-polynomial %.3f (matrix %.3f)" % tuple(np.mean(model_err, 0)[::-1]))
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
               "    float viewRgb[9];             // 10^-(Q d) -> Rec.709 linear (M)\n"
               "    float refScale[3];            // Look-based reference negative: its printing density per print layer R, G, B\n"
               "                                  // (scaled so its grey scale prints neutral; see gen.py fit_print_neutral)\n};")
    out.append("static const MeasuredPrint kMeasuredPrints[] = {")
    for p in prints:
        out.append('    // %s\n    {"%s", "%s",\n     {%s,\n      %s,\n      %s},\n     %s,\n     %s,\n     %s},' % (
            p["name"], p["name"], p["id"], fmt(p["curves"][0]), fmt(p["curves"][1]), fmt(p["curves"][2]), fmt(p["Q"]), fmt(p["M"]),
            fmt(p["ref"])))
    out.append("};")
    out.append("static const int kNumMeasuredPrints = (int)(sizeof(kMeasuredPrints) / sizeof(kMeasuredPrints[0]));")
    out.append("static const MeasuredPrint& kPrint2383 = kMeasuredPrints[0];")
    out.append("\n} // namespace film")
    with open(os.path.join(ROOT, "src", "FilmProfiles.h"), "w") as f:
        f.write("\n".join(out) + "\n")
    print("\n".join(report))


if __name__ == "__main__":
    main()

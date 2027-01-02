#!/usr/bin/env python3
"""Measures the CoGem Pro test chart after the plug-in, and compares it with the CPU engine's reference.

  python3 measure.py check NAME=FILE ...      judge TIFF stills exported from Resolve against reference.json
  python3 measure.py reference CHARTDIR OUT   render the tests with the CPU engine: reference TIFFs + reference.json

NAME is one of curve_neg, curve_print, grain_neg, grain_print, halation (the settings are in TESTS). halation is measured as the
difference from curve_print, grain as the scatter inside the patches. Values are 10-bit codes, 0 .. 1023, full range.
Needs numpy and tifffile (and imagecodecs for LZW files).
"""
import json, os, subprocess, sys
import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..", "..")
OFF_G, OFF_H, CINEON = ["grainEnable=0"], ["halEnable=0"], ["physicalPrintStock=3"]
TESTS = {"curve_neg": OFF_G + OFF_H + CINEON, "curve_print": OFF_G + OFF_H, "grain_neg": OFF_H + CINEON, "grain_print": OFF_H,
         "halation": OFF_G}
FRAME_MM = 24.89                                # width of the film frame, Grain Gauge 35mm (src/FilmEngine.h kGaugeFrameMm)
TOL = {"curve": (2, 6), "grain": (0.10, 0.20), "size": (0.03, 0.06), "halation": (3, 6), "reach": (2, 4)}      # pass, fail beyond
REACH = 20                                      # codes: the glow's edge


def load(path):
    import tifffile
    a = tifffile.imread(path)
    a = a[..., :3].astype(np.float64)
    return a * (1023.0 / 65535 if a.max() > 1023 else (1023.0 / 255 if a.max() > 1.5 and a.max() <= 255 else 1023.0))


def box(a, r, inset=0.0):
    k = a.shape[1] / 3840.0
    x0, y0, x1, y1 = r; dx, dy = (x1 - x0) * inset, (y1 - y0) * inset
    return a[round((y0 + dy) * k):round((y1 - dy) * k), round((x0 + dx) * k):round((x1 - dx) * k)]


def patches(a, L): return np.array([box(a, p["rect"], 0.2).reshape(-1, 3).mean(0) for p in L["patches"]])
def colours(a, L): return np.array([box(a, p["rect"], 0.2).reshape(-1, 3).mean(0) for p in L["colours"]])


def ramp(a, L):
    b = box(a, L["ramp"]["rect"]); n, m = b.shape[0] // 4, b.shape[1] // 50          # away from the ends (edge effect of development)
    return b[n:-n, m:-m].mean(0)                                # one row: code by exposure


def scatter(a, L, aperture_um=None):
    """standard deviation in each patch; with an aperture, after averaging over a disc of that size on the film"""
    out = []
    for p in L["patches"]:
        b = box(a, p["rect"], 0.12)
        if aperture_um:
            r = aperture_um / 2 / (FRAME_MM * 1000 / a.shape[1]); m = int(np.ceil(r)) + 1
            g = (np.arange((2 * m + 1) * 8) + 0.5) / 8 - m - 0.5
            k = (g[None] ** 2 + g[:, None] ** 2 <= r * r).reshape(2 * m + 1, 8, 2 * m + 1, 8).mean((1, 3)); k /= k.sum()
            f = np.zeros(b.shape[:2]); f[:2 * m + 1, :2 * m + 1] = k; F = np.fft.rfft2(f)
            b = np.stack([np.fft.irfft2(np.fft.rfft2(b[..., c]) * F, b.shape[:2])[2 * m:, 2 * m:] for c in range(3)], -1)
        b = b.reshape(-1, 3)
        out.append(b.std(0))
    return np.array(out)


def reach(d, k):
    """distance (px at 3840) from the edge to where the glow falls under REACH for good; d: rows = px outwards"""
    out = []
    for c in range(3):
        w = np.nonzero(d[:, c] >= REACH)[0]
        out.append(0.0 if len(w) == 0 else (w[-1] + 1) / k)
    return out


def halation(on, off, L):
    d = on - off; k = on.shape[1] / 3840.0; R = {}
    for p in L["blocks"]:
        x0, y0, x1, y1 = [round(v * k) for v in p["rect"]]; n = round(100 * k); cy, cx, h = (y0 + y1) // 2, (x0 + x1) // 2, round(50 * k)
        sides = [d[cy - h:cy + h, x0 - n:x0].mean(0)[::-1], d[cy - h:cy + h, x1:x1 + n].mean(0), d[y0 - n:y0, cx - h:cx + h].mean(1)[::-1], d[y1:y1 + round(68 * k), cx - h:cx + h].mean(1)]
        e = {"inside": float(np.abs(box(d, p["rect"], 0.05)).max()), "outside": float(max(np.abs(s).max() for s in sides)),
             "reach": reach((sides[0] + sides[1]) / 2, k), "reach_R_sides": [reach(s, k)[0] for s in sides[:3]],
             "profile_px": [2, 4, 8, 12, 16, 20, 24, 32, 40, 48, 60]}
        m = (sides[0] + sides[1]) / 2
        e["profile"] = [[float(v) for v in m[min(int(q * k), n - 1)]] for q in e["profile_px"]]
        R["block%+g" % p["stops"]] = e

    def ring(c, r0, r1):
        m = int(np.ceil(r1 * k)) + 1; x, y = int(c[0] * k), int(c[1] * k); g = np.arange(-m, m + 1)
        q = np.hypot(g[None] + x + 0.5 - c[0] * k, g[:, None] + y + 0.5 - c[1] * k) / k
        return d[y - m:y + m + 1, x - m:x + m + 1][(q >= r0) & (q < r1)]

    def dot_reach(c, r):
        v = np.array([ring(c, r + i, r + i + 2).mean(0) for i in range(0, 62)]); return reach(v, 1.0)
    R["slits"] = {"profile_px": [2, 4, 8, 12, 16, 20, 24, 32, 40, 48, 60]}          # both sides, upper half on the dark background, lower half on 18 % grey
    for bg, (a, b) in {"dark": (960, 1240), "grey": (1320, 1600)}.items():
        R["slits"][bg] = []
        for p in L["slits"]:
            x0, x1, n = int(np.floor((p["cx"] - p["w"] / 2) * k)), int(np.ceil((p["cx"] + p["w"] / 2) * k)), round(80 * k); q = d[round(a * k):round(b * k)].mean(0)
            m = (q[x0 - n:x0][::-1] + q[x1:x1 + n]) / 2
            R["slits"][bg].append({"w": p["w"], "centre": float(np.abs(q[x0:x1]).max()), "reach": reach(m, k), "sides": abs(reach(q[x0 - n:x0][::-1], k)[0] - reach(q[x1:x1 + n], k)[0]),
                                   "profile": [[float(v) for v in m[int(t * k)]] for t in R["slits"]["profile_px"]]})
    R["lights"] = {p["name"]: {"reach": dot_reach(p["c"], p["d"] / 2), "glow": ring(p["c"], p["d"] / 2 + 8, p["d"] / 2 + 16).mean(0).tolist()} for p in L["lights"]}
    R["dots_reach_R"] = [[dot_reach(p["c"], p["d"] / 2)[0] for p in L["dots"] if p["stops"] == s] for s in sorted({p["stops"] for p in L["dots"]})]
    return R


def measure(imgs, L):
    M = {}
    for n in ("curve_neg", "curve_print"):
        if n in imgs: M[n] = {"patches": patches(imgs[n], L).tolist(), "ramp_min_step": float(np.diff(ramp(imgs[n], L), axis=0).min())}
    if "curve_print" in imgs: M["curve_print"]["colours"] = colours(imgs["curve_print"], L).tolist()
    for n in ("grain_neg", "grain_print"):
        if n in imgs: M[n] = {"mean": patches(imgs[n], L).tolist(), "std": scatter(imgs[n], L).tolist()}
    if "grain_neg" in imgs: M["grain_neg"]["rms48"] = (scatter(imgs["grain_neg"], L, 48) * 0.002 * 1000).tolist()       # 0.002 D per Cineon code
    if "halation" in imgs and "curve_print" in imgs: M["halation"] = halation(imgs["halation"], imgs["curve_print"], L)
    return M


def verdict(v, t): return "PASS" if v <= t[0] else ("CHECK" if v <= t[1] else "FAIL")


def compare(M, R):
    """list of (test, value, unit, verdict)"""
    o = []; A = np.array
    for n in ("curve_neg", "curve_print"):
        if n not in M: continue
        v = np.abs(A(M[n]["patches"]) - A(R[n]["patches"])).max(); o.append((n + ": patches, largest difference", v, "codes", verdict(v, TOL["curve"])))
        if "colours" in M[n]: v = np.abs(A(M[n]["colours"]) - A(R[n]["colours"])).max(); o.append((n + ": colours, largest difference", v, "codes", verdict(v, TOL["curve"])))
        v = -M[n]["ramp_min_step"]; o.append((n + ": ramp, largest step backwards", max(v, 0), "codes", verdict(v, (1, 2))))
    for n in ("grain_neg", "grain_print"):
        if n not in M: continue
        v = np.abs(A(M[n]["mean"]) - A(R[n]["mean"])).max(); o.append((n + ": patch means, largest difference", v, "codes", verdict(v, TOL["curve"])))
        m, r = A(M[n]["std"]), A(R[n]["std"]); w = r > 2                                       # patches with visible grain
        v = np.abs(m[w] / r[w] - 1).max(); o.append((n + ": grain amount, largest deviation", 100 * v, "%", verdict(v, TOL["grain"])))
        if "rms48" in M[n]:                                     # finer grain averages out more in the 48 um aperture; patches -3 .. +3
            q = [(A(x[n]["rms48"])[5:12] / A(x[n]["std"])[5:12]).mean() for x in (M, R)]; v = abs(q[0] / q[1] - 1)
            o.append((n + ": grain size (rms at 48 um / per pixel)", 100 * v, "%", verdict(v, TOL["size"])))
    if "halation" in M:
        m, r = M["halation"], R["halation"]
        o.append(("halation: +0.5 block, glow outside (must be none)", m["block+0.5"]["outside"], "codes", verdict(m["block+0.5"]["outside"], (1, 2))))
        v = max(m["block%+g" % s]["inside"] for s in (0.5, 3, 6)); o.append(("halation: change inside the blocks", v, "codes", verdict(v, (2, 6))))
        for s in (3, 6):
            b = "block%+g" % s
            v = np.abs(A(m[b]["profile"]) - A(r[b]["profile"])).max(); o.append(("halation: %s glow profile, largest difference" % b, v, "codes", verdict(v, TOL["halation"])))
            v = np.abs(A(m[b]["reach"]) - A(r[b]["reach"])).max(); o.append(("halation: %s reach R/G/B" % b, v, "px", verdict(v, TOL["reach"])))
            v = np.ptp(m[b]["reach_R_sides"]); o.append(("halation: %s left / right / top evenness" % b, v, "px", verdict(v, TOL["reach"])))
        for bg in ("dark", "grey"):
            a, b = m["slits"][bg], r["slits"][bg]; t = "halation: slits on %s, " % bg
            v = max(np.abs(A(x["profile"]) - A(y["profile"])).max() for x, y in zip(a, b)); o.append((t + "glow profile, largest difference", v, "codes", verdict(v, TOL["halation"])))
            v = max(np.abs(A(x["reach"]) - A(y["reach"])).max() for x, y in zip(a, b)); o.append((t + "reach R/G/B", v, "px", verdict(v, TOL["reach"])))
            v = max(abs(x["centre"] - y["centre"]) for x, y in zip(a, b)); o.append((t + "change inside, difference", v, "codes", verdict(v, (2, 6))))
            v = max(x["sides"] for x in a); o.append((t + "left / right evenness", v, "px", verdict(v, TOL["reach"])))
            v = max([0.0] + [x["reach"][0] - y["reach"][0] for x, y in zip(a, a[1:])]); o.append((t + "reach shrinks as the slit widens", v, "px", verdict(v, TOL["reach"])))          # levels off from 16 px on
        v = max(np.abs(A(m["lights"][c]["reach"]) - A(r["lights"][c]["reach"])).max() for c in "WRGB"); o.append(("halation: coloured lights, reach", v, "px", verdict(v, TOL["reach"])))
        v = np.abs(A(m["dots_reach_R"]) - A(r["dots_reach_R"])).max(); o.append(("halation: points, reach of R", v, "px", verdict(v, TOL["reach"])))
    return o


def render(chart, out, W, args, exe):
    H = W * 9 // 16
    subprocess.check_call([exe, str(W), str(H), chart, out, "7"] + args)           # 7 = the Vision3 500T Look, what a new node starts with
    return np.fromfile(out, "<f4").reshape(H, W, 4)[..., :3].astype(float)


if __name__ == "__main__":
    if sys.argv[1] == "reference":
        from make_chart import write_tiff
        src, out = sys.argv[2], sys.argv[3]; os.makedirs(out, exist_ok=True)
        L = json.load(open(os.path.join(src, "layout.json"))); exe = os.path.join(src, "render_look"); ref = {}
        subprocess.check_call(["g++", "-std=c++14", "-O2", "-pthread", os.path.join(ROOT, "tools/docs/render_look.cpp"), "-o", exe])
        for W, n in ((3840, "UHD"), (1920, "HD")):
            im = {}
            for t, a in TESTS.items():
                v = render(os.path.join(src, "chart_%s.f32" % n), os.path.join(src, "tmp.f32"), W, a, exe)
                write_tiff(os.path.join(out, "ref_%s_%s.tif" % (n, t)), v); im[t] = np.round(np.clip(v, 0, 1) * 65535) * (1023.0 / 65535)
            ref[n] = measure(im, L)
        json.dump({"layout": L, "reference": ref}, open(os.path.join(HERE, "reference.json"), "w"))
    else:
        J = json.load(open(os.path.join(HERE, "reference.json"))); im = {}
        for a in sys.argv[2:]:
            n, f = a.split("=", 1)
            if n not in TESTS: sys.exit("unknown test %s; use %s" % (n, ", ".join(TESTS)))
            im[n] = load(f)
        sizes = {v.shape[:2] for v in im.values()}
        if len(sizes) != 1 or next(iter(sizes)) not in ((2160, 3840), (1080, 1920)): sys.exit("the stills must all be 3840x2160 or all 1920x1080, got %s" % sizes)
        if "halation" in im and "curve_print" not in im: sys.exit("ERROR  halation is judged against the same node with halation off: add curve_print=FILE (nothing was judged)")
        res = compare(measure(im, J["layout"]), J["reference"]["UHD" if next(iter(sizes))[1] == 3840 else "HD"])
        for t, v, u, r in res: print("%-5s  %-58s %8.2f %s" % (r, t, v, u))
        sys.exit(any(r == "FAIL" for *_, r in res))

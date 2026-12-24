"""CoGem Pro - modulation transfer function (MTF) charts of the datasheets -> data/mtf.json.

python3 -I tools/filmdata/mtf.py <folder with the datasheet PDFs> [--png <folder>]   # --png: overlays to check the reading

Every chart is log-log: spatial frequency (cycles/mm) against response (%). The axes are calibrated from the chart's frame,
whose edges are about the first and last labelled values (Kodak: 1..600 c/mm, 1..200 %; Fujifilm: 1..200 c/mm, 2..150 %),
then refitted to the chart's own grid lines (each snapped to its round value: 'grid' in the report gives the lines used and
the largest residual, log10).
Per-layer charts (R / G / B: Status M, read through the red / green / blue filter, i.e. the cyan / magenta / yellow dye
layers) name their curves with letters next to the curve ends; a chart without them gives its order ('order': top to bottom
at the right-hand end, checked against the rendered page). Single-curve charts (black-and-white, and the Fujifilm sheets,
which chart one diffuse-visual curve) are stored as 'N'.

Vector charts are read from the page's own paths (as extract.py); raster-only charts (Vision3 250D / 50D, Double-X,
Provia 100F, C200) are followed from a seed on each curve (follow), or snapped to guides read off the chart where curves cross
(rastrace.guided), in the image's own pixels, after the thin grid lines are whited out.
"""
import json
import os
import sys

import numpy as np
import pymupdf

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import rastrace  # noqa: E402
import vecdig  # noqa: E402

KODAK = dict(x=(1.0, 600.0), y=(1.0, 200.0))
FUJI = dict(x=(1.0, 200.0), y=(2.0, 150.0))
# Fujifilm Professional Data Guide: two films a page, so 'clip' names the chart's area; its grid lines are drawn by hand (up to 8 %
# off the frame's log scale), so each is taken at its printed value and the axes run straight (in log) from line to line
FUJI_GUIDE = dict(x=(1.0, 200.0), y=(5.0, 150.0), xlines=(5, 10, 20, 50, 100), ylines=(100, 70, 50, 30, 20, 10, 7))
GRID = (1, 2, 3, 4, 5, 6, 7, 8, 9)   # the 1-2-..-9 x decade values a grid line can sit on

CHARTS = [
    # vector, per layer (letters as text next to the curve ends, or 'order' read off the rendered page)
    dict(id="kodak_5219", file="VISION3-500T-Color-Negative-Film-7219-TECHNICAL-DATA.pdf", page=3, axes=KODAK,
         order="RGB", note="letters drawn as outlines: order top to bottom at 80 c/mm read off the page (R, G, B)"),
    dict(id="kodak_5213", file="km_VISION-200T-Sellsheet_US_4PG-EN.pdf", page=3, axes=KODAK),
    dict(id="kodak_portra160", file="ka_e4051_portra_160.pdf", page=4, axes=KODAK),
    dict(id="kodak_portra400", file="e4050_portra_400.pdf", page=4, axes=KODAK),
    dict(id="kodak_portra800", file="ka_e4040_portra_800.pdf", page=5, axes=KODAK),
    dict(id="kodak_ektar100", file="ka_e4046_ektar_100.pdf", page=4, axes=KODAK),
    dict(id="kodak_e100", file="e4000_ektachrome_100.pdf", page=3, axes=KODAK),
    # vector, one curve
    dict(id="kodak_tmax100", file="ka_f4016_TMax_100.pdf", page=8, axes=KODAK, mono=True),
    dict(id="kodak_tmax400", file="ka_f4043_tmax_400.pdf", page=7, axes=KODAK, mono=True),
    dict(id="kodak_trix400", file="ka_f4017_trix_320400.pdf", page=7, axes=KODAK, mono=True),
    dict(id="fuji_velvia50", file="velvia50.pdf", page=7, axes=FUJI, mono=True),
    dict(id="fuji_pro400h", file="FUJICOLOR_PRO_400H.pdf", page=8, axes=FUJI, mono=True),
    dict(id="fuji_astia100f", file="astia.pdf", page=8, axes=FUJI, mono=True),
    dict(id="fuji_pro160ns", file="pro160ns.pdf", page=8, axes=FUJI, mono=True),
    dict(id="kodak_p3200", file="p3200.pdf", page=7, axes=KODAK, mono=True),
    # the sheets of these three chart no MTF: the Professional Data Guide does
    dict(id="fuji_velvia100", file="fuji_professional_data_guide_AF3-207U.pdf", page=24, axes=FUJI_GUIDE, mono=True, clip=(319, 402, 438, 499)),
    dict(id="fuji_reala100", file="fuji_professional_data_guide_AF3-207U.pdf", page=31, axes=FUJI_GUIDE, mono=True, clip=(319, 402, 438, 499)),
    dict(id="fuji_superia400", file="fuji_professional_data_guide_AF3-207U.pdf", page=33, axes=FUJI_GUIDE, mono=True, clip=(27, 402, 146, 499)),
    # raster (image xref, None: the page's only image; seeds: (x, y) image pixels on each curve where the curves are apart,
    # read from the dark runs of that pixel column; xmax: last column, left of the letters)
    dict(id="kodak_5207", file="km_VISION3-250D-Technical-Data-EN.pdf", page=3, axes=KODAK, raster=10,
         seeds=dict(B=(400, 141), G=(400, 149), R=(400, 171)), xmax=497),
    # Vision3 50D: the three curves cross twice (B / R near 35 c/mm, B / G near 55 c/mm), which a tracer cannot follow:
    # guides read off the chart (image pixels; through each crossing the line that keeps its slope), snapped to the line
    dict(id="kodak_5203", file="km_VISION3_50D_5203_TI-2657_Technical-Data_EN.pdf", page=3, axes=KODAK, raster=10,
         guides=dict(
             G=[(198, 134), (300, 137), (366, 137), (378, 140), (390, 146), (402, 153), (414, 161), (426, 169.5), (444, 183.5),
                (450, 188.5), (462, 201), (468, 213), (474, 220), (480, 227), (486, 236), (492, 249.5), (498, 260.5), (504, 272.5),
                (508, 281)],
             B=[(198, 134), (300, 138), (330, 140), (348, 145), (360, 149), (372, 154), (384, 160.5), (402, 171), (408, 174.5),
                (420, 182), (432, 190), (444, 197), (450, 201), (462, 210), (468, 214.5), (474, 218.5), (480, 227), (486, 236),
                (492, 240), (498, 246.5), (504, 253.5), (508, 258)],
             R=[(198, 134), (300, 137), (366, 137), (378, 144), (390, 151.5), (402, 159.5), (414, 169.5), (420, 176), (426, 181.5),
                (432, 188), (438, 194), (444, 201.5), (450, 209), (456, 217), (462, 226), (468, 237), (474, 245.5), (480, 257),
                (486, 272), (492, 284), (498, 297.5), (504, 311), (508, 320)])),
    dict(id="kodak_5222", file="DOUBLEX-Technical-Data-EN.pdf", page=2, axes=KODAK, raster=None, mono=True, seeds=dict(N=(450, 174))),
    dict(id="fuji_provia100f", file="FUJICHROME_PROVIA_100F.pdf", page=6, axes=FUJI, raster=54, mono=True, invert=True,
         seeds=dict(N=(600, 122)), xmax=720),
    dict(id="fuji_c200", file="c200.pdf", page=6, axes=FUJI, raster=681, mono=True, ink=100, half=True,   # black lines on grey
         seeds=dict(N=(575, 108)), xmax=736),
]


def calib(fr, axes):
    """page / pixel frame (x0, y0, x1, y1) -> functions to data (log axes; y grows downwards on the page)."""
    x0, y0, x1, y1 = fr
    (fa, fb), (ra, rb) = axes["x"], axes["y"]
    lfa, lfb, lra, lrb = np.log10(fa), np.log10(fb), np.log10(ra), np.log10(rb)
    fx = lambda x: 10 ** (lfa + (np.asarray(x) - x0) / (x1 - x0) * (lfb - lfa))
    fy = lambda y: 10 ** (lra + (y1 - np.asarray(y)) / (y1 - y0) * (lrb - lra))
    return fx, fy


def nearest_round(lv):
    dec = np.floor(lv + 1e-6)
    cand = [np.log10(g) + dec for g in GRID] + [dec + 1.0]
    return min(cand, key=lambda c: abs(lv - c))


def refine(frame, axes, xs, ys, tol=0.05):
    """Refits each axis to the grid lines: every long straight line inside the frame that lies within tol (log10) of a round
    value under the frame calibration is snapped to it, and position -> log value is fitted by least squares, dropping the
    worst line until every one fits within 0.01 (at least 3 lines per axis, else the frame calibration stays). Returns the functions to data and (lines used, all lines, largest
    residual in log10)."""
    fx, fy = calib(frame, axes)
    used, res, fits = 0, 0.0, []
    for pos, f in ((xs, fx), (ys, fy)):
        P, V = [], []
        for q in pos:
            lv = float(np.log10(f(q))); r = nearest_round(lv)
            if abs(lv - r) < tol:
                P.append(q); V.append(r)
        P, V = np.array(P, float), np.array(V, float)
        while len(P) >= 3:                    # drop the worst line (a box or a note's underline) until all fit within 0.01
            A = np.column_stack([np.ones(len(P)), P]); c = np.linalg.lstsq(A, V, rcond=None)[0]
            e = np.abs(A @ c - V)
            if e.max() < 0.01:
                break
            P, V = np.delete(P, e.argmax()), np.delete(V, e.argmax())
        if len(P) >= 3:
            res = max(res, float(e.max())); used += len(P)
            fits.append(lambda q, c=c: 10 ** (c[0] + c[1] * np.asarray(q)))
        else:
            fits.append(f)
    return fits[0], fits[1], (used, len(xs) + len(ys), res)


def labelled(frame, axes, xs, ys):
    """Axes through grid lines of known values (left to right, top to bottom) and the frame's edges, straight in log between them."""
    x0, y0, x1, y1 = frame
    if len(xs) != len(axes["xlines"]) or len(ys) != len(axes["ylines"]):
        raise RuntimeError("expected %d x %d grid lines, found %d x %d" % (len(axes["xlines"]), len(axes["ylines"]), len(xs), len(ys)))
    (fa, fb), (ra, rb) = axes["x"], axes["y"]
    px, vx = [x0] + xs + [x1], np.log10([fa, *axes["xlines"], fb])
    py, vy = [y0] + ys + [y1], np.log10([rb, *axes["ylines"], ra])
    ideal_x, ideal_y = calib(frame, axes)
    off = max(np.abs(np.log10(ideal_x(np.array(px))) - vx).max(), np.abs(np.log10(ideal_y(np.array(py))) - vy).max())
    return (lambda q: 10 ** np.interp(q, px, vx)), (lambda q: 10 ** np.interp(q, py, vy)), (len(xs) + len(ys), len(xs) + len(ys), float(off))


# ---------------------------------------------------------------------------------------------------------------- vector
def vector_chart(pg, ch):
    title = pg.search_for("Modulation") + pg.search_for("MODULATION") + pg.search_for("MTF")
    drs = pg.get_drawings()
    if "clip" in ch:                          # one of several charts on the page: only what is drawn inside this area
        area = pymupdf.Rect(ch["clip"]) + (-1, -1, 1, 1)
        drs = [dr for dr in drs if dr["rect"] in area]
    curves = []
    for dr in drs:
        if (dr.get("width") or 0) < 0.6:
            continue
        for run in vecdig.polyline(dr):
            if len(run) < 8 or np.ptp(run[:, 0]) < 40 or np.ptp(run[:, 1]) < 3:
                continue
            x, y = run[:, 0].min(), run[:, 1].min()
            if "clip" in ch or any(t.y1 - 5 < y < t.y1 + 200 and t.x0 - 150 < x < t.x1 + 150 for t in title):
                curves.append(run)
    if not curves:
        raise RuntimeError("no curves near the MTF title")
    allp = np.vstack(curves)
    frame = None                              # smallest drawn rectangle around all curves
    for dr in drs:
        P = []
        for it in dr["items"]:
            if it[0] == "l":
                P += [(it[1].x, it[1].y), (it[2].x, it[2].y)]
            elif it[0] == "re":
                P += [(it[1].x0, it[1].y0), (it[1].x1, it[1].y1)]
        if not P:
            continue
        P = np.array(P)
        r = (P[:, 0].min(), P[:, 1].min(), P[:, 0].max(), P[:, 1].max())
        if r[2] - r[0] < (80 if "clip" in ch else 100) or r[3] - r[1] < (60 if "clip" in ch else 80):
            continue
        if r[0] <= allp[:, 0].min() + 1 and r[2] >= allp[:, 0].max() - 1 and r[1] <= allp[:, 1].min() + 1 and r[3] >= allp[:, 1].max() - 1:
            if frame is None or (r[2] - r[0]) * (r[3] - r[1]) < (frame[2] - frame[0]) * (frame[3] - frame[1]):
                frame = r
    vx, hy = set(), set()                     # grid lines inside the frame
    w, h = frame[2] - frame[0], frame[3] - frame[1]
    for dr in drs:
        for it in dr["items"]:
            if it[0] != "l":
                continue
            a, b = it[1], it[2]
            if abs(a.x - b.x) < 0.2 and frame[0] + 0.5 < a.x < frame[2] - 0.5 and abs(a.y - b.y) > 0.5 * h:
                vx.add(round(a.x, 2))
            if abs(a.y - b.y) < 0.2 and frame[1] + 0.5 < a.y < frame[3] - 0.5 and abs(a.x - b.x) > 0.5 * w:
                hy.add(round(a.y, 2))
    if "xlines" in ch["axes"]:
        fx, fy, gerr = labelled(frame, ch["axes"], sorted(vx), sorted(hy))
    else:
        fx, fy, gerr = refine(frame, ch["axes"], sorted(vx), sorted(hy))
    # one run per curve: drop runs that repeat another (same path drawn twice)
    uniq = []
    for r in sorted(curves, key=lambda r: -len(r)):
        if not any(abs(r[:, 0].max() - u[:, 0].max()) < 0.5 and abs(r[np.argmax(r[:, 0]), 1] - u[np.argmax(u[:, 0]), 1]) < 0.5 for u in uniq):
            uniq.append(r)
    ends = [(r[np.argmax(r[:, 0])][0], r[np.argmax(r[:, 0])][1]) for r in uniq]
    if ch.get("mono"):
        if len(uniq) != 1:
            raise RuntimeError("expected one curve, found %d" % len(uniq))
        names = ["N"]
    elif "order" in ch:
        names = [None] * len(uniq)
        for k, i in enumerate(sorted(range(len(uniq)), key=lambda i: ends[i][1])):
            names[i] = ch["order"][k]
    else:                                     # letters R / G / B as text: nearest to each curve's end
        letters = [(wd[4], 0.5 * (wd[0] + wd[2]), 0.5 * (wd[1] + wd[3])) for wd in pg.get_text("words")
                   if wd[4] in ("R", "G", "B") and frame[0] < wd[0] < frame[2] + 20 and frame[1] < wd[1] < frame[3]]
        if len(letters) != len(uniq):
            raise RuntimeError("found %d letters for %d curves" % (len(letters), len(uniq)))
        names = [None] * len(uniq)            # letters and curve ends in the same top-to-bottom order
        for L, i in zip(sorted(letters, key=lambda t: t[2]), sorted(range(len(uniq)), key=lambda i: ends[i][1])):
            names[i] = L[0]
    if sorted(names) != sorted(set(names)):
        raise RuntimeError("curve names not unique: %s" % names)
    out = {}
    for n, r in zip(names, uniq):
        o = np.argsort(r[:, 0])
        out[n] = np.column_stack([fx(r[o, 0]), fy(r[o, 1])])
    return dict(frame=[float(v) for v in frame], grid_err=gerr, curves=out, page_pts={n: r for n, r in zip(names, uniq)})


# ---------------------------------------------------------------------------------------------------------------- raster
def raster_image(doc, pg, ch):
    xref = ch["raster"]
    if xref is None:                          # the page's only image
        xref = pg.get_images()[0][0]
    pix = pymupdf.Pixmap(doc, xref)
    if pix.alpha and pix.n == 1:              # an alpha mask (Fujifilm): the drawn lines are the opaque pixels
        a = np.frombuffer(pix.samples, np.uint8).reshape(pix.height, pix.width)
        img = (255 - a) if ch.get("invert") else a
    else:
        if pix.n - pix.alpha != 1:
            pix = pymupdf.Pixmap(pymupdf.csGRAY, pix)
        img = np.frombuffer(pix.samples, np.uint8).reshape(pix.height, pix.width, pix.n)[:, :, 0]
    if "ink" in ch:                           # lines darker than 'ink' on a tinted ground
        img = np.where(img < ch["ink"], 0, 255).astype(np.uint8)
    if ch.get("half"):                        # a large image: at half size its lines are as thin as the others'
        H, W = img.shape[0] // 2 * 2, img.shape[1] // 2 * 2
        img = img[:H, :W].reshape(H // 2, 2, W // 2, 2).mean((1, 3)).astype(np.uint8)
    return np.ascontiguousarray(img)


def raster_frame(img, thr=128):
    """the frame: the outermost long dark row / column runs"""
    d = img < thr
    H, W = d.shape
    rows = [y for y in range(H) if d[y].sum() > 0.6 * W]
    cols = [x for x in range(W) if d[:, x].sum() > 0.5 * H]
    def edge(v, first):
        grp = [v[0]] if first else [v[-1]]
        for t in (v[1:] if first else v[-2::-1]):
            if abs(t - grp[-1]) == 1:
                grp.append(t)
            else:
                break
        return float(np.mean(grp))
    fr = (edge(cols, True), edge(rows, True), edge(cols, False), edge(rows, False))
    inner_c = [x for x in cols if fr[0] + 3 < x < fr[2] - 3]
    inner_r = [y for y in rows if fr[1] + 3 < y < fr[3] - 3]
    return fr, inner_c, inner_r


def centres(v):
    out, grp = [], []
    for t in v:
        if grp and t - grp[-1] > 1:
            out.append(float(np.mean(grp))); grp = []
        grp.append(t)
    if grp:
        out.append(float(np.mean(grp)))
    return out


def degrid(img, fr, inner_c, inner_r, thr=128):
    """white-out the grid: in each grid row (column) the dark runs no thicker than the grid line itself; where a curve
    crosses or runs along it the run is thicker and stays"""
    img = img.copy()
    d = img < thr
    for lines, axis in ((inner_r, 0), (inner_c, 1)):
        for g in centres(lines):
            g = int(round(g))
            n = img.shape[1] if axis == 0 else img.shape[0]
            for t in range(n):
                line = d[:, t] if axis == 0 else d[t, :]
                if not line[g]:
                    continue
                a = g
                while a > 0 and line[a - 1]:
                    a -= 1
                b = g
                while b < len(line) - 1 and line[b + 1]:
                    b += 1
                if b - a + 1 <= 4:
                    if axis == 0:
                        img[a:b + 1, t] = 255
                    else:
                        img[t, a:b + 1] = 255
    return img


def follow(img, x0, y0, step, x_end, ymin, ymax, thr=128, win=4.0, thick=5, gap=80):
    """column by column from (x0, y0): the dark run nearest the predicted y (a run thicker than one line: two lines touching
    or a steep stretch, taken at the prediction clamped into it); columns without one (a grid line whited out under the
    curve) continue the prediction, up to gap columns. Returns the observed points only."""
    def near(x, y):
        runs = [0.5 * (a + b) for a, b in rastrace.dark_runs(img[:, x], thr)]
        return min(runs, key=lambda c: abs(c - y)) if runs else y
    pts = [(x0, float(y0))]
    slope = (near(x0 + 3 * step, y0) - near(x0 - 3 * step, y0)) / 6.0   # the seed's own slope, per column in 'step'
    x, miss = x0, 0
    while (x - x_end) * step < 0 and miss < gap:
        x += step
        pred = pts[-1][1] + slope * abs(x - pts[-1][0])
        best, bd, thin_ = None, 1e9, True
        th = thick + 1.5 * abs(slope)             # a steep line is a longer run in its column
        for a, b in rastrace.dark_runs(img[:, x], thr):
            if b < ymin or a > ymax:
                continue
            cand = min(max(pred, a), b) if b - a + 1 > th else 0.5 * (a + b)
            if abs(cand - pred) < bd:
                best, bd, thin_ = cand, abs(cand - pred), b - a + 1 <= th
        if best is None or bd > win + abs(slope) * 1.5:
            miss += 1
            continue
        if thin_:
            ns = (best - pts[-1][1]) / abs(x - pts[-1][0])
            slope = 0.7 * slope + 0.3 * ns
        pts.append((x, best)); miss = 0
    return pts


def raster_chart(doc, pg, ch):
    img = raster_image(doc, pg, ch)
    fr, inner_c, inner_r = raster_frame(img)
    fx, fy, gerr = refine(fr, ch["axes"], centres(inner_c), centres(inner_r))
    img = degrid(img, fr, inner_c, inner_r)
    names, paths = [], []
    for nm, gd in sorted(ch.get("guides", {}).items()):
        gx, gy = np.array(gd, float).T
        pts = rastrace.guided(img, lambda x: float(np.interp(x, gx, gy)), int(gx[0]), int(gx[-1]), tol=2.0, thr=128,
                              ymin=int(fr[1]) + 2, ymax=int(fr[3]) - 2, thick=5)
        names.append(nm); paths.append(np.array(pts, float))
    for nm, (sx, sy) in sorted(ch.get("seeds", {}).items()):
        lo, hi = int(fr[0]) + 3, ch.get("xmax", int(fr[2]) - 3)
        pts = follow(img, sx, sy, -1, lo, int(fr[1]) + 2, int(fr[3]) - 2)[::-1] + follow(img, sx, sy, +1, hi, int(fr[1]) + 2, int(fr[3]) - 2)[1:]
        names.append(nm); paths.append(np.array(pts, float))
    out = {}
    for nm, p in zip(names, paths):
        o = np.argsort(p[:, 0])
        out[nm] = np.column_stack([fx(p[o, 0]), fy(p[o, 1])])
    return dict(frame=[float(v) for v in fr], grid_err=gerr, curves=out, img=img, img_pts={nm: p for nm, p in zip(names, paths)})


def thin(c, n=40):
    """resample on n log-spaced frequencies within the curve's range"""
    lf = np.log10(c[:, 0]); lr = np.log10(np.maximum(c[:, 1], 1e-3))
    o = np.argsort(lf); lf, lr = lf[o], lr[o]
    keep = np.concatenate([[True], np.diff(lf) > 1e-6]); lf, lr = lf[keep], lr[keep]
    q = np.linspace(lf[0], lf[-1], n)
    return [[round(float(10 ** a), 3), round(float(10 ** b), 2)] for a, b in zip(q, np.interp(q, lf, lr))]


def main():
    folder = sys.argv[1]
    png = sys.argv[sys.argv.index("--png") + 1] if "--png" in sys.argv else None
    here = os.path.dirname(os.path.abspath(__file__))
    out = {}
    for ch in CHARTS:
        doc = pymupdf.open(os.path.join(folder, ch["file"]))
        pg = doc[ch["page"] - 1]
        r = raster_chart(doc, pg, ch) if "raster" in ch else vector_chart(pg, ch)
        cur = {k: thin(v) for k, v in sorted(r["curves"].items())}
        out[ch["id"]] = dict(file=ch["file"], page=ch["page"], kind="raster" if "raster" in ch else "vector",
                             axes=dict(x=list(ch["axes"]["x"]), y=list(ch["axes"]["y"])), grid_lines_used=list(r["grid_err"][:2]), grid_residual_log10=round(r["grid_err"][2], 4),
                             note=ch.get("note", ""), curves=cur)
        def at(c, f):
            c = np.array(c)
            return float(np.interp(np.log10(f), np.log10(c[:, 0]), c[:, 1])) if c[0, 0] <= f <= c[-1, 0] else float("nan")
        print("%-16s %-6s grid %d/%d res %.4f  " % ((ch["id"], out[ch["id"]]["kind"]) + tuple(r["grid_err"])) +
              "  ".join("%s: %.1f-%.0f c/mm  5:%.0f 20:%.0f 40:%.0f" % (k, v[0][0], v[-1][0], at(v, 5), at(v, 20), at(v, 40)) for k, v in cur.items()))
        if png:
            os.makedirs(png, exist_ok=True)
            from PIL import Image, ImageDraw
            col = dict(R=(255, 0, 0), G=(0, 170, 0), B=(0, 0, 255), N=(255, 0, 255))
            if "img" in r:
                im = Image.fromarray(r["img"]).convert("RGB"); dr = ImageDraw.Draw(im)
                for k, p in r["img_pts"].items():
                    dr.line([tuple(q) for q in p], fill=col[k], width=2)
            else:
                z = 4.0
                fr = r["frame"]
                clip = pymupdf.Rect(fr[0] - 30, fr[1] - 20, fr[2] + 30, fr[3] + 25) & pg.rect
                pix = pg.get_pixmap(matrix=pymupdf.Matrix(z, z), clip=clip)
                im = Image.frombytes("RGB", (pix.width, pix.height), pix.samples); dr = ImageDraw.Draw(im)
                for k, p in r["page_pts"].items():
                    dr.line([((q[0] - clip.x0) * z, (q[1] - clip.y0) * z) for q in p], fill=col[k], width=3)
            im.save(os.path.join(png, ch["id"] + ".png"))
    with open(os.path.join(here, "data", "mtf.json"), "w") as f:
        json.dump(out, f, indent=1)


if __name__ == "__main__":
    main()

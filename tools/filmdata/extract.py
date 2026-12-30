"""CoGem Pro - extracts characteristic, spectral-sensitivity and spectral-dye-density curves from manufacturer datasheets.

Usage: python3 -I extract.py <datasheet folder> [source id ...]
Writes data/<id>.json (the digitized curves, in data units) for each source in sources.py. The PDFs are not redistributed;
sources.py records each one's URL so the data can be regenerated and checked.

Characteristic curves: x in stops relative to the normal exposure of an 18 % grey (from the chart's camera-stop axis, the
datasheet's Log H Ref, or the ISO speed point - see sources.py), y in density.
Spectral sensitivity: log10 sensitivity vs wavelength (nm). Spectral dye density: diffuse density vs wavelength.
"""
import json
import os
import sys

import numpy as np
import pymupdf

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import vecdig  # noqa: E402
import rastrace  # noqa: E402
from sources import SOURCES, PUSH  # noqa: E402

LOG2_10 = 3.321928094887362


def _cal(page, ch, axis):
    """Linear page -> value map for one axis: two reference points ('xcal' / 'ycal'), the frame's edges ('xr' / 'yr':
    values at left, right / top, bottom), or a fit to the numeric tick labels ('xband' / 'yband', by default the strip below
    / left of the frame)."""
    f = ch.get("frame") or ch.get("plot")
    if axis + "cal" in ch:
        (p0, v0), (p1, v1) = ch[axis + "cal"]
    elif axis + "r" in ch and f:
        a, b = ch[axis + "r"]
        (p0, v0), (p1, v1) = ((f[0], a), (f[2], b)) if axis == "x" else ((f[1], a), (f[3], b))
    else:
        band = ch.get(axis + "band") or ((f[0] - 12, f[3] - 2, f[2] + 12, f[3] + 16) if axis == "x" else (f[0] - 30, f[1] - 8, f[0] + 1, f[3] + 8))
        k, b, r, _ = vecdig.fit_axis(page, band, axis)
        return k, b, r
    k = (v1 - v0) / (p1 - p0)
    return k, v0 - k * p0, 0.0


def chart_runs(page, ch):
    """Vector paths of one chart in data units: {drawing index: [run (N x 2)]}."""
    kx, bx, rx = _cal(page, ch, "x")
    ky, by, ry = _cal(page, ch, "y")
    f = ch.get("frame") or ch.get("plot")
    clip = pymupdf.Rect(f[0] - 2, f[1] - 2, f[2] + 2, f[3] + 2)
    out = {}
    for i, d in vecdig.drawings(page, clip, ch.get("min_items", 8)):
        if "map" in ch and i not in ch["map"]:
            continue
        if "draws" in ch and i not in ch["draws"]:
            continue
        if "map" not in ch and "draws" not in ch:
            if not clip.contains(d["rect"]) or d.get("color") is None or d["rect"].width > (f[2] - f[0]) + 1.5 and d["rect"].height > (f[3] - f[1]) - 1:
                continue
            if d.get("dashes") and "[]" not in str(d.get("dashes")) and not ch.get("dashed_ok"):
                continue
        if d.get("fill") is not None and (d.get("color") is None or not ch.get("join")) and "map" not in ch and "draws" not in ch:
            continue
        runs = [vecdig.to_data(r, kx, bx, ky, by) for r in vecdig.polyline(d) if len(r) >= 2]
        if runs:
            out[i] = runs
    return out, (rx * abs(1 / kx) if kx else 0, ry)


def join_pieces(runs_by_draw, tol=0.02, min_span=0.0):
    """Curves drawn as many short pieces (one drawing each): chain pieces whose ends meet (tol in data units, relative to
    the x span of all pieces) into whole curves. Returns {chain index: [run]} like chart_runs."""
    pieces = [r for rr in runs_by_draw.values() for r in rr if len(r) >= 2]
    if not pieces:
        return {}
    allx = np.concatenate([p[:, 0] for p in pieces]); ally = np.concatenate([p[:, 1] for p in pieces])
    sx, sy = max(np.ptp(allx), 1e-9), max(np.ptp(ally), 1e-9)
    norm = lambda a, b: np.hypot((a[0] - b[0]) / sx, (a[1] - b[1]) / sy)
    pieces = [p if p[0, 0] <= p[-1, 0] else p[::-1] for p in pieces]
    used = [False] * len(pieces)
    chains = []
    for i in range(len(pieces)):
        if used[i]:
            continue
        used[i] = True
        chain = pieces[i]
        grown = True
        while grown:
            grown = False
            for j in range(len(pieces)):
                if used[j]:
                    continue
                p = pieces[j]
                if norm(chain[-1], p[0]) < tol:
                    chain = np.vstack([chain, p[1:]]); used[j] = True; grown = True
                elif norm(p[-1], chain[0]) < tol:
                    chain = np.vstack([p[:-1], chain]); used[j] = True; grown = True
        if np.ptp(chain[:, 0]) >= min_span:
            chains.append(chain)
    return {i: [c] for i, c in enumerate(chains)}


def assign(runs_by_draw, ch, kind):
    """Map drawings to channels: explicit ch['map'] {draw index: key}, or automatic: characteristic curves of a negative by
    density (B highest, then G, R), of a reversal / print by exposure position; sensitivities by mean wavelength (B, G, R);
    dyes by peak wavelength (Y, M, C)."""
    if "map" in ch:
        return {k: np.vstack([r for i2, rr in runs_by_draw.items() if i2 == i for r in rr]) for i, k in ch["map"].items() if i in runs_by_draw}
    items = [(i, np.vstack(rr)) for i, rr in runs_by_draw.items()]
    if ch.get("split_runs"):                                   # several curves drawn as subpaths of one drawing
        items = [((i, j), r) for i, rr in runs_by_draw.items() for j, r in enumerate(rr) if np.ptp(r[:, 0]) >= ch.get("min_span", 0.0)]
        uniq = []                                              # a subpath drawn twice (out and back): keep one
        for it in items:
            c = vecdig.clean_curve(it[1])
            if not any(np.abs(np.interp(c[:, 0], *vecdig.clean_curve(u[1]).T) - c[:, 1]).mean() < 1e-3 * max(np.ptp(c[:, 1]), 1e-6)
                       and abs(c[0, 0] - u[1][:, 0].min()) < 1e-3 * np.ptp(c[:, 0]) + 1e-6 for u in uniq):
                uniq.append(it)
        items = uniq
    if kind == "char":
        if ch.get("mono"):
            if len(items) != 1:
                raise ValueError("mono chart: %d curves, pick one with 'map'" % len(items))
            return {"N": items[0][1]}
        if len(items) != 3:
            raise ValueError("expected 3 curves, found %d (%s)" % (len(items), [i for i, _ in items]))
        lo = max(it[1][:, 0].min() for it in items); hi = min(it[1][:, 0].max() for it in items)
        grid = np.linspace(lo, hi, 50)

        def key(it):                                           # mean density on a common exposure grid
            c = vecdig.clean_curve(it[1])
            return float(np.interp(grid, c[:, 0], c[:, 1]).mean())
        items.sort(key=key, reverse=True)
        return dict(zip("BGR", [xy for _, xy in items]))
    if kind == "sens":
        if ch.get("mono"):
            return {"N": items[0][1]} if len(items) == 1 else {"N": np.vstack([xy for _, xy in items])}
        items.sort(key=lambda it: np.mean(it[1][:, 0]))
        if len(items) != 3:
            raise ValueError("expected 3 sensitivity curves, found %d (%s)" % (len(items), [i for i, _ in items]))
        return dict(zip("BGR", [xy for _, xy in items]))
    if kind == "dyes" and len(items) == 3 and ch.get("single_dyes"):  # three single dyes: named by peak in gen.py
        return {"D%d" % j: xy for j, (_, xy) in enumerate(items)}
    if kind == "dyes" and ch.get("split_runs") and len(items) == 2:   # mid-scale neutral above D-min
        lo = max(it[1][:, 0].min() for it in items); hi = min(it[1][:, 0].max() for it in items)
        grid = np.linspace(lo, hi, 50)
        items.sort(key=lambda it: float(np.interp(grid, *vecdig.clean_curve(it[1]).T).mean()), reverse=True)
        return {"N": items[0][1], "Dmin": items[1][1]}
    raise ValueError("chart needs an explicit drawing map")


def char_curve(xy, ch, monotone):
    c = vecdig.clean_curve(xy, monotone)
    if ch.get("xunit") == "logH":
        ref = ch["logHref"] if "logHref" in ch else np.log10(14.5 / ch["iso"])   # Kodak's Log H Ref convention: 14.5 / ISO
        c[:, 0] = (c[:, 0] - ref) * LOG2_10                    # stops from the grey
    elif ch.get("xunit") == "logH_rel":                         # relative log H only (Ilford): grey from the ISO speed point
        c[:, 0] = (c[:, 0] - grey_rel(c)) * LOG2_10            # stops from the grey
    return c


def grey_rel(c):
    """Relative log H of the grey on a curve charted without absolute exposure: the ISO speed point (D-min + 0.1, at 0.8 / ISO)
    plus log10(14.5 / 0.8), i.e. the grey at 14.5 / ISO as for the Kodak sheets. c: clean, monotone curve."""
    fog = float(c[:, 1].min())
    i = int(np.argmax(c[:, 1] >= fog + 0.1))                   # first point above the speed density
    (x0, y0), (x1, y1) = c[i - 1], c[i]
    return float(x0 + (fog + 0.1 - y0) * (x1 - x0) / (y1 - y0)) + np.log10(14.5 / 0.8)


def sens_curve(runs):
    """Upper envelope on a 1 nm grid of a layer's runs (a layer's curve may be drawn in pieces or with a second branch)."""
    if isinstance(runs, np.ndarray):
        runs = [runs]
    lo = int(np.ceil(min(r[:, 0].min() for r in runs))); hi = int(np.floor(max(r[:, 0].max() for r in runs)))
    wl = np.arange(lo, hi + 1)
    v = np.full(len(wl), -np.inf)
    for r in runs:
        for (x0, y0), (x1, y1) in zip(r[:-1], r[1:]):
            if abs(x1 - x0) > 25:                              # a jump between pieces, not a drawn segment
                continue
            a, b = int(np.ceil(min(x0, x1))), int(np.floor(max(x0, x1)))
            for w in range(a, b + 1):
                t = 0.0 if x1 == x0 else (w - x0) / (x1 - x0)
                v[w - lo] = max(v[w - lo], y0 + t * (y1 - y0))
    ok = np.isfinite(v)
    return np.column_stack([wl[ok], v[ok]])


FADE = 0.3                                                     # log H (data units) a continued curve takes to join the others


def extend_curve(xy, others):
    """A curve drawn only where it stands apart (a reversal's B curve ends where it merges with the others): beyond its drawn x
    range the mean of the other curves (data units) continues it, offset to meet it at its end; the offset fades out within FADE."""
    c = vecdig.clean_curve(np.asarray(xy, float))
    o = [vecdig.clean_curve(np.asarray(v, float)) for v in others]
    lo = max(v[0, 0] for v in o); hi = min(v[-1, 0] for v in o)
    grid = np.linspace(lo, hi, 400)
    mean = np.mean([np.interp(grid, v[:, 0], v[:, 1]) for v in o], axis=0)
    add = []
    for side, x_end in ((-1, c[0, 0]), (+1, c[-1, 0])):
        sel = grid < x_end if side < 0 else grid > x_end
        if sel.any():
            off = (c[0, 1] if side < 0 else c[-1, 1]) - float(np.interp(x_end, grid, mean))
            add.append(np.column_stack([grid[sel], mean[sel] + off * np.clip(1.0 - np.abs(grid[sel] - x_end) / FADE, 0.0, 1.0)]))
    return np.vstack([c] + add) if add else c


def mask_curve(img, x_lo, x_hi, y_lo, y_hi, jump=25.0):
    """One curve per image (stencil masks: each colour of a chart is its own 1-bit image), followed from the right end to the
    left: in each column the ink run nearest the last point taken (the topmost one to start), its centre; runs farther than
    'jump' pixels (legend samples, text) are skipped. Dashed curves leave gaps. Returns [(x, y)] in pixels."""
    pts, prev = [], None
    for x in range(x_hi, x_lo - 1, -1):
        ys = np.nonzero(img[y_lo:y_hi + 1, x] > 128)[0]
        if not len(ys):
            continue
        cs = [y_lo + 0.5 * (r[0] + r[-1]) for r in np.split(ys, np.nonzero(np.diff(ys) > 1)[0] + 1)]
        c = cs[0] if prev is None else min(cs, key=lambda v: abs(v - prev))
        if prev is not None and abs(c - prev) > jump:
            continue
        pts.append((x, c)); prev = c
    return pts[::-1]


def blackbody(w, K):
    w = np.asarray(w, float) * 1e-9
    return w ** -5 / np.expm1(1.4387769e-2 / (w * K))


def extract_vector(src, folder):
    out = {"id": src["id"], "name": src["name"], "url": src.get("url"), "notes": src.get("notes", "")}
    for part in ("char", "sens", "dyes"):
        ch = src.get(part)
        if not ch or ch.get("raster"):
            continue
        doc = pymupdf.open(os.path.join(folder, ch.get("file", src.get("file"))))
        runs, cal = chart_runs(doc[ch["page"]], ch)
        if ch.get("join"):
            runs = join_pieces(runs, min_span=ch.get("min_span", 0.0))
            if "chains" in ch:                                 # pick / name chains after joining
                runs = {i: runs[i] for i in ch["chains"]}
        if "pick_run" in ch:                                   # one of several curves drawn as subpaths of one drawing
            runs = {i: [rr[ch["pick_run"]]] for i, rr in runs.items()}
        if "chain_map" in ch:                                  # joined chains -> channels (a layer may have several)
            curves = {}
            for i, k in ch["chain_map"].items():
                curves.setdefault(k, []).extend(runs[i])
        else:
            curves = assign(runs, ch, part)
            if part == "sens":
                curves = {k: [xy] for k, xy in curves.items()}
                if "map" in ch:                                # keep a drawing's runs apart (no zig-zag between pieces)
                    curves = {}
                    for i, k in ch["map"].items():
                        if i in runs:
                            curves.setdefault(k, []).extend(runs[i])
        res = {}
        for k, xy in curves.items():
            if part != "sens" and isinstance(xy, list):
                xy = np.vstack(xy)
            if part == "char" and k in ch.get("extend", {}):
                xy = extend_curve(xy, [np.vstack(curves[o]) if isinstance(curves[o], list) else curves[o] for o in ch["extend"][k]])
            if part == "char":
                c = char_curve(xy, ch, ch.get("monotone", "up"))
                c[:, 0] += ch.get("xshift_ch", {}).get(k, 0.0)
                res[k] = c.tolist()
            elif part == "sens":
                c = sens_curve(xy)
                if "source_K" in ch:                           # a spectrogram to a light source: divide it out (equal-energy)
                    c[:, 1] -= np.log10(blackbody(c[:, 0], ch["source_K"]) / blackbody(560.0, ch["source_K"]))
                res[k] = c.tolist()
            else:
                res[k] = vecdig.clean_curve(xy).tolist()
        out[part] = res
        out[part + "_meta"] = {kk: vv for kk, vv in ch.items() if kk in ("xunit", "logHref", "iso", "note", "density", "illuminant")}
        out[part + "_meta"]["calibration_residual"] = [float(cal[0]), float(cal[1])]
    return out


def rendered(doc, ch):
    """A chart to trace as an image although it is not one image (split into strips, or its lines drawn as filled outlines): the
    page rectangle ch['render'] = (x0, y0, x1, y1, zoom) as grey pixels, and ch with its positions (given in page units)
    converted to those pixels."""
    x0, y0, x1, y1, z = ch["render"]
    pix = doc[ch["page"]].get_pixmap(matrix=pymupdf.Matrix(z, z), clip=pymupdf.Rect(x0, y0, x1, y1), colorspace=pymupdf.csGRAY)
    img = np.frombuffer(pix.samples, np.uint8).reshape(pix.height, pix.stride)[:, :pix.width].astype(float)
    X, Y = (lambda v: (v - x0) * z), (lambda v: (v - y0) * z)
    c = dict(ch)
    c["xcal"] = tuple((X(p), v) for p, v in ch["xcal"]); c["ycal"] = tuple((Y(p), v) for p, v in ch["ycal"])
    for k, f in (("seeds", Y), ("mask_rows", Y), ("mask_cols", X)):
        if k in ch:
            c[k] = [f(v) for v in ch[k]]
    for k, f in (("ymin", Y), ("ymax", Y), ("seed_x", X)):
        if k in ch:
            c[k] = int(round(f(ch[k])))
    if "frame_px" in ch:
        a, b, cc, d = ch["frame_px"]
        c["frame_px"] = (X(a), Y(b), X(cc), Y(d))
    return img, c


def fill_path(pts, gx, gy, gap=3):
    """Traced points (pixels) completed with the rough path (gx, gy) in the columns more than 'gap' away from any of them."""
    x = np.arange(np.ceil(gx.min()), np.floor(gx.max()) + 1)
    t = np.array([p[0] for p in pts], float)
    far = np.array([np.min(np.abs(t - v)) > gap for v in x])
    return sorted([tuple(p) for p in pts] + list(zip(x[far], np.interp(x[far], gx, gy))))


def extract_raster(src, folder, part, out):
    """Raster chart: snap-to-line digitizing along a path read off the chart (see rastrace.guided)."""
    from PIL import Image
    ch = src[part]
    doc = pymupdf.open(os.path.join(folder, ch.get("file", src.get("file"))))
    if ch.get("mode") == "mask":                               # one stencil mask per curve (see mask_curve)
        (px0, wx0), (px1, wx1) = ch["xcal"]
        (py0, vy0), (py1, vy1) = ch["ycal"]
        res = {}
        for xref, k in ch["masks"].items():
            pix = pymupdf.Pixmap(doc, xref)
            img = np.frombuffer(pix.samples, np.uint8).reshape(pix.height, pix.width, -1)[:, :, -1].astype(float)
            fx0, fy0, fx1, fy1 = ch["frame_px"]
            pts = np.array(mask_curve(img, int(fx0) + 2, int(fx1) - 2, int(fy0) + 2, int(fy1) - 2), float)
            d = np.column_stack([wx0 + (pts[:, 0] - px0) * (wx1 - wx0) / (px1 - px0), vy0 + (pts[:, 1] - py0) * (vy1 - vy0) / (py1 - py0)])
            if "xlim" in ch and k in ch["xlim"]:
                d = d[(d[:, 0] >= ch["xlim"][k][0]) & (d[:, 0] <= ch["xlim"][k][1])]
            res[k] = d
        if part == "char":
            for k, oo in ch.get("extend", {}).items():         # in order: a curve continued may continue another
                res[k] = extend_curve(res[k], [res[o] for o in oo])
            res = {k: char_curve(v, ch, ch.get("monotone", "up")).tolist() for k, v in res.items()}
        elif part == "sens":
            res = {k: sens_curve(v).tolist() for k, v in res.items()}
        else:
            res = {k: vecdig.clean_curve(v).tolist() for k, v in res.items()}
        out[part] = res
        out[part + "_meta"] = {"raster": True, "note": ch.get("note", ""),
                               **{kk: vv for kk, vv in ch.items() if kk in ("xunit", "logHref", "iso", "density", "illuminant")}}
        return
    if "render" in ch:
        img, ch = rendered(doc, ch)
    else:
        pix = pymupdf.Pixmap(doc, ch["xref"])
        if pix.n > 3:
            pix = pymupdf.Pixmap(pymupdf.csRGB, pix)
        img = np.asarray(Image.frombytes("RGB" if pix.n == 3 else "L", (pix.width, pix.height), pix.samples).convert("L")).astype(float)
    (px0, wx0), (px1, wx1) = ch["xcal"]
    (py0, vy0), (py1, vy1) = ch["ycal"]
    X = lambda w: px0 + (np.asarray(w, float) - wx0) * (px1 - px0) / (wx1 - wx0)
    Y = lambda v: py0 + (np.asarray(v, float) - vy0) * (py1 - py0) / (vy1 - vy0)
    Wf = lambda x: wx0 + (x - px0) * (wx1 - wx0) / (px1 - px0)
    Vf = lambda y: vy0 + (y - py0) * (vy1 - vy0) / (py1 - py0)
    res = {}
    if ch.get("mode") == "parallel":                           # negative characteristic curves: never cross
        fx0, fy0, fx1, fy1 = ch["frame_px"]
        seeds = ch.get("seeds")                                # rows in column seed_x, top to bottom (default: the lowest 3)
        # paths: a rough path per curve (data units) to snap to; seeds: rows of the curves in column seed_x, each followed both ways
        cs = [rastrace.guided(img, lambda x, g=np.array(g, float): float(np.interp(Wf(x), g[:, 0], Y(g[:, 1]))), int(np.ceil(X(g[0][0]))),
                              int(X(g[-1][0])), tol=ch.get("tol", 4), thr=ch.get("thr", 150), ymin=int(fy0) + 3, ymax=int(fy1) - 3,
                              thick=ch.get("thick", 4), mask_rows=ch.get("mask_rows", ()))
              for g in ch["paths"]] if "paths" in ch else rastrace.track_parallel(img, ch.get("seed_x", int(fx0) + 100), len(seeds) if seeds else 3, int(fx0) + 3, int(fx1) - 3,
                                     thr=ch.get("thr", 150), ymin=int(fy0) + 3, ymax=int(fy1) - 3, seeds=seeds,
                                     mask_rows=ch.get("mask_rows", ()), maxrun=ch.get("maxrun", 12))
        if ch.get("fill"):                                     # where the curve is merged with another the path itself fills in
            cs = [fill_path(c, X(np.array(g, float)[:, 0]), Y(np.array(g, float)[:, 1])) for c, g in zip(cs, ch["paths"])]
        if ch.get("mono"):                                     # black-and-white: one curve ('pick': which of the seeded ones)
            if "blend" in ch:                                  # between two charted development times: (curve, curve, weight)
                i, j, w = ch["blend"]
                a, b = (np.array(cs[q], float) for q in (i, j))
                x = np.arange(max(a[0, 0], b[0, 0]), min(a[-1, 0], b[-1, 0]) + 1)
                cs = [np.column_stack([x, (1.0 - w) * np.interp(x, a[:, 0], a[:, 1]) + w * np.interp(x, b[:, 0], b[:, 1])]).tolist()]
            else:
                cs = [cs[ch.get("pick", 0)]]
        if "xlim" in ch:                                       # the drawn curve's x extent (data units): past it the
            cs = [[(x, y) for x, y in c if ch["xlim"][0] <= Wf(x) <= ch["xlim"][1]] for c in cs]   # tracer would follow grid lines
        for k, c in zip("N" if ch.get("mono") else "BGR", cs):  # top (smallest row) = highest density = B
            c = np.array(c, float)
            d = np.column_stack([Wf(c[:, 0]), Vf(c[:, 1])])
            res[k] = char_curve(d, ch, "up").tolist()
        out[part] = res
        out[part + "_meta"] = {"raster": True, "note": ch.get("note", ""),
                               **{kk: vv for kk, vv in ch.items() if kk in ("xunit", "logHref", "iso", "density", "illuminant")}}
        if ch.get("xunit") == "logH_rel":
            out[part + "_meta"]["grey_logH_rel"] = round(grey_rel(vecdig.clean_curve(d, "up")), 4)
        return
    if ch.get("mode") == "column":                             # one curve, no grid (Ilford wedge spectrograms): column centres
        fx0, fy0, fx1, fy1 = ch["frame_px"]
        m = ch.get("margin", 3)
        pts = rastrace.column_centres(img, int(fx0) + m, int(fx1) - m, int(fy0) + m, int(fy1) - m, thr=ch.get("thr", 128))
        d = np.array([(Wf(x), Vf(y)) for x, y in pts])
        if "source_K" in ch:                                   # charted to a light source: divide it out (equal-energy)
            bb = lambda w: (np.asarray(w, float) * 1e-9) ** -5 / np.expm1(1.4387769e-2 / (np.asarray(w, float) * 1e-9 * ch["source_K"]))
            d[:, 1] -= np.log10(bb(d[:, 0]) / bb(560.0))
        res["N"] = sens_curve(d).tolist()
        out[part] = res
        out[part + "_meta"] = {"raster": True, "note": ch.get("note", "")}
        return
    for k, an in ch["guides"].items():
        an = np.array(an, float)
        gx, gy = X(an[:, 0]), Y(an[:, 1])
        guide = lambda x, gx=gx, gy=gy: float(np.interp(x, gx, gy))
        pts = rastrace.guided(img, guide, int(np.ceil(gx.min())), int(np.floor(gx.max())), tol=ch.get("tol", 5),
                              ymin=ch.get("ymin", 0), ymax=ch.get("ymax"), mask_rows=ch.get("mask_rows", ()), thr=ch.get("thr", 140),
                              thick=ch.get("thick", 4))
        pts = [(x, y) for x, y in pts if all(abs(x - g) > ch.get("mask_w", 1) for g in ch.get("mask_cols", ()))]
        d = np.array([(Wf(x), Vf(y)) for x, y in pts])
        # a point far off the guide is another line at a crossing: drop it
        g = np.interp(d[:, 0], an[:, 0], an[:, 1])
        d = d[np.abs(d[:, 1] - g) <= ch.get("reject", 0.06)]
        # where nothing was traced (grid lines, crossings) the guide fills in; such points are listed
        grid = np.arange(np.ceil(an[0, 0]), np.floor(an[-1, 0]) + 1)
        filled = []
        traced = np.interp(grid, d[:, 0], d[:, 1])
        for i, w in enumerate(grid):
            if np.min(np.abs(d[:, 0] - w)) > 2.5:
                traced[i] = np.interp(w, an[:, 0], an[:, 1]); filled.append(float(w))
        for w, v in ch.get("manual", {}).get(k, []):           # read by eye where a grid line covers the curve
            traced[int(round(w - grid[0]))] = v; filled.append(float(w))
        if "source_K" in ch:                                   # charted to a light source: divide it out (equal-energy)
            traced = traced - np.log10(blackbody(grid, ch["source_K"]) / blackbody(560.0, ch["source_K"]))
        res[k] = np.column_stack([grid, traced]).tolist()
        out.setdefault(part + "_filled", {})[k] = filled
    out[part] = res
    out[part + "_meta"] = {"raster": True, "note": ch.get("note", "")}


def extract_push(src, how, folder):
    """The characteristic curves of one stock at its other development times (sources.PUSH), x in stops from the same grey as
    the stock's own curve (a sheet with relative exposure: its own curve's grey for all of them)."""
    def read(over):
        s = dict(src, char=dict(src["char"], **over))
        s.pop("sens", None); s.pop("dyes", None)
        if not s["char"].get("raster"):
            return extract_vector(s, folder)
        out = {}
        extract_raster(s, folder, "char", out)
        return out
    ref = read({}).get("char_meta", {}).get("grey_logH_rel")
    res = {}
    for key, over in how.get("charts", how.get("frames")).items():
        o = read(over)
        dx = 0.0 if ref is None else (o["char_meta"]["grey_logH_rel"] - ref) * LOG2_10
        res[key] = {k: [[x + dx, d] for x, d in v] for k, v in o["char"].items()}
    stops = how.get("stops")
    if stops is not None and not isinstance(stops, dict):
        stops = {p: stops ** (p / 2.0) for p in (-2, -1, 1, 2)}
    return {"kind": "frames" if "frames" in how else "times", "stops": stops, "note": how["note"], "curves": [[k, v] for k, v in sorted(res.items())]}


def main():
    folder = sys.argv[1]
    want = set(sys.argv[2:])
    here = os.path.dirname(os.path.abspath(__file__))
    push_file = os.path.join(here, "data", "push.json")
    push = json.load(open(push_file)) if os.path.exists(push_file) else {}
    for src in SOURCES:
        if want and src["id"] not in want:
            continue
        if src["id"] in PUSH:
            push[src["id"]] = extract_push(src, PUSH[src["id"]], folder)
            with open(push_file, "w") as f:
                json.dump(push, f, indent=0)
        out = extract_vector(src, folder)
        for part in ("char", "sens", "dyes"):
            if src.get(part, {}).get("raster"):
                extract_raster(src, folder, part, out)
        for part in ("char", "sens", "dyes"):
            if part in out:
                print("%-16s %-5s %s" % (src["id"], part, {k: (round(v[0][0], 2), round(v[-1][0], 2), len(v)) for k, v in out[part].items()}))
        with open(os.path.join(here, "data", src["id"] + ".json"), "w") as f:
            json.dump(out, f, indent=0)


if __name__ == "__main__":
    main()

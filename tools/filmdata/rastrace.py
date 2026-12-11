"""CoGem Pro - line tracer for raster-only datasheet charts (used where a datasheet has no vector curves).

A curve is followed column by column from a seed: in each column the dark runs (connected dark pixels) are found and the one
nearest the position predicted from the recent slope is taken. Where two lines touch or cross, their runs merge; there the
tracer keeps its predicted path and its slope, so it leaves the crossing on its own line. Axes are calibrated by the caller
from the chart's grid / tick positions (pixel -> data, linear).
"""
import numpy as np


def dark_runs(col, thr):
    d = col < thr
    runs, start = [], None
    for i, v in enumerate(d):
        if v and start is None:
            start = i
        elif not v and start is not None:
            runs.append((start, i - 1)); start = None
    if start is not None:
        runs.append((start, len(d) - 1))
    return runs


def trace(img, x0, y0, step, x_end, thr=140, win=5.0, ymin=0, ymax=None, thick=4, steep=None):
    """Follows the line through (x0, y0) towards x_end (step +1 / -1). Returns [(x, y)] in pixels.
    steep: optional y range (lo, hi); a run longer than 'thick' reaching it is taken as a steep stretch, not a crossing."""
    ymax = img.shape[0] - 1 if ymax is None else ymax
    pts = [(x0, float(y0))]
    x, slope, miss = x0, 0.0, 0
    while (x - x_end) * step < 0:
        x += step
        pred = pts[-1][1] + slope * abs(x - pts[-1][0])
        runs = [r for r in dark_runs(img[:, x], thr) if ymin <= r[1] and r[0] <= ymax]
        best, bd, brun = None, 1e9, None
        for a, b in runs:
            cand = min(max(pred, a), b) if b - a + 1 > thick else 0.5 * (a + b)
            if abs(cand - pred) < bd:
                best, bd, brun = cand, abs(cand - pred), (a, b)
        lim = win + abs(slope) * 1.2 + 2 * miss
        if best is None or bd > lim:
            miss += 1
            if miss > 6:
                break
            continue
        a, b = brun
        if b - a + 1 > thick:                 # merged with another line (or steep): follow the prediction, keep the slope
            if b - a > 3 * thick and abs(slope) > 1.5:
                best = b if slope > 0 else a  # steep: leave the run at its far end
                slope = (best - pts[-1][1]) / abs(x - pts[-1][0])
        else:
            ns = (best - pts[-1][1]) / abs(x - pts[-1][0])
            slope = 0.7 * slope + 0.3 * ns
        pts.append((x, best)); miss = 0
    return pts


def trace_both(img, x0, y0, xlo, xhi, **kw):
    left = trace(img, x0, y0, -1, xlo, **kw)
    right = trace(img, x0, y0, +1, xhi, **kw)
    return sorted(set(left + right))


def candidates(img, x, thr, ymin, ymax, thick):
    out = []
    for a, b in dark_runs(img[:, x], thr):
        if b < ymin or a > ymax:
            continue
        if b - a + 1 <= thick:
            out.append(0.5 * (a + b))
        else:                                  # merged lines or a steep stretch: every pixel is a candidate
            out.extend(float(y) for y in range(a, b + 1))
    return out


def beam(img, x0, y0, step, x_end, thr=140, ymin=0, ymax=None, thick=4, width=60, jump=12.0, gap=6):
    """Beam search for the smoothest dark path from (x0, y0): cost = sum of squared slope changes; columns with no candidate
    near a path continue it straight (at most 'gap' columns)."""
    ymax = img.shape[0] - 1 if ymax is None else ymax
    paths = [(0.0, [(x0, float(y0))], 0.0, 0)]      # cost, points, slope, misses
    x = x0
    while (x - x_end) * step < 0:
        x += step
        cand = candidates(img, x, thr, ymin, ymax, thick)
        nxt = []
        for cost, pts, s, miss in paths:
            px, py = pts[-1]
            dx = abs(x - px)
            pred = py + s * dx
            ext = False
            for c in cand:
                if abs(c - pred) <= jump * dx:
                    ns = (c - py) / dx
                    nxt.append((cost + (ns - s) ** 2 * (4.0 if len(pts) > 2 else 0.2), pts + [(x, c)], ns, 0)); ext = True
            if not ext and miss < gap:
                nxt.append((cost + 0.5, pts, s, miss + 1))
        if not nxt:
            break
        nxt.sort(key=lambda t: t[0])
        seen, paths = set(), []
        for t in nxt:                                  # dedupe on the current end point
            key = (round(t[1][-1][1]), t[3])
            if key in seen:
                continue
            seen.add(key); paths.append(t)
            if len(paths) >= width:
                break
    return paths[0][1]


def beam_both(img, x0, y0, xlo, xhi, **kw):
    return sorted(set(beam(img, x0, y0, -1, xlo, **kw) + beam(img, x0, y0, +1, xhi, **kw)))


def guided(img, guide, x_lo, x_hi, tol=10.0, thr=140, ymin=0, ymax=None, thick=4, mask_rows=()):
    """Snap-to-line digitizing: guide(x) is a rough path (pixels) read off the chart through the crossings; in each column the
    dark pixel candidate nearest to it (and to the previous point) within tol is taken. Columns with none are skipped."""
    ymax = img.shape[0] - 1 if ymax is None else ymax
    pts, prev = [], None
    for x in range(x_lo, x_hi + 1):
        g = guide(x)
        t = tol + 2.0 * abs(guide(x + 1) - guide(x - 1))     # steep stretches: the guide is less exact in y
        best, bc = None, 1e9
        for c in candidates(img, x, thr, ymin, ymax, thick):
            if any(abs(c - m) <= 2.0 for m in mask_rows):     # a horizontal grid line, not the curve
                continue
            cost = abs(c - g) + (0.5 * abs(c - prev) if prev is not None else 0.0)
            if abs(c - g) <= t and cost < bc:
                best, bc = c, cost
        if best is not None:
            pts.append((x, best)); prev = best
    return pts


def track_parallel(img, x_seed, n, x_lo, x_hi, thr=140, ymin=0, ymax=None, win=6.0, seeds=None, mask_rows=(), maxrun=12):
    """n curves that never cross (e.g. a negative's R, G, B characteristic curves): seeded with the lowest n dark runs in
    column x_seed (or given seed rows), each is followed to both sides, taking the run nearest its predicted row (linear
    prediction from its last points). Dotted curves leave gaps; text and labels are not followed. mask_rows: horizontal grid
    lines (a thin run on one is not a candidate); maxrun: longest run taken (curves that merge give longer runs). Returns n
    point lists."""
    ymax = img.shape[0] - 1 if ymax is None else ymax

    def centres(x):
        return [0.5 * (a + b) for a, b in dark_runs(img[:, x], thr) if a >= ymin and b <= ymax and b - a < maxrun
                and not (b - a < 3 and any(abs(0.5 * (a + b) - m) <= 1.5 for m in mask_rows))]
    if seeds is None:
        c = sorted(centres(x_seed), reverse=True)[:n]       # rows grow downwards: the lowest n
        seeds = sorted(c)
    curves = [[(x_seed, s)] for s in seeds]
    for step, end in ((1, x_hi), (-1, x_lo)):
        last = [list(c) for c in curves]
        for k in range(n):
            pts = [(x_seed, seeds[k])]
            x, miss = x_seed, 0
            while (x - end) * step < 0:
                x += step
                if len(pts) >= 3:
                    (xa, ya), (xb, yb) = pts[-3], pts[-1]
                    pred = yb + (yb - ya) / (xb - xa) * (x - xb)
                else:
                    pred = pts[-1][1]
                cand = [c for c in centres(x) if abs(c - pred) <= win + 1.5 * miss]
                if not cand:
                    miss += 1
                    if miss > 25:
                        break
                    continue
                y = min(cand, key=lambda c: abs(c - pred))
                pts.append((x, y)); miss = 0
            if step > 0:
                curves[k] = pts
            else:
                curves[k] = sorted(pts[1:] + curves[k])
    return curves


def column_centres(img, x_lo, x_hi, y_lo, y_hi, thr=128):
    """One curve on a chart with no grid inside the frame (y_lo .. y_hi): in each column, the centre of the longest dark run.
    A steep stretch gives a long run whose centre is the line's centre at that column. Returns [(x, y)] in pixels."""
    pts = []
    for x in range(x_lo, x_hi + 1):
        ys = np.nonzero(img[y_lo:y_hi + 1, x] < thr)[0]
        if len(ys):
            runs = np.split(ys, np.nonzero(np.diff(ys) > 1)[0] + 1)
            r = max(runs, key=len)
            pts.append((x, y_lo + 0.5 * (r[0] + r[-1])))
    return pts

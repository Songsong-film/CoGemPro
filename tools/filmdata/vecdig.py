"""CoGem Pro - vector digitizer for manufacturer datasheet charts (PDF).

Reads the chart's own vector paths (PyMuPDF get_drawings) and maps them to data units with a linear axis calibration fitted to
the chart's numeric tick labels. Nothing is traced from pixels here; raster-only charts are handled by rastrace.py.
"""
import re
import numpy as np
import pymupdf

NUM = re.compile(r"^[-−–]?\d+(\.\d+)?$")


def _num(s):
    return float(s.replace("−", "-").replace("–", "-"))


def bezier(p0, p1, p2, p3):
    size = np.hypot(p3.x - p0.x, p3.y - p0.y)
    n = max(12, int(np.ceil(size / 4.0)) + 1)                  # a point every 4 pt or closer: long segments are not cut to chords
    t = np.linspace(0.0, 1.0, n)[:, None]
    P = [np.array([p.x, p.y]) for p in (p0, p1, p2, p3)]
    return (1 - t) ** 3 * P[0] + 3 * (1 - t) ** 2 * t * P[1] + 3 * (1 - t) * t ** 2 * P[2] + t ** 3 * P[3]


def polyline(d):
    """Sample one drawing's items into a list of point runs (a new run where the path jumps)."""
    runs, cur = [], []
    for it in d["items"]:
        if it[0] == "l":
            seg = np.array([[it[1].x, it[1].y], [it[2].x, it[2].y]])
        elif it[0] == "c":
            seg = bezier(it[1], it[2], it[3], it[4])
        else:
            continue
        if cur and np.hypot(*(cur[-1] - seg[0])) > 0.6:
            runs.append(np.array(cur)); cur = []
        if cur:
            seg = seg[1:]
        cur.extend(list(seg))
    if cur:
        runs.append(np.array(cur))
    return runs


def drawings(page, clip, min_items=1):
    out = []
    for i, d in enumerate(page.get_drawings()):
        if not d["rect"].intersects(clip) or len(d["items"]) < min_items:
            continue
        out.append((i, d))
    return out


def fit_axis(page, band, coord, log=False):
    """Linear map from page coordinate (label centre, 'x' or 'y') to the label's value, from numeric words in band."""
    pts = []
    x0, y0, x1, y1 = band
    for w in page.get_text("words", clip=pymupdf.Rect(*band)):
        cx, cy = 0.5 * (w[0] + w[2]), 0.5 * (w[1] + w[3])
        if NUM.match(w[4]) and x0 <= cx <= x1 and y0 <= cy <= y1:
            pts.append((cx if coord == "x" else cy, _num(w[4])))
    if len(pts) < 2:
        raise ValueError("no tick labels in %s" % (band,))
    a = np.array(pts)
    v = np.log10(a[:, 1]) if log else a[:, 1]
    A = np.vstack([a[:, 0], np.ones(len(a))]).T
    k, b = np.linalg.lstsq(A, v, rcond=None)[0]
    res = np.abs(A @ [k, b] - v)
    if res.max() > 0.04 * (v.max() - v.min()):          # a stray label: drop the worst and refit once
        keep = res < res.max()
        k, b = np.linalg.lstsq(A[keep], v[keep], rcond=None)[0]
        res = np.abs(A[keep] @ [k, b] - v[keep])
    return k, b, float(res.max()), pts


def to_data(run, kx, bx, ky, by):
    return np.column_stack([run[:, 0] * kx + bx, run[:, 1] * ky + by])


def clean_curve(xy, monotone=None):
    """Sort by x, merge duplicates; monotone='up'/'down' removes small reversals (line joins)."""
    xy = xy[np.argsort(xy[:, 0], kind="stable")]
    ux, inv = np.unique(np.round(xy[:, 0], 5), return_inverse=True)
    uy = np.array([xy[inv == i, 1].mean() for i in range(len(ux))])
    if monotone == "up":
        uy = np.maximum.accumulate(uy)
    elif monotone == "down":
        uy = np.minimum.accumulate(uy)
    return np.column_stack([ux, uy])

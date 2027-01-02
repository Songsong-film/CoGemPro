"""CoGem Pro - diffuse rms granularity charts of the Kodak Vision3 sheets -> data/granularity.json.

python3 -I tools/filmdata/gran.py <folder with the datasheet PDFs> [--png <folder>]   # --png: overlays to check the reading

Each chart shows, against log exposure (0 .. 5 in steps of 0.25: 21 points), the film's density R, G, B (left axis, linear)
and its granularity sigma D R, G, B (right axis, log, 0.001 at the bottom of the frame): the standard deviation of the density
read through a 48 um round aperture. Stored: sigma D x 1000 against the density of the same layer above its D-min, which is what
the engine needs (FilmEngine.h grainDensity); the exposure axis is relative and drops out.

Vector chart (200T): the page's own paths. Raster charts (500T, 250D, 50D): the granularity lines are dotted, dashed or touch each
other, so they are read as a line through 21 knots: rough knots read off the chart ('grain', image pixels) are refined by least
squares against the dark pixels close to the line. The density lines are followed from a seed (mtf.follow), or read the same way
('density') where a granularity line crosses them at a small angle.
"""
import json
import os
import sys

import numpy as np
import pymupdf

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mtf  # noqa: E402
import rastrace  # noqa: E402
import vecdig  # noqa: E402

STEPS = np.arange(21) * 0.25                  # log exposure of the sheets' step tablet
K2 = lambda *v: [0.5 * t for t in v]          # knots read off the image at twice its size

CHARTS = [
    dict(id="kodak_5219", file="VISION3-500T-Color-Negative-Film-7219-TECHNICAL-DATA.pdf", page=3, raster=8, top=225.5,
         density=dict(B=K2(747, 745, 746, 744, 733, 713, 683, 640, 592, 543, 500, 455, 408, 368, 320, 281, 240, 202, 172, 150, 130)),
         seeds=dict(G=(329, 246), R=(329, 327)),
         grain=dict(B=K2(610, 610, 608, 608, 601, 595, 593, 603, 625, 643, 652, 653, 651, 647, 647, 650, 668, 682, 696, 712, 727),
                    G=K2(770, 767, 768, 760, 738, 705, 692, 715, 741, 746, 765, 774, 768, 759, 755, 761, 767, 776, 783, 796, 800),
                    R=K2(806, 807, 805, 802, 780, 745, 726, 742, 769, 779, 790, 796, 787, 787, 795, 795, 801, 808, 811, 815, 806))),
    dict(id="kodak_5207", file="km_VISION3-250D-Technical-Data-EN.pdf", page=3, raster=8, top=226.0,
         seeds=dict(B=(329, 196), G=(329, 254), R=(329, 332)),
         grain=dict(B=K2(717, 704, 714, 708, 684, 670, 678, 678, 697, 706, 702, 701, 691, 696, 703, 712, 721, 733, 747, 768, 793),
                    G=K2(815, 812, 815, 807, 796, 755, 722, 735, 756, 770, 788, 792, 785, 782, 773, 783, 790, 794, 809, 814, 825),
                    R=K2(815, 796, 801, 807, 782, 750, 730, 750, 758, 772, 790, 798, 805, 808, 807, 820, 825, 828, 826, 838, 834))),
    dict(id="kodak_5203", file="km_VISION3_50D_5203_TI-2657_Technical-Data_EN.pdf", page=3, raster=8, top=None,
         seeds=dict(B=(329, 185)),
         density=dict(G=K2(805, 805, 805, 803, 797, 765, 725, 682, 640, 598, 555, 513, 464, 417, 373, 330, 290, 258, 235, 219, 211),
                      R=K2(934, 934, 934, 934, 928, 905, 868, 833, 793, 752, 711, 670, 628, 585, 543, 503, 467, 438, 418, 406, 398)),
         grain=dict(B=K2(838, 829, 806, 756, 690, 690, 717, 707, 704, 711, 720, 732, 725, 729, 732, 744, 760, 769, 779, 802, 801),
                    G=K2(903, 900, 886, 884, 820, 757, 769, 788, 798, 799, 806, 806, 800, 801, 797, 799, 809, 829, 828, 829, 850),
                    R=K2(911, 905, 886, 885, 835, 760, 770, 795, 798, 799, 802, 798, 804, 813, 826, 835, 847, 862, 872, 883, 879))),
    dict(id="kodak_5213", file="km_VISION-200T-Sellsheet_US_4PG-EN.pdf", page=4),
]


def knots_fit(img, x0, x1, guess, ymin, ymax, thr=140):
    """The dark line near 21 evenly spaced knots: least squares of a piecewise linear line to the dark runs' centres, taking only
    runs close to the line so far (the window narrows), with a weak pull to the previous pass where there is nothing to read."""
    X = np.linspace(x0, x1, len(guess)); y = np.array(guess, float)
    for win in (5.0, 4.0, 3.0, 2.5, 2.5):
        A, b, w = [], [], []
        for x in range(int(np.ceil(x0)) + 3, int(x1) - 2):
            p = np.interp(x, X, y)
            runs = [(0.5 * (a + e), e - a + 1) for a, e in rastrace.dark_runs(img[:, x], thr) if e >= ymin and a <= ymax]
            runs = [r for r in runs if abs(r[0] - p) <= win and r[1] <= 9]
            if not runs:
                continue
            c = min(runs, key=lambda r: abs(r[0] - p))[0]
            row = np.zeros(len(X)); i = min(int((x - x0) / (X[1] - X[0])), len(X) - 2); f = (x - X[i]) / (X[1] - X[0])
            row[i], row[i + 1] = 1 - f, f
            A.append(row); b.append(c); w.append(1.0 / (1.0 + (c - p) ** 2))
        A, b, w = np.array(A), np.array(b), np.sqrt(np.array(w))
        y = np.linalg.lstsq(np.vstack([A * w[:, None], 0.5 * np.eye(len(X))]), np.concatenate([b * w, 0.5 * y]), rcond=None)[0]
    return X, y


def raster_chart(doc, ch):
    img = mtf.raster_image(doc, None, ch)
    fr, _, _ = mtf.raster_frame(img)
    x0, y0, x1, y1 = fr
    top = ch["top"]                           # the 0.10 tick of the right axis, 0.001 = the frame's bottom
    if top is None:                           # ticks too short to read: the same template as the other two (279.5 px for 2 decades)
        top = y1 - 279.5 * (y1 - y0) / 444.0
    sig = lambda y: 10 ** (-3.0 + 2.0 * (y1 - y) / (y1 - top))
    den = lambda y: 3.0 * (y1 - y) / (y1 - y0)
    out, lines = {}, {}
    for c in "RGB":
        X, y = knots_fit(img, x0, x1, ch["grain"][c], y0 + 3, y1 - 12)
        if c in ch.get("density", {}):        # a tracer leaves the line where the granularity crosses it
            p = np.column_stack(knots_fit(img, x0, x1, ch["density"][c], y0 + 3, y1 - 12))
        else:
            sx, sy = ch["seeds"][c]
            p = np.array(mtf.follow(img, sx, sy, -1, int(x0) + 4, int(y0), int(y1))[::-1] + mtf.follow(img, sx, sy, 1, int(x1) - 4, int(y0), int(y1))[1:], float)
        d = np.interp(X, p[:, 0], p[:, 1])
        out[c] = (den(d), sig(y)); lines[c] = (np.column_stack([X, y]), p)
    return out, img, lines


def vector_chart(pg):
    """200T: three thin lines (density) and three thick ones (granularity); density axis from the frame, sigma from its printed numbers"""
    runs = [(d.get("width") or 0, r) for d in pg.get_drawings() for r in vecdig.polyline(d) if len(r) > 20 and np.ptp(r[:, 0]) > 150 and r[:, 0].max() < 300]
    W = sorted(w for w, _ in runs); thick = 0.5 * (W[0] + W[-1])
    words = pg.get_text("words")
    num = lambda x0, x1: [(0.5 * (w[1] + w[3]), float(w[4])) for w in words if x0 < w[0] < x1 and 150 < w[1] < 345 and vecdig.NUM.match(w[4])]
    x0 = min(r[:, 0].min() for _, r in runs); x1 = max(r[:, 0].max() for _, r in runs)
    fr = [d["rect"] for d in pg.get_drawings() if (d.get("width") or 0) > 0 and len(d["items"]) == 1 and abs(d["rect"].x0 - x0) < 2 and d["rect"].height > 150][0]
    kd = np.array([-3.0 / fr.height, 3.0 * fr.y1 / fr.height])     # density 0 .. 3 from the frame's bottom to its top
    S = np.array([t for t in num(x1, x1 + 20) if t[1] > 0])
    ks = np.polyfit(S[:, 0], np.log10(S[:, 1]), 1)
    print("  200T: %d sigma labels, max error %.3f log10" % (len(S), np.abs(np.polyval(ks, S[:, 0]) - np.log10(S[:, 1])).max()))
    X = np.linspace(x0, x1, 21); out, lines = {}, {}
    groups = []
    for sel in (lambda w: w < thick, lambda w: w >= thick):
        g = [r[np.argsort(r[:, 0], kind="stable")] for w, r in runs if sel(w)]
        if len(g) != 3:
            raise RuntimeError("expected three lines, found %d" % len(g))
        groups.append(sorted(g, key=lambda r: np.interp(x0 + 0.5 * (x1 - x0), r[:, 0], r[:, 1])))     # top to bottom: B, G, R
    for c, d, s in zip("BGR", *groups):
        out[c] = (np.polyval(kd, np.interp(X, d[:, 0], d[:, 1])), 10 ** np.polyval(ks, np.interp(X, s[:, 0], s[:, 1]))); lines[c] = (s, d)
    return out, lines


def main():
    folder = sys.argv[1]; png = sys.argv[sys.argv.index("--png") + 1] if "--png" in sys.argv else None
    res = {}
    for ch in CHARTS:
        doc = pymupdf.open(os.path.join(folder, ch["file"])); pg = doc[ch["page"] - 1]
        if "raster" in ch:
            out, img, lines = raster_chart(doc, ch)
        else:
            img, (out, lines) = None, vector_chart(pg)
        cur = {}
        for c in "RGB":
            d, s = out[c]
            d = np.maximum.accumulate(d - d[0]); d[0] = 0.0
            cur[c] = [[round(float(a), 4), round(float(1000 * b), 2)] for a, b in zip(d, s)]
        res[ch["id"]] = dict(file=ch["file"], page=ch["page"], kind="raster" if "raster" in ch else "vector", aperture_um=48, curves=cur)
        for c in "RGB":
            print("%-11s %s D-Dmin %s\n%13s sigma  %s" % (ch["id"], c, " ".join("%5.2f" % a for a, _ in cur[c]), "", " ".join("%5.1f" % b for _, b in cur[c])))
        if png:
            from PIL import Image, ImageDraw
            z = 3.0; os.makedirs(png, exist_ok=True); col = dict(R=(255, 0, 0), G=(0, 170, 0), B=(0, 0, 255))
            if img is not None:
                im = Image.fromarray(img).convert("RGB").resize((int(img.shape[1] * z), int(img.shape[0] * z))); org = (-0.5, -0.5)
            else:
                pix = pg.get_pixmap(matrix=pymupdf.Matrix(z * 2, z * 2), clip=(36, 150, 300, 375)); im = Image.frombytes("RGB", (pix.width, pix.height), pix.samples); org = (36, 150); z *= 2
            dr = ImageDraw.Draw(im)
            for c in "RGB":
                for ln in lines[c]:
                    dr.line([((x - org[0]) * z, (y - org[1]) * z) for x, y in ln], fill=col[c], width=2)
            im.save(os.path.join(png, ch["id"] + "_gran.png"))
    with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "data", "granularity.json"), "w") as f:
        json.dump(res, f, indent=1)


if __name__ == "__main__":
    main()

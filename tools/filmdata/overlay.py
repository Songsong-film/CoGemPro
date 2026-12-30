"""CoGem Pro - draws the extracted curves (data/<id>.json) back over the datasheet's own charts, to check the reading by eye.

python3 -I tools/filmdata/overlay.py <folder with the datasheet PDFs> <output folder> [source id ...]

One picture per datasheet: its characteristic, sensitivity and dye charts with the stored curves in colour (R / G / B layers;
magenta: a single curve; dyes C / M / Y as cyan / magenta / yellow, others grey-green) and thin orange lines at the round axis values the
calibration gives (labelled): they must lie on the chart's own grid / ticks, and the curves on the chart's lines. For a chart whose grey
is placed by the engine, a dashed line marks it (0 stops).
"""
import json
import os
import sys

import numpy as np
import pymupdf
from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import extract  # noqa: E402
from sources import SOURCES  # noqa: E402

COL = dict(R=(230, 0, 0), G=(0, 150, 0), B=(0, 60, 255), N=(230, 0, 230), Y=(210, 170, 0), M=(230, 0, 200), C=(0, 170, 200), Dmin=(230, 0, 230))
WIDTH = 900                                                    # pixels per chart


def linear(p0, v0, p1, v1):
    k = (v1 - v0) / (p1 - p0)
    return lambda v: p0 + (np.asarray(v, float) - v0) / k, lambda p: v0 + (np.asarray(p, float) - p0) * k


def chart(doc, ch):
    """(picture, data x -> pixel, data y -> pixel, pixel -> data x, y) of one chart, in the chart's own axis units"""
    if ch.get("raster"):
        if "render" in ch:
            img, c = extract.rendered(doc, ch)
            im = Image.fromarray(img.astype(np.uint8)).convert("RGB")
        else:
            c = ch
            xrefs = list(ch["masks"]) if ch.get("mode") == "mask" else [ch["xref"]]
            ims = []
            for x in xrefs:
                pix = pymupdf.Pixmap(doc, x)
                if pix.colorspace is None or pix.n - pix.alpha != 3:
                    a = np.frombuffer(pix.samples, np.uint8).reshape(pix.height, pix.width, -1)[:, :, -1]
                    ims.append(255 - a if ch.get("mode") == "mask" else a)
                else:
                    pix = pymupdf.Pixmap(pymupdf.csGRAY, pix)
                    ims.append(np.frombuffer(pix.samples, np.uint8).reshape(pix.height, pix.stride)[:, :pix.width * pix.n:pix.n])
            im = Image.fromarray(np.min(ims, axis=0).astype(np.uint8)).convert("RGB")
        (a, va), (b, vb) = c["xcal"]
        (p, vp), (q, vq) = c["ycal"]
    else:
        page = doc[ch["page"]]
        f = ch.get("frame") or ch.get("plot")
        z = 6.0
        clip = pymupdf.Rect(f[0] - 32, f[1] - 14, f[2] + 14, f[3] + 22)
        pix = page.get_pixmap(matrix=pymupdf.Matrix(z, z), clip=clip)
        im = Image.frombytes("RGB", (pix.width, pix.height), pix.samples)
        kx, bx, _ = extract._cal(page, ch, "x")
        ky, by, _ = extract._cal(page, ch, "y")
        a, b, p, q = f[0], f[2], f[3], f[1]
        va, vb, vp, vq = kx * a + bx, kx * b + bx, ky * p + by, ky * q + by
        a, b, p, q = (a - clip.x0) * z, (b - clip.x0) * z, (p - clip.y0) * z, (q - clip.y0) * z
    s = WIDTH / im.width
    im = im.resize((WIDTH, int(round(im.height * s))), Image.LANCZOS)
    X, Xi = linear(a * s, va, b * s, vb)
    Y, Yi = linear(p * s, vp, q * s, vq)
    return im, X, Y, Xi, Yi


def ticks(lo, hi, step):
    return np.arange(np.ceil(min(lo, hi) / step - 1e-6), np.floor(max(lo, hi) / step + 1e-6) + 1) * step


def draw(doc, src, part, data):
    ch = src[part]
    im, X, Y, Xi, Yi = chart(doc, ch)
    d = ImageDraw.Draw(im)
    x0, x1, y0, y1 = float(Xi(0)), float(Xi(im.width)), float(Yi(im.height)), float(Yi(0))
    for v in ticks(x0, x1, 50.0 if part != "char" else 1.0 if ch.get("xunit") != "stops" else 2.0):
        d.line([(X(v), 0), (X(v), im.height)], fill=(255, 150, 0), width=1); d.text((float(X(v)) + 2, 2), "%g" % v, fill=(200, 90, 0))
    for v in ticks(y0, y1, 0.5):
        d.line([(0, Y(v)), (im.width, Y(v))], fill=(255, 150, 0), width=1); d.text((2, float(Y(v)) - 12), "%g" % v, fill=(200, 90, 0))
    off = 0.0
    if part == "char" and ch.get("xunit") in ("logH", "logH_rel"):
        off = ch["logHref"] if "logHref" in ch else np.log10(14.5 / ch["iso"]) if "iso" in ch else data["char_meta"]["grey_logH_rel"]
        for y in range(0, im.height, 12):
            d.line([(X(off), y), (X(off), y + 6)], fill=(120, 0, 200), width=2)
    for k, c in data[part].items():
        c = np.array(c, float)
        if part == "char" and ch.get("xunit") in ("logH", "logH_rel"):
            c[:, 0] = (c[:, 0] - ch.get("xshift_ch", {}).get(k, 0.0)) / extract.LOG2_10 + off
        elif part == "char":
            c[:, 0] -= ch.get("xshift_ch", {}).get(k, 0.0)
        if part == "sens" and "source_K" in ch:                # stored with the source divided out: put it back
            c[:, 1] += np.log10(extract.blackbody(c[:, 0], ch["source_K"]) / extract.blackbody(560.0, ch["source_K"]))
        d.line([(float(X(a)), float(Y(b))) for a, b in c], fill=COL.get(k, (0, 160, 120)), width=2)
    d.text((WIDTH // 2, im.height - 14), "%s %s" % (src["id"], part), fill=(0, 0, 0))
    return im


def main():
    folder, out, want = sys.argv[1], sys.argv[2], set(sys.argv[3:])
    os.makedirs(out, exist_ok=True)
    for src in SOURCES:
        if want and src["id"] not in want:
            continue
        with open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "data", src["id"] + ".json")) as f:
            data = json.load(f)
        ims = []
        for part in ("char", "sens", "dyes"):
            if part in data and part in src:
                ims.append(draw(pymupdf.open(os.path.join(folder, src[part].get("file", src.get("file")))), src, part, data))
        sheet = Image.new("RGB", (WIDTH * len(ims), max(i.height for i in ims)), "white")
        for i, im in enumerate(ims):
            sheet.paste(im, (WIDTH * i, 0))
        sheet.save(os.path.join(out, src["id"] + ".png"))
        print(src["id"])


if __name__ == "__main__":
    main()

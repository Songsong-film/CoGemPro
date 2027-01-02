#!/usr/bin/env python3
"""CoGem Pro test chart: grain, halation and density curve on one sheet.

  python3 make_chart.py OUTDIR            both sizes (3840x2160 and 1920x1080) + layout.json
  python3 make_chart.py OUTDIR --f32      also as raw float RGBA for tools/docs/render_look.cpp

The chart is scene light: 0 stops = linear 0.18. It is written as 16-bit full-range RGB TIFF in DaVinci Wide Gamut /
DaVinci Intermediate, the plug-in's default Source, because halation needs light well above what Rec.709 can hold.
Everything is laid out on a 3840x2160 grid; the HD sheet is drawn at its own size, not scaled down. Needs numpy and Pillow.
"""
import json, os, struct, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont

VERSION = "1"
W0, H0 = 3840, 2160
GREY = 0.18
BG = -4.5                                   # stops: the sheet's background (dark, so that the glow shows)
X0, STOP = 84, 216                          # ramp and patches share one x axis: 216 px per stop
STOPS = list(range(-8, 9))
RAMP = (140, 370)                           # y
PATCH = (480, 790)
HAL = (84, 900, 2400, 2090)
COL = (2500, 900)
DOT_D, DOT_L = [2, 4, 8, 16, 32, 64], [2, 4, 6, 8]
SLIT_W = [2, 4, 8, 16, 32]
SLIT_L = 6.0
# 24 chart colours: BabelColor average reflectances under D65, linear Rec.709 (colour-science)
COLOURS = [
    ("dark skin", (0.1725, 0.0837, 0.0576)),
    ("light skin", (0.5482, 0.2985, 0.2169)),
    ("blue sky", (0.1103, 0.1967, 0.3358)),
    ("foliage", (0.1038, 0.1502, 0.0521)),
    ("blue flower", (0.2244, 0.2177, 0.4302)),
    ("bluish green", (0.1232, 0.5190, 0.4044)),
    ("orange", (0.7169, 0.1990, 0.0271)),
    ("purplish blue", (0.0650, 0.1062, 0.3925)),
    ("moderate red", (0.5418, 0.0883, 0.1203)),
    ("purple", (0.1042, 0.0438, 0.1396)),
    ("yellow green", (0.3547, 0.5078, 0.0482)),
    ("orange yellow", (0.7806, 0.3540, 0.0215)),
    ("blue", (0.0234, 0.0492, 0.2916)),
    ("green", (0.0653, 0.3019, 0.0645)),
    ("red", (0.4294, 0.0319, 0.0402)),
    ("yellow", (0.8569, 0.5753, 0.0078)),
    ("magenta", (0.5032, 0.0889, 0.3055)),
    ("cyan", (-0.0286, 0.2490, 0.3829)),
    ("white 9.5 (.05 D)", (0.9165, 0.9154, 0.8704)),
    ("neutral 8 (.23 D)", (0.5820, 0.5911, 0.5839)),
    ("neutral 6.5 (.44 D)", (0.3553, 0.3609, 0.3589)),
    ("neutral 5 (.70 D)", (0.1876, 0.1923, 0.1917)),
    ("neutral 3.5 (1.05 D)", (0.0871, 0.0901, 0.0908)),
    ("black 2 (1.5 D)", (0.0321, 0.0319, 0.0326)),
    ("red", (0.50, 0.02, 0.02)), ("green", (0.02, 0.50, 0.02)), ("blue", (0.02, 0.02, 0.50)),
    ("cyan", (0.02, 0.50, 0.50)), ("magenta", (0.50, 0.02, 0.50)), ("yellow", (0.50, 0.50, 0.02)),
]


def lin(stops):
    return GREY * 2.0 ** np.asarray(stops, float)


def di(l):                                  # DaVinci Intermediate (the same constants as src/Color.h lin2di)
    l = np.asarray(l, float)
    return np.where(l > 0.00262409, (np.log2(np.maximum(l, 0.00262409) + 0.0075) + 7.0) * 0.07329248, l * 10.44426855)


def rgb_xyz(p):
    c = np.array([[x / y, 1.0, (1 - x - y) / y] for x, y in p[:3]]).T
    w = np.array([p[3][0] / p[3][1], 1.0, (1 - sum(p[3])) / p[3][1]])
    return c * np.linalg.solve(c, w)


D65 = (0.3127, 0.3290)
R709 = rgb_xyz([(0.640, 0.330), (0.300, 0.600), (0.150, 0.060), D65])
DWG = rgb_xyz([(0.8000, 0.3130), (0.1682, 0.9877), (0.0790, -0.1155), D65])
TO_DWG = np.linalg.inv(DWG) @ R709


def layout():
    """every measured thing with its rectangle or centre, in 3840x2160 pixels"""
    L = {"version": VERSION, "size": [W0, H0], "grey": GREY, "background_stops": BG,
         "ramp": {"rect": [X0, RAMP[0], X0 + STOP * len(STOPS), RAMP[1]], "stops": [STOPS[0] - 0.5, STOPS[-1] + 0.5]},
         "patches": [], "dots": [], "slits": [], "blocks": [], "lights": [], "colours": []}
    for i, s in enumerate(STOPS):
        L["patches"].append({"stops": s, "rect": [X0 + STOP * i, PATCH[0], X0 + STOP * (i + 1), PATCH[1]]})
    for r, s in enumerate(DOT_L):
        for c, d in enumerate(DOT_D):
            L["dots"].append({"stops": s, "d": d, "c": [HAL[0] + 95 + 190 * c, HAL[1] + 95 + 190 * r]})
    L["slit_grey"] = [1290, HAL[1] + 380, HAL[2], HAL[1] + 760]        # the lower half of the slits crosses an 18 % grey field
    for i, w in enumerate(SLIT_W):
        L["slits"].append({"stops": SLIT_L, "w": w, "cx": 1400 + 220 * i, "y": [HAL[1] + 30, HAL[1] + 730]})
    for i, s in enumerate([0.5, 3, 6]):
        L["blocks"].append({"stops": s, "rect": [180 + 440 * i, 1780, 420 + 440 * i, 2000]})
    for i, (n, v) in enumerate([("W", (1, 1, 1)), ("R", (1, 0, 0)), ("G", (0, 1, 0)), ("B", (0, 0, 1))]):
        L["lights"].append({"name": n, "rgb": v, "stops": 6, "d": 48, "c": [1500 + 240 * i, 1890]})
    for i, (n, v) in enumerate(COLOURS):
        x, y = COL[0] + 209 * (i % 6), COL[1] + 235 * (i // 6)
        L["colours"].append({"name": n, "linear709": v, "rect": [x, y, x + 176, y + 176]})
    return L


def cover(a0, a1, n, k):                    # share of each of n pixels covered by the span a0..a1 (3840 grid), k = scale
    e = np.arange(n + 1) * (1.0 / k)
    return np.clip(np.minimum(e[1:], a1) - np.maximum(e[:-1], a0), 0, None) * k


def draw(W):
    k = W / W0; H = round(H0 * k)
    img = np.empty((H, W, 3)); img[:] = lin(BG)
    L = layout()

    def rect(r, v):
        x0, x1, y0, y1 = int(r[0] * k), int(np.ceil(r[2] * k)), int(r[1] * k), int(np.ceil(r[3] * k))
        m = (cover(r[1], r[3], H, k)[y0:y1, None] * cover(r[0], r[2], W, k)[None, x0:x1])[..., None]
        img[y0:y1, x0:x1] = img[y0:y1, x0:x1] * (1 - m) + np.asarray(v, float) * m

    def disc(c, d, v):                      # area coverage in linear light: the light collected does not depend on the grid
        r = d / 2; n = 16; x0, x1 = int((c[0] - r) * k) - 1, int((c[0] + r) * k) + 2; y0, y1 = int((c[1] - r) * k) - 1, int((c[1] + r) * k) + 2
        sx = (x0 + (np.arange((x1 - x0) * n) + 0.5) / n) / k; sy = (y0 + (np.arange((y1 - y0) * n) + 0.5) / n) / k
        m = ((sx[None] - c[0]) ** 2 + (sy[:, None] - c[1]) ** 2 <= r * r).astype(float)
        m = m.reshape(y1 - y0, n, x1 - x0, n).mean((1, 3))[..., None]
        img[y0:y1, x0:x1] = img[y0:y1, x0:x1] * (1 - m) + np.asarray(v, float) * m

    x = (np.arange(W) + 0.5) / k                                        # ramp: linear in stops, so its waveform is the curve
    y0, y1 = [round(v * k) for v in RAMP]; on = (x >= X0) & (x < X0 + STOP * len(STOPS))
    img[y0:y1, on] = lin(STOPS[0] - 0.5 + (x[on] - X0) / STOP)[None, :, None]
    for p in L["patches"]: rect(p["rect"], [lin(p["stops"])] * 3)
    rect(L["slit_grey"], [GREY] * 3)
    for p in L["dots"]: disc(p["c"], p["d"], [lin(p["stops"])] * 3)
    for p in L["slits"]: rect([p["cx"] - p["w"] / 2, p["y"][0], p["cx"] + p["w"] / 2, p["y"][1]], [lin(p["stops"])] * 3)
    for p in L["blocks"]: rect(p["rect"], [lin(p["stops"])] * 3)
    for p in L["lights"]: disc(p["c"], p["d"], np.maximum(np.array(p["rgb"], float) * lin(p["stops"]), lin(BG)))
    for p in L["colours"]: rect(p["rect"], p["linear709"])

    # labels: -1.5 stops, below the halation threshold, outside every measured area
    lab = Image.new("L", (W, H), 0); dr = ImageDraw.Draw(lab)

    def text(x, y, s, size=26, anchor="mm"):
        f = ImageFont.truetype("DejaVuSans.ttf", max(9, round(size * k)))
        dr.text((x * k, y * k), s, 255, font=f, anchor=anchor)
    text(X0, 60, "CoGem Pro test chart v%s   DaVinci Wide Gamut / Intermediate   0 = 18%% grey, steps in stops   %dx%d" % (VERSION, W, H), 34, "lm")
    text(3756, 60, "TOP", 34, "rm")
    for i, s in enumerate(STOPS):
        cx = X0 + STOP * (i + 0.5)
        dr.line([(cx * k, 382 * k), (cx * k, 398 * k)], 255, max(1, round(2 * k))); text(cx, 418, "%+d" % s if s else "0")
    text(X0, 120, "A  RAMP", 24, "lm"); text(X0, 826, "B  PATCHES", 24, "lm"); text(X0, 872, "C  HALATION   points: diameter px (3840 wide) x stops", 24, "lm")
    text(COL[0], 872, "D  COLOUR", 24, "lm")
    for c, d in enumerate(DOT_D): text(HAL[0] + 95 + 190 * c, HAL[1] + 8, "%d" % d, 22)
    for r, s in enumerate(DOT_L): text(HAL[0] - 8, HAL[1] + 95 + 190 * r, "%+d" % s, 22)
    for p in L["slits"]: text(p["cx"], HAL[1] + 8, "slit %d" % p["w"], 22)
    for p in L["blocks"]:
        text((p["rect"][0] + p["rect"][2]) / 2, 2120, "edge %+g" % p["stops"], 22)
        for side, e in ((-1, p["rect"][0]), (1, p["rect"][2])):         # ruler: 0, 20, 40, 60, 80 px out from the edge
            for d in range(0, 81, 20):
                dr.line([((e + side * d) * k, (2078 if d % 40 else 2070) * k), ((e + side * d) * k, 2090 * k)], 255, max(1, round(2 * k)))
    for p in L["lights"]: text(p["c"][0], 2120, "%s +6" % p["name"], 22)
    a = (np.asarray(lab, float) / 255)[..., None]
    img[:] = img * (1 - a) + lin(-1.5) * a
    return di(np.maximum(img @ TO_DWG.T, -0.01)), L


def write_tiff(path, rgb):
    """16-bit uncompressed RGB TIFF, full range"""
    a = np.round(np.clip(rgb, 0, 1) * 65535).astype("<u2"); h, w = a.shape[:2]; data = a.tobytes()
    tags = [(256, 4, 1, w), (257, 4, 1, h), (258, 3, 3, None), (259, 3, 1, 1), (262, 3, 1, 2), (273, 4, 1, None), (277, 3, 1, 3),
            (278, 4, 1, h), (279, 4, 1, len(data)), (284, 3, 1, 1)]
    off = 8 + 2 + 12 * len(tags) + 4
    out = struct.pack("<2sHIH", b"II", 42, 8, len(tags))
    for t, ty, n, v in tags:
        out += struct.pack("<HHII", t, ty, n, off if t == 258 else (off + 8 if t == 273 else v))
    with open(path, "wb") as f: f.write(out + struct.pack("<I", 0) + struct.pack("<4H", 16, 16, 16, 0) + data)


if __name__ == "__main__":
    out = sys.argv[1]; os.makedirs(out, exist_ok=True)
    for W, n in ((3840, "UHD"), (1920, "HD")):
        v, L = draw(W)
        write_tiff(os.path.join(out, "CoGemPro_TestChart_%s.tif" % n), v)
        if "--f32" in sys.argv:             # the same 16-bit values the TIFF holds
            q = np.round(np.clip(v, 0, 1) * 65535) / 65535
            np.dstack([q, np.ones(q.shape[:2])]).astype("<f4").tofile(os.path.join(out, "chart_%s.f32" % n))
    json.dump(L, open(os.path.join(out, "layout.json"), "w"), indent=1)

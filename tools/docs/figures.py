"""Figures of docs/USER_GUIDE.md, rendered by the plug-in's own CPU engine. Run again when the engine or a Look changes.

  python3 tools/docs/figures.py      (needs g++, numpy, pillow and a Korean font, see FONT)
Source pictures (public domain): raccoon.jpg from public-domain-image.com, launchpad.jpg by SpaceX.
"""
import os, re, subprocess, sys, tempfile
import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
OUT = os.path.join(ROOT, "docs", "images")
FONT = os.environ.get("GUIDE_FONT", "Pretendard-Medium.ttf")
TMP = tempfile.mkdtemp()
EXE = os.path.join(TMP, "render_look")
SRGB = 22   # position of "sRGB Gamma / Rec.709" in the Source menu


def render(im, look, **params):
    a = np.asarray(im, np.float32) / 255
    h, w = a.shape[:2]
    i, o = os.path.join(TMP, "i.f32"), os.path.join(TMP, "o.f32")
    np.dstack([a, np.ones((h, w), np.float32)]).tofile(i)
    subprocess.run([EXE, str(w), str(h), i, o, str(look), f"srcMenu={SRGB}", "display=1"] + [f"{k}={v}" for k, v in params.items()], check=True)
    d = np.fromfile(o, np.float32).reshape(h, w, 4)[..., :3]
    return Image.fromarray((np.clip(d, 0, 1) * 255 + 0.5).astype(np.uint8))


def sheet(cells, cols, size, path, quality=74):
    w, h, cap, gap = size[0], size[1], 40, 10
    rows = (len(cells) + cols - 1) // cols
    s = Image.new("RGB", (cols * (w + gap) - gap, rows * (h + cap)), "white")
    draw, font = ImageDraw.Draw(s), ImageFont.truetype(FONT, 24)
    for n, (label, im) in enumerate(cells):
        x, y = n % cols * (w + gap), n // cols * (h + cap)
        s.paste(im.resize(size, Image.LANCZOS), (x, y))
        draw.text((x + 2, y + h + 4), label, fill="#222", font=font)
    s.save(path, quality=quality, optimize=True)


def main():
    subprocess.run(["g++", "-std=c++14", "-O2", "-pthread", os.path.join(HERE, "render_look.cpp"), "-o", EXE], check=True)
    os.makedirs(OUT, exist_ok=True)
    table = open(os.path.join(ROOT, "src", "ParamTable.h"), encoding="utf-8").read()
    looks = re.search(r'"lookPreset".*?"(Custom\|.*?)"', table).group(1).split("|")
    pic = Image.open(os.path.join(HERE, "raccoon.jpg")).convert("RGB").crop((100, 60, 1000, 660))
    sheet([("원본", pic)] + [(looks[i], render(pic, i)) for i in range(1, len(looks))], 4, (420, 280), os.path.join(OUT, "looks.jpg"))

    # Look 7 = Vision3 500T. Whole frames are rendered at 1920 wide, then a part is shown 1:1 or enlarged
    pad = Image.open(os.path.join(HERE, "launchpad.jpg")).convert("RGB").resize((1920, 1281), Image.LANCZOS)
    big = Image.open(os.path.join(HERE, "raccoon.jpg")).convert("RGB").resize((1920, 1440), Image.LANCZOS)
    hal = lambda label, **k: (label, render(pad, 7, grainEnable=0, **k).crop((800, 960, 1220, 1240)))
    gr = lambda label, g: (label, render(big, 7, grainGauge=g).crop((880, 540, 1300, 820)))
    sheet([hal("할레이션 끔", halEnable=0), hal("Strength 1"), hal("Strength 2", halStrength=2), hal("No Remjet", halRemjet=1),
           gr("그레인 65mm", 4), gr("35mm", 2), gr("16mm", 1), gr("8mm", 0)], 4, (420, 280), os.path.join(OUT, "halation-grain.jpg"))

    # Camcorder mode (4): the styles on both pictures, then JPEG Damage and Broken Blocks
    cam = lambda label, im, box, **k: (label, render(im, 0, mode=4, **k).crop(box))
    night, day = (560, 760, 1220, 1200), (640, 560, 1300, 1000)
    sheet([("원본", big.crop(day)), cam("MiniDV", big, day, camcStyle=1), cam("Hi8", big, day, camcStyle=0), cam("VHS-C", pad, night, camcStyle=2),
           cam("HDV", big, day, camcStyle=3), cam("JPEG Damage 0.4", big, day, camcJpeg=0.4), cam("JPEG Damage 0.8", big, day, camcJpeg=0.8),
           cam("Broken Blocks 0.5", pad, night, camcJpeg=0.4, camcGlitch=0.5)], 4, (420, 280), os.path.join(OUT, "camcorder.jpg"))


if __name__ == "__main__":
    sys.exit(main())

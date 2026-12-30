"""docs/USER_GUIDE.md -> docs/CoGem Pro <version> 사용자 설명서.pdf (A4, through headless Chromium).

  pip install markdown
  python3 tools/docs/build_guide.py      (GUIDE_FONT_DIR = folder with Pretendard *.ttf when it is not installed, CHROME = browser)
Font: Pretendard (OFL, https://github.com/orioncactus/pretendard), else Noto Sans CJK KR.
"""
import os, pathlib, re, shutil, subprocess, tempfile
import markdown

ROOT = pathlib.Path(__file__).resolve().parents[2]
DOCS = ROOT / "docs"

CSS = """
@page { size: A4; margin: 17mm 16mm 18mm; @bottom-center { content: counter(page); font: 8.5pt Guide, Pretendard, sans-serif; color: #888; } }
* { box-sizing: border-box; }
body { font: 9.6pt/1.62 Guide, Pretendard, "Noto Sans CJK KR", sans-serif; color: #1d1d1f; margin: 0; word-break: keep-all; overflow-wrap: break-word; }
h1 { font-size: 21pt; line-height: 1.3; margin: 0 0 5mm; padding-bottom: 3mm; border-bottom: 2px solid #b5472a; }
h1.part { break-before: page; }
h2 { font-size: 14.5pt; color: #b5472a; margin: 8mm 0 2.5mm; break-after: avoid; }
h3 { font-size: 11.2pt; margin: 5mm 0 1.5mm; break-after: avoid; }
p, ul, ol { margin: 0 0 2.6mm; } ul, ol { padding-left: 5.5mm; } li { margin: 0.7mm 0; }
a { color: inherit; text-decoration: none; }
code { font: 0.9em Guide, Pretendard, sans-serif; background: #f3efec; padding: 0.3mm 1.1mm; border-radius: 1mm; }
table { width: 100%; border-collapse: collapse; margin: 1.5mm 0 4mm; font-size: 8.8pt; line-height: 1.5; }
thead { display: table-header-group; } tr { break-inside: avoid; }
th { background: #f3efec; text-align: left; } th, td { border: 0.6pt solid #d8d2ce; padding: 1.3mm 2mm; vertical-align: top; }
th { white-space: nowrap; } td:first-child { min-width: 26mm; } .wide td:nth-child(2), .wide td:nth-child(3) { min-width: 17mm; }
img { width: 100%; display: block; margin: 2mm 0 1.5mm; } p:has(img) { break-inside: avoid; break-after: avoid; }
p:has(+ table) { break-after: avoid; }
em { color: #666; font-style: normal; font-size: 8.6pt; }
hr { display: none; }
"""


def slug(text, sep):   # the anchors GitHub makes, so the links work in both
    return re.sub(r"[^\w\- ]", "", text.strip().lower()).replace(" ", sep)


def main():
    text = (DOCS / "USER_GUIDE.md").read_text(encoding="utf-8")
    title = re.match(r"# (.+)", text).group(1)
    version = re.search(r'VERSION_STR(?:ING)?\s+"([\d.]+)"', (ROOT / "src" / "Version.h").read_text()).group(1)
    assert version in title, f"USER_GUIDE.md title does not name version {version}"
    body = markdown.markdown(text, extensions=["tables", "sane_lists", "toc"], extension_configs={"toc": {"slugify": slug}})
    body = re.sub(r"<h1 (id=\"\d부)", r'<h1 class="part" \1', body)
    body = re.sub(r"<table>(?=\s*<thead>\s*<tr>\s*(?:<th>[^<]*</th>\s*){4}</tr>)", '<table class="wide">', body)
    for a in re.findall(r'href="#([^"]+)"', body):
        assert f'id="{a}"' in body, f"broken link #{a}"
    fonts = ""
    if os.environ.get("GUIDE_FONT_DIR"):
        for weight, name in ((400, "Regular"), (700, "Bold")):
            f = pathlib.Path(os.environ["GUIDE_FONT_DIR"], f"Pretendard-{name}.ttf").resolve()
            fonts += f'@font-face {{ font-family: Guide; font-weight: {weight}; src: url("{f.as_uri()}"); }}\n'
    body = body.replace('src="images/', f'src="{DOCS.as_uri()}/images/')
    html = f'<!doctype html><html lang="ko"><meta charset="utf-8"><title>{title}</title><style>{fonts}{CSS}</style><body>{body}'
    out = DOCS / f"{title}.pdf"
    chrome = os.environ.get("CHROME") or next(filter(None, map(shutil.which, ("chromium", "google-chrome", "chrome"))), "/opt/pw-browsers/chromium")
    with tempfile.TemporaryDirectory() as tmp:
        page = pathlib.Path(tmp, "guide.html")
        page.write_text(html, encoding="utf-8")
        subprocess.run([chrome, "--headless", "--no-sandbox", "--disable-gpu", "--no-pdf-header-footer", "--generate-pdf-document-outline",
                        f"--print-to-pdf={out}", page.as_uri()], check=True)
    print(out)


if __name__ == "__main__":
    main()

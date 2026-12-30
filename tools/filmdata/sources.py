"""CoGem Pro - datasheet sources and how each chart is read (see extract.py).

char: characteristic curves. 'map' assigns the chart's vector paths (drawing index on the page) to channels R / G / B
      (density measured through red / green / blue: Status M for negatives, Status A or END for print / reversal films).
      xunit 'stops': the chart's own camera-stop axis (0 = normal exposure of an 18 % grey); 'logH' with logHref: the
      datasheet's reference exposure; 'logH_raw': kept as log10 lux-seconds (print films, timed later).
sens: spectral sensitivity (log sensitivity) of each layer, keyed by the channel its dye is read in (B: yellow-forming).
dyes: spectral dye density, keys Y / M / C (single dyes), N (mid-scale or visual neutral), Dmin.
Bands are page rectangles (x0, y0, x1, y1) holding the axis tick labels; plot is the chart's frame.
"""
import numpy as np

K_MP = "https://www.kodak.com/content/products-brochures/Film/"
K_AL = "https://imaging.kodakalaris.com/sites/default/files/files/products/"     # redirects to business.kodakmoments.com
K_AR = "https://imaging.kodakalaris.com/sites/default/files/files/resources/"


def kodak_still(sid, name, url, file, char, sens, dyes, ref, page=3, sens_page=None, dyes_page=None):
    """Kodak Alaris colour negative sheet: characteristic curves (Status M, daylight) on a -4..+1 (or as given) log H frame
    with the sheet's Log H Ref; spectral sensitivity (D = 0.2 above D-min); mid-scale neutral and D-min dye densities."""
    c = dict(dict(page=page, density="Status M (C-41)", illuminant="daylight", xunit="logH", logHref=ref), **char)
    s = dict(dict(page=sens_page if sens_page is not None else page, note="Status M, D = 0.2 above D-min"), **sens)
    d = dict(dict(page=dyes_page if dyes_page is not None else page, note="mid-scale neutral and D-min only"), **dyes)
    return dict(id=sid, name=name, url=url, file=file, char=c, sens=s, dyes=d)


F_DS = "https://www.fujifilm.com (data sheet; supplied as a PDF) "
F_JP = "https://www.fujifilm.com/jp/ja/consumer/support/films/negative-and-reversal/datasheet "
F_PDG = "https://www.fujifilm.com (FUJIFILM Professional Data Guide, Ref. No. AF3-207U)"
F_PDG_FILE = "fuji_professional_data_guide_AF3-207U.pdf"
F_MP = "https://www.fujifilm.com (FUJIFILM Motion Picture Film Manual, Ref. No. KB-0707E; supplied as a PDF)"

I_TI = "https://www.ilfordphoto.com (technical information sheet; supplied as a PDF: the site blocks scripted downloads) "


def ilford(sid, name, file, date, char, sens):
    """ILFORD (HARMAN technology) black-and-white sheet: raster charts only. Characteristic curve: diffuse density against
    relative log exposure (no absolute exposure): the grey is placed from the curve's own ISO speed point (D-min + 0.1 at
    0.8 / ISO), at 14.5 / ISO as for the Kodak sheets (Ilford rates its films by a practical test, not by the speed point:
    an estimate). Spectral sensitivity: a wedge spectrogram to tungsten light (2850 K): read as log sensitivity (the height
    of a wedge spectrogram is proportional to log exposure; the sheet's scale has no units: 1.0 per log10 taken) with the
    source divided out (equal-energy, as on Kodak's sheets)."""
    c = dict(dict(raster=True, mode="parallel", mono=True, xunit="logH_rel", density="diffuse visual", illuminant="daylight",
                  file=file), **char)
    s = dict(dict(raster=True, mode="column", source_K=2850.0, file=file), **sens)
    return dict(id=sid, name=name, url=I_TI + "(" + date + ")", file=file, char=c, sens=s)


SOURCES = [
    dict(id="kodak_5219", name="Kodak Vision3 500T 5219", url=K_MP + "VISION3-500T-Color-Negative-Film-7219-TECHNICAL-DATA.pdf",
         file="VISION3-500T-Color-Negative-Film-7219-TECHNICAL-DATA.pdf",
         char=dict(page=3, plot=(354, 122, 538, 307), xcal=((353.63, -4.0), (538.153, 1.0)), yband=(338, 115, 353, 312),
                   xunit="logH", logHref=-1.5, map={95: "R", 93: "G", 94: "B"}, density="Status M (ECN-2)", illuminant="3200K",
                   note="21 steps over 5.0 log H (datasheet text) spanning the frame: x from the frame edges (-4.0 / +1.0); the "
                        "printed log-H labels are unevenly placed and the camera-stop scale below (16 stops) is not to scale; "
                        "its 0 (normal exposure) sits at the scale's centre, log H -1.5; this PDF is no longer on kodak.com: the current edition "
                        "(VISION3_5219_7219_Technical-data.pdf, 3-22) has the same curves as images, checked against the stored ones"),
         sens=dict(page=3, plot=(353, 518, 553, 670), xband=(345, 671, 562, 683), yband=(335, 512, 349, 675),
                   map={110: "B", 111: "G", 112: "R"}, note="Effective exposure 1/25 s, ECN-2, Status M, D = 0.2 above D-min"),
         dyes=dict(page=4, plot=(82, 160, 266, 340), xband=(70, 344, 275, 353), yband=(60, 150, 78, 345),
                   map={28: "D28", 29: "D29", 30: "D30", 31: "N", 32: "Dmin"}, note="peak-normalized C / M / Y, D-mins subtracted")),
    dict(id="kodak_portra400", name="Kodak Portra 400", url=K_AL + "e4050_portra_400.pdf", file="e4050_portra_400.pdf",
         char=dict(page=3, plot=(102, 105, 280, 288), xband=(70, 288, 275, 299), yband=(60, 95, 76, 295), xunit="logH", logHref=-1.44,
                   map={38: "R", 37: "G", 36: "B"}, density="Status M (C-41)", illuminant="daylight"),
         sens=dict(page=3, plot=(76, 343, 277, 495), xband=(68, 499, 290, 508), yband=(58, 338, 72, 500),
                   map={53: "B", 55: "G", 54: "R"}, note="Effective exposure 1/50 s daylight, Status M, D = 0.2 above D-min"),
         dyes=dict(page=3, plot=(357, 100, 545, 290), xband=(345, 294, 552, 304), yband=(338, 98, 352, 294),
                   map={68: "N", 69: "Dmin"}, note="mid-scale neutral and D-min only (no single-dye curves)")),
    dict(id="kodak_2383", name="Kodak Vision Color Print Film 2383",
         url=K_MP + "LAD-for-KODAK-VISION-Color-Print-Film-H-61b.pdf ; " + K_MP + "KODAK-VISION-Color-Print-Film-2383-3383-data-sheet.pdf",
         char=dict(file="LAD-H-61b.pdf", page=0, plot=(246, 540, 378, 672), xband=(240, 676, 385, 685), yband=(232, 560, 243, 676),
                   xunit="logH_raw", min_items=2, map={4: "B", 6: "G", 5: "R"}, xshift_ch={"B": 0.05, "R": -0.05},
                   density="Equivalent neutral density (END)", illuminant="printer (tungsten)",
                   note="H-61B typical curves; the datasheet shifted yellow by -0.05 and cyan by +0.05 log H for clarity: undone"),
         sens=dict(raster=True, file="KODAK-VISION-Color-Print-Film-2383-3383-data-sheet.pdf", xref=23,
                   xcal=((58.6, 250), (392.5, 750)), ycal=((39.5, 1.0), (292.0, -3.0)), ymin=41, ymax=290, tol=4, reject=0.1,
                   mask_rows=(39.5, 103, 166, 229.5, 292), mask_cols=(92, 125.5, 158.5, 192, 225.5, 259, 292.5, 325.5, 359),
                   guides={"B": [(360, .03), (370, -.02), (380, -.1), (390, -.25), (400, -.36), (410, -.3), (420, -.15), (430, .08), (440, .17), (450, .33), (460, .57), (468, .63), (475, .39), (480, .03), (485, -.4), (490, -.8), (495, -1.24), (500, -1.77), (505, -2.28), (510, -2.95)],
                           "G": [(451, -1.75), (460, -1.62), (470, -1.5), (480, -1.33), (487, -1.22), (490, -1.16), (495, -1.06), (500, -1.01), (510, -.94), (520, -.93), (530, -.85), (540, -.6), (545, -.37), (548, -.2), (550, -.16), (552, -.22), (555, -.4), (560, -.75), (570, -1.1), (575, -1.35), (580, -1.6), (584, -2.0), (588, -2.95)],
                           "R": [(590, -2.45), (600, -2.35), (610, -2.2), (620, -2.0), (630, -1.85), (640, -1.78), (650, -1.75), (660, -1.65), (670, -1.45), (680, -1.25), (690, -1.1), (695, -1.08), (700, -1.12), (710, -1.35), (720, -1.75), (725, -2.4), (729, -2.95)]},
                   manual={"G": [(549, -0.18), (550, -0.16), (551, -0.18), (552, -0.22)]},
                   note="raster chart (no vector data in the current datasheet): snap-to-line digitizing; x from the grid lines; "
                        "the short UV branches of the magenta / cyan layers below 400 nm are left out"),
         dyes=dict(raster=True, file="KODAK-VISION-Color-Print-Film-2383-3383-data-sheet.pdf", xref=24,
                   xcal=((63.5, 250), (370.5, 750)), ycal=((343.1, 0.0), (35.6, 1.4)), ymin=37, ymax=342, tol=4, reject=0.03,
                   guides={"Y": [(350, .265), (362, .22), (373, .182), (385, .21), (392, .285), (398, .37), (410, .53), (420, .655), (430, .76), (440, .81), (447, .82), (455, .805), (460, .78), (470, .68), (480, .54), (490, .395), (500, .27), (510, .185), (520, .125), (530, .085), (540, .055), (550, .04), (570, .025), (600, .012), (650, .008), (700, .008), (750, .008)],
                           "M": [(350, .275), (357, .265), (370, .285), (385, .305), (395, .305), (403, .285), (415, .23), (430, .145), (440, .095), (448, .07), (455, .09), (465, .13), (475, .2), (484, .28), (491, .392), (500, .53), (509, .672), (517, .758), (524, .819), (535, .875), (542, .89), (550, .87), (556, .82), (562, .743), (571, .621), (578, .499), (586, .377), (593, .286), (600, .204), (611, .123), (622, .082), (636, .052), (650, .035), (672, .019), (700, .011), (750, .006)],
                           "C": [(350, .08), (365, .05), (380, .04), (390, .045), (400, .06), (415, .075), (425, .09), (430, .093), (440, .07), (450, .06), (465, .038), (480, .032), (495, .032), (510, .038), (525, .06), (540, .11), (549, .15), (565, .255), (575, .331), (583, .397), (590, .5), (600, .626), (614, .789), (629, .916), (638, 1.01), (644, 1.038), (650, 1.066), (662, 1.088), (671, 1.078), (680, 1.043), (687, .997), (700, .88), (712, .753), (727, .59), (750, .331)],
                           "N": [(350, 1.15), (360, .956), (368, .865), (375, .783), (384, .733), (393, .778), (400, .85), (415, .985), (430, 1.09), (434, 1.095), (445, 1.07), (460, 1.0), (475, .9), (483, .87), (490, .865), (500, .89), (520, 1.0), (535, 1.1), (545, 1.127), (550, 1.126), (562, 1.078), (571, .987), (582, .91), (593, .883), (600, .9), (614, .987), (631, 1.109), (649, 1.192), (658, 1.206), (669, 1.195), (680, 1.149), (691, 1.068), (702, .956), (712, .84), (727, .672), (750, .402)]},
                   manual={"C": [(w, round(1.01 + (w - 638) * .0047, 4)) for w in range(639, 648)]},   # the label touches the curve
                   note="raster chart; dyes normalized to a visual neutral of 1.0 for a xenon-arc viewing illuminant; x from the "
                        "axis tick marks (the printed labels are unevenly placed)")),
    kodak_still("kodak_portra160", "Kodak Portra 160", K_AR + "e4051_Portra_160.pdf", "ka_e4051_portra_160.pdf", ref=-1.051,
                char=dict(frame=(81.4, 102.1, 266.0, 286.6), xr=(-4.0, 1.0), yr=(4.0, 0.0)),
                sens=dict(frame=(73.8, 348.0, 274.2, 499.6), xr=(250, 750), yr=(3.0, -1.0)),
                dyes=dict(frame=(355.1, 101.2, 539.5, 285.5), xr=(400, 700), yr=(2.5, 0.0), map={65: "N", 66: "Dmin"})),
    kodak_still("kodak_portra800", "Kodak Portra 800", K_AL + "e4040_portra_800.pdf", "ka_e4040_portra_800.pdf", ref=-1.74,
                char=dict(frame=(81.6, 74.5, 266.2, 258.9), xr=(-4.0, 1.0), yr=(4.0, 0.0), note="EI 800 (normal) curves; "
                          "the sheet's x labels -2.0 / -3.0 are swapped, so x comes from the frame (-4.0 .. +1.0)"),
                sens=dict(frame=(350.2, 313.7, 550.9, 465.4), xr=(250, 750), yr=(4.0, 0.0)),
                dyes=dict(frame=(81.1, 101.8, 265.4, 286.1), xr=(400, 700), yr=(2.5, 0.0), map={36: "N", 35: "Dmin"}), dyes_page=4),
    kodak_still("kodak_ektar100", "Kodak Ektar 100", K_AR + "e4046_ektar_100.pdf", "ka_e4046_ektar_100.pdf", ref=-0.84,
                char=dict(frame=(81.2, 107.9, 265.7, 292.4), xr=(-3.0, 2.0), yr=(4.0, 0.0)),
                sens=dict(frame=(74.2, 356.6, 274.7, 508.0), xr=(250, 750), yr=(3.0, 0.0)),
                dyes=dict(frame=(357.5, 106.0, 541.8, 290.4), xr=(400, 700), yr=(2.5, 0.0), map={67: "N", 68: "Dmin"})),
    kodak_still("kodak_gold200", "Kodak Gold 200", K_AR + "E7022_Gold_200.pdf", "ka_E7022_Gold_200.pdf", ref=-1.14,
                char=dict(frame=(81.7, 101.3, 266.2, 285.8), xr=(-3.0, 1.0), yr=(4.0, 0.0),
                          note="x labels printed without minus signs (3.0 2.0 1.0 0.0 1.0): -3 .. +1"),
                sens=dict(frame=(75.0, 347.0, 275.0, 499.0), xr=(250, 750), yr=(4.0, 0.0), min_items=3, join=True, min_span=10,
                          chain_map={0: "B", 2: "G", 1: "G", 4: "R", 3: "R"},
                          note="curves drawn in short pieces: joined end to end; the two short blue-region branches are taken "
                               "as the magenta (upper) and cyan (lower) layers' blue sensitivity"),
                dyes=dict(frame=(357.1, 102.9, 541.4, 287.2), xr=(400, 700), yr=(2.5, 0.0), map={129: "N", 130: "Dmin"})),
    kodak_still("kodak_ultramax400", "Kodak Ultramax 400", K_AR + "E7023_max_400.pdf", "ka_E7023_max_400.pdf", ref=-1.44,
                char=dict(frame=(81.1, 112.7, 265.9, 297.4), xr=(-4.0, 1.0), yr=(4.0, 0.0)),
                sens=dict(frame=(76.6, 371.0, 277.6, 522.6), xr=(250, 750), yr=(4.0, 0.0)),
                dyes=dict(frame=(357.2, 113.0, 541.5, 297.2), xr=(400, 700), yr=(2.5, 0.0), map={66: "N", 65: "Dmin"})),

    dict(id="kodak_5213", name="Kodak Vision3 200T 5213", url=K_MP + "VISION-200T-Sellsheet_US_4PG-EN.pdf",
         file="km_VISION-200T-Sellsheet_US_4PG-EN.pdf",
         char=dict(page=3, frame=(357.5, 120.4, 542.1, 304.9), xr=(-8.0, 8.0), yr=(3.0, 0.0), xunit="stops",
                   density="Status M (ECN-2)", illuminant="3200K",
                   note="Camera Stops axis; here it agrees with the log-H labels (-3.684 .. 1.116 = 16 stops over the frame)"),
         sens=dict(page=3, frame=(351.4, 513.5, 552.0, 663.8), map={101: "B", 100: "G", 102: "R"},
                   note="Effective exposure 1/25 s, ECN-2, Status M, D = 0.2 above D-min"),
         dyes=dict(page=4, frame=(77.9, 171.9, 262.2, 356.3), map={30: "D30", 31: "D31", 32: "D32", 28: "N", 29: "Dmin"},
                   note="peak-normalized C / M / Y, D-mins subtracted")),
    # black-and-white (diffuse visual density; one curve: the recommended development)
    dict(id="kodak_trix400", name="Kodak Tri-X 400", url=K_AR + "f4017_TriX.pdf", file="ka_f4017_trix_320400.pdf",
         char=dict(page=7, frame=(81.4, 63.5, 265.8, 248.0), xr=(-4.0, 1.0), yr=(4.0, 0.0), xunit="logH", iso=400, mono=True,
                   map={22: "N"}, density="diffuse visual", illuminant="daylight",
                   note="400TX 35 mm, D-76 large tank 8 min (recommended 7 3/4 min at 20 C); x labels printed without minus "
                        "signs; grey at Log H = log10(14.5 / 400) as on Kodak's colour sheets"),
         sens=dict(page=6, frame=(86.9, 291.7, 287.4, 443.0), xr=(250, 750), yr=(4.0, 0.0), mono=True, map={69: "N"},
                   note="D = 0.3 above gross fog")),
    dict(id="kodak_tmax100", name="Kodak T-Max 100", url=K_AR + "f4016_TMax_100.pdf", file="ka_f4016_TMax_100.pdf",
         char=dict(page=7, frame=(355.6, 57.0, 540.0, 241.5), xr=(-4.0, 1.0), yr=(4.0, 0.0), xunit="logH", iso=100, mono=True,
                   map={106: "N"}, density="diffuse visual", illuminant="daylight",
                   note="D-76 small tank, the middle of the three development times charted (legend text unreadable in the PDF)"),
         sens=dict(page=7, frame=(74.6, 498.5, 275.1, 650.0), xr=(250, 750), yr=(2.0, -2.0), mono=True, map={75: "N"},
                   note="D = 0.3 above D-min; y labels printed without minus signs")),
    dict(id="kodak_tmax400", name="Kodak T-Max 400", url=K_AR + "f4043_TMax_400.pdf", file="ka_f4043_tmax_400.pdf",
         char=dict(page=7, frame=(83.9, 56.5, 268.3, 241.0), xr=(-4.0, 1.0), yr=(4.0, 0.0), xunit="logH", iso=400, mono=True,
                   map={12: "N"}, density="diffuse visual", illuminant="daylight", note="D-76 small tank 8 min (recommended)"),
         sens=dict(page=6, frame=(361.6, 469.9, 562.1, 621.7), xr=(250, 750), yr=(4.0, 0.0), mono=True, map={106: "N"},
                   note="D = 0.3 above D-min")),
    dict(id="fuji_superia400", name="Fujicolor Superia X-TRA 400",
         url="https://asset.fujifilm.com/www/au/files/2020-09/40059ce8ae164eb2c37523b3610303c8/films_superia-xtra400_datasheet_01.pdf",
         file="fj_films_superia-xtra400_datasheet_01.pdf",
         char=dict(page=5, frame=(85.1, 104.5, 280.8, 277.5), xunit="logH", iso=400, split_runs=True, min_items=4, min_span=1.0, draws=[40],
                   density="Status M (CN-16)", illuminant="daylight", note="grey at log10(14.5 / ISO) (no reference on the sheet)"),
         sens=dict(page=5, frame=(339.1, 104.8, 533.6, 275.6), ycal=((219.1, 0.0), (161.9, 1.0)), split_runs=True, min_items=4, draws=[48],
                   min_span=20, note="relative log sensitivity: 1.0 = the grid spacing (the sheet's scale bar); Status M, D = 1.0 "
                                     "above D-min"),
         dyes=dict(page=5, frame=(333.5, 388.4, 538.7, 536.8), split_runs=True, min_items=4, min_span=50, draws=[60],
                   note="mid-scale neutral and D-min only")),

    dict(id="kodak_5207", name="Kodak Vision3 250D 5207", url=K_MP + "VISION3-250D-Technical-Data-EN.pdf",
         file="km_VISION3-250D-Technical-Data-EN.pdf",
         char=dict(raster=True, mode="parallel", page=2, xref=9, frame_px=(90, 98.5, 630.5, 639.5), seed_x=200,
                   xcal=((90, -8.0), (630.5, 8.0)), ycal=((639.5, 0.0), (98.5, 3.0)), xunit="stops",
                   density="Status M (ECN-2)", illuminant="5500K",
                   note="raster chart (no vector data in the sheet): curves followed column by column; x from the frame "
                        "(camera stops -8 .. +8, agreeing with the log-H labels -3.7 .. 1.1)"),
         sens=dict(raster=True, page=3, xref=15, xcal=((104.5, 250), (693.5, 750)), ycal=((602.5, 0.0), (158.0, 4.0)),
                   ymin=160, ymax=600, tol=6, reject=0.15, mask_rows=(158, 269, 380, 491, 602.5),
                   mask_cols=(164, 223, 281, 340, 399, 458, 517, 575, 634),
                   guides={"B": [(360, 1.53), (370, 1.65), (380, 1.95), (390, 2.15), (400, 2.38), (410, 2.38), (420, 2.35), (430, 2.38), (440, 2.42), (450, 2.36), (460, 2.42), (468, 2.49), (473, 2.4), (480, 2.05), (490, 1.55), (500, 1.05), (510, 0.6), (520, 0.1)],
                           "G": [(400, 0.63), (420, 0.5), (440, 0.35), (450, 0.4), (460, 0.55), (470, 0.6), (480, 0.95), (490, 1.45), (500, 1.8), (510, 1.95), (520, 2.07), (530, 2.2), (540, 2.32), (550, 2.42), (560, 2.32), (570, 2.2), (580, 2.05), (590, 1.5), (600, 0.35)],
                           "R": [(530, 0.05), (540, 0.03), (550, 0.1), (560, 0.3), (570, 0.55), (580, 1.0), (590, 1.6), (600, 1.88), (610, 2.05), (620, 2.2), (630, 2.25), (640, 2.32), (650, 2.39), (655, 2.38), (660, 2.25), (670, 1.95), (680, 1.6), (690, 1.1), (700, 0.15)]},
                   note="raster chart: snap-to-line digitizing along a path read off the chart; Status M, D = 0.2 above D-min")),
    dict(id="kodak_5203", name="Kodak Vision3 50D 5203", url=K_MP + "VISION3_50D_5203_TI-2657_Technical-Data_EN.pdf",
         file="km_VISION3_50D_5203_TI-2657_Technical-Data_EN.pdf",
         char=dict(raster=True, mode="parallel", page=2, xref=9, frame_px=(110.5, 92, 651, 632.5), seed_x=200,
                   xcal=((110.5, -3.03), (651, 2.006)), ycal=((632.5, 0.0), (92, 3.0)), xunit="logH", logHref=-0.512,
                   density="Status M (ECN-2)", illuminant="5500K",
                   note="raster chart; x from the log-H labels at the frame edges (-3.03 / 2.006; the camera-stop scale "
                        "below, 16 stops, is not to scale); grey (camera stop 0) at the centre, log H -0.512; the R curve is "
                        "dotted (gaps interpolated)"),
         sens=dict(raster=True, page=3, xref=15, xcal=((126.0, 250), (714.0, 750)), ycal=((498.5, 0.0), (55.0, 4.0)),
                   ymin=57, ymax=496, tol=6, reject=0.15, mask_rows=(55, 165, 276, 387, 498.5),
                   mask_cols=(185, 243, 302, 361, 420, 479, 537, 596, 655),
                   guides={"B": [(360, 0.15), (370, 0.35), (380, 0.65), (390, 1.05), (400, 1.45), (410, 1.55), (420, 1.55), (430, 1.58), (440, 1.62), (450, 1.6), (460, 1.7), (467, 1.82), (475, 1.68), (480, 1.4), (490, 0.65), (499, 0.02)],
                           "G": [(478, 0.02), (485, 0.4), (490, 0.65), (500, 0.92), (510, 1.05), (520, 1.2), (530, 1.35), (540, 1.52), (550, 1.6), (560, 1.48), (570, 1.35), (580, 1.2), (585, 0.95), (591, 0.02)],
                           "R": [(574, 0.02), (580, 0.4), (590, 0.85), (600, 1.1), (610, 1.25), (620, 1.3), (630, 1.38), (640, 1.5), (650, 1.57), (655, 1.55), (660, 1.45), (670, 0.8), (677, 0.02)]},
                   note="raster chart: snap-to-line digitizing; the printed y labels are misplaced: y from the grid (1.0 "
                        "per grid step; only the shape matters); Status M, D = 0.2 above D-min")),

    dict(id="fuji_velvia100", name="Fujichrome Velvia 100",
         url="https://asset.fujifilm.com/www/au/files/2020-09/f6d64145b4ae7368a8b5abfdb96e5649/films_velvia-100_datasheet_01.pdf",
         file="fj_films_velvia-100_datasheet_01.pdf",
         char=dict(page=7, frame=(86.0, 174.2, 281.9, 347.5), xcal=((107.6, -3.0), (281.8, 1.0)), ycal=((347.2, 0.0), (174.2, 4.0)),
                   map={143: "R", 142: "G", 144: "B"}, min_items=4, monotone="down", xunit="logH", logHref=-1.0,
                   density="Status A (E-6)", illuminant="daylight",
                   note="reversal; axis text is outlined in the PDF: x / y from the grid lines (0.5 log H, 0.5 D); grey at "
                        "log10(10 / ISO), the ISO 2240 speed exposure"),
         sens=dict(page=7, frame=(335.5, 174.9, 533.8, 345.1), xcal=((347.0, 400), (521.8, 700)), ycal=((262.8, 0.0), (205.1, 1.0)),
                   draws=[292], split_runs=True, min_items=4, min_span=20,
                   note="relative log sensitivity from the grid lines; Status A, D = 1.0 above D-min"),
         dyes=dict(page=7, frame=(333.2, 449.4, 534.4, 596.8), xcal=((345.0, 400), (522.2, 700)), ycal=((596.8, 0.0), (477.7, 1.0)),
                   draws=[22], split_runs=True, single_dyes=True, min_items=4, min_span=50, note="separated dyes, peak-normalized")),

    # ILFORD black-and-white (raster charts; x from the labelled grid lines, 0.5 log H and 0.5 D per grid step)
    ilford("ilford_hp5", "ILFORD HP5 Plus", "ILFORD_HP5_PLUS.pdf", "Nov 2018",
           char=dict(page=4, xref=18, frame_px=(8, 7, 414, 276), xcal=((98, 1.0), (370, 4.0)), ycal=((276, 0.0), (98, 2.0)),
                     seed_x=200, seeds=[197.5], xlim=(0.0, 4.08), note="ILFOTEC HC (1+31) 6 1/2 min at 20 C, intermittent agitation (35 mm)"),
           sens=dict(page=0, xref=55, frame_px=(13, 11, 418, 186), xcal=((72.5, 400), (359.5, 650)), ycal=((72, 1.0), (129, 0.5)),
                     note="wedge spectrogram to tungsten light (2850 K); x from the tick marks below the frame")),
    ilford("ilford_fp4", "ILFORD FP4 Plus", "ILFORD_FP4_PLUS.pdf", "Nov 2018",
           char=dict(page=4, xref=38, frame_px=(8, 7, 395, 263), xcal=((94, 1.0), (353, 4.0)), ycal=((263, 0.0), (94, 2.0)),
                     seed_x=200, seeds=[195.5], xlim=(0.0, 4.12), note="roll film, ILFOTEC HC (1+31) 8 min at 20 C, intermittent agitation"),
           sens=dict(page=0, xref=17, frame_px=(10, 12, 394, 178), xcal=((66.5, 400), (338.5, 650)), ycal=((54, 1.0), (109, 0.5)),
                     note="wedge spectrogram to tungsten light (2850 K); x from the tick marks below the frame")),
    ilford("ilford_panf", "ILFORD Pan F Plus", "ILFORD_PANF_PLUS.pdf", "undated",
           char=dict(page=3, xref=48, frame_px=(11, 42, 417, 317), xcal=((101, 1.0), (372, 4.0)), ycal=((317, 0.0), (133, 2.0)),
                     seed_x=300, seeds=[223.5], xlim=(0.0, 4.3), note="roll film, ILFOTEC HC (1+31) 4 min at 20 C, intermittent agitation"),
           sens=dict(page=0, xref=32, frame_px=(9, 8, 848, 363), margin=5, xcal=((130.5, 400), (734.5, 650)),
                     ycal=((129, 1.0), (245.5, 0.5)), note="wedge spectrogram to tungsten light (2850 K); x from the tick marks")),
    ilford("ilford_delta100", "ILFORD Delta 100 Professional", "ILFORD_DELTA_100.pdf", "Apr 2023",
           char=dict(page=3, xref=37, frame_px=(10, 10, 442, 294), xcal=((104.5, 1.0), (393.5, 4.0)), ycal=((293.5, 0.0), (198.5, 1.0)),
                     seed_x=300, seeds=[196.0], xlim=(0.0, 3.98), note="roll film, ID-11 stock 8 1/2 min at 20 C, intermittent agitation; the "
                     "'2.0' density label is printed one grid step low (the '1.0' label and the other Ilford sheets: 0.5 per step)"),
           sens=dict(page=0, xref=16, frame_px=(8, 11, 437, 192), xcal=((71.5, 400), (378.5, 650)), ycal=((65, 1.0), (131, 0.5)),
                     note="wedge spectrogram to tungsten light (2850 K); x from the tick marks below the frame")),
    ilford("ilford_delta3200", "ILFORD Delta 3200 Professional", "ILFORD_DELTA_3200.pdf", "Jun 2025",
           char=dict(page=4, xref=47, frame_px=(7, 11, 498, 334), xcal=((114, 1.0), (443, 4.0)), ycal=((334, 0.0), (118, 2.0)),
                     thick=7, tol=1.5, fill=True,
                     paths=[[(0, .295), (.3, .3), (.45, .312), (.51, .322), (.56, .332), (.62, .35), (.67, .366), (.73, .393), (.78, .42),
                             (.84, .449), (.89, .48), (.95, .51), (1.05, .579), (1.16, .653), (1.27, .727), (1.42, .825), (1.6, .949),
                             (1.78, 1.065), (2, 1.198), (2.24, 1.324), (2.7, 1.548), (3, 1.673), (3.3, 1.783), (3.6, 1.884), (3.9, 1.95), (4.2, 2.015)]], xlim=(0.0, 4.2),
                     mask_rows=(11, 64, 118, 172, 226, 280, 334),
                     note="ILFOTEC DD-X 1+4, the 9 min curve of 7 / 9 / 12 / 16 min (EI 3200 is 9 1/2 min); the curve's "
                          "speed point is taken as EI 3200 (Ilford: ISO 1000 in ID-11; EI 3200 with extended development)"),
           sens=dict(page=0, xref=23, frame_px=(15, 8, 442, 192), xcal=((77.5, 400), (380.5, 650)), ycal=((54, 1.0), (116, 0.5)),
                     source_K=2856.0, note="wedge spectrogram to tungsten light (2856 K on this sheet); x from the tick marks below the frame")),
    ilford("ilford_delta400", "ILFORD Delta 400 Professional", "ILFORD_DELTA_400.pdf", "undated",
           char=dict(page=5, xref=24, frame_px=(10, 10, 440, 293), xcal=((104, 1.0), (392, 4.0)), ycal=((293, 0.0), (198.5, 1.0)),
                     seed_x=300, seeds=[131.5], xlim=(0.0, 4.3), note="ID-11 stock 8 min at 24 C, intermittent agitation"),
           sens=dict(page=0, xref=59, frame_px=(15, 8, 442, 192), xcal=((77.5, 400), (380.5, 650)), ycal=((54, 1.0), (116, 0.5)),
                     note="wedge spectrogram to tungsten light (2850 K); the image is the same as on the Delta 3200 sheet")),
    ilford("harman_xp2", "HARMAN XP2 Super", "HARMAN_XP2_SUPER.pdf", "undated",
           char=dict(page=2, xref=10, frame_px=(8, 5, 253, 168), xcal=((63, 1.0), (227, 4.0)), ycal=((168, 0.0), (60, 2.0)),
                     seed_x=150, seeds=[97.5], xlim=(0.0, 4.33), mask_rows=(5, 33, 60, 87, 114, 141, 168),
                     note="chromogenic (dye image), standard C-41; density as charted (diffuse)"),
           sens=dict(page=1, xref=4, frame_px=(13, 11, 418, 186), xcal=((72.5, 400), (359.5, 650)), ycal=((72, 1.0), (129, 0.5)),
                     source_K=2856.0, note="wedge spectrogram to tungsten light (2856 K); the image is the same as on the HP5 "
                                           "Plus sheet")),
    ilford("ilford_ortho", "ILFORD Ortho Plus", "ILFORD_ORTHO_PLUS.pdf", "undated",
           char=dict(page=2, xref=8, frame_px=(98, 22, 521, 323), xcal=((98.5, 0.0), (520.5, 4.0)), ycal=((322.5, 0.0), (22.5, 3.5)),
                     thr=100, thick=7, tol=1.5, fill=True,
                     paths=[[(0, .076), (.5, .076), (1, .087), (1.2, .099), (1.4, .122), (1.5, .15), (1.6, .18), (1.7, .233), (1.8, .273),
                             (1.9, .322), (2, .37), (2.1, .426), (2.2, .489), (2.3, .542), (2.4, .612), (2.5, .668), (2.75, .832), (3, 1.003),
                             (3.25, 1.175), (3.5, 1.33), (3.75, 1.424), (4, 1.493)]], xlim=(0.0, 4.0),
                     note="pictorial contrast: ID-11 stock 8 min at 20 C (G-bar 0.62; the 10 min / 0.70 curve not used); "
                          "grey grid lines left out by the darkness threshold"),
           sens=dict(page=0, xref=544, frame_px=(10, 8, 506, 220), xcal=((82.5, 400), (366.5, 600)), ycal=((73, 1.0), (150, 0.5)),
                     note="wedge spectrogram to tungsten light (2850 K); orthochromatic: no response above about 565 nm")),
    # print films / papers (stocks.py PRINTS). Supplied as PDFs by the user (fujifilm.com / kodakalaris are not reachable here).
    dict(id="fuji_3513", name="Fujifilm Eterna-CP 3513DI",
         url="FUJIFILM motion picture film manual (Fujifilm publication, Eterna-CP 3513DI / 3613DI section, manual pp. 50-53; "
             "supplied as a PDF)",
         file="076_fujifilm_motion_picture_film_manual.pdf",
         char=dict(page=27, plot=(279.5, 164.1, 419.6, 274.9), xcal=((279.5, -0.6), (335.6, 1.4)), ycal=((274.9, 0.0), (164.1, 4.0)),
                   xunit="logH_raw", min_items=2, map={9: "B", 10: "G", 11: "R"}, xshift_ch={"G": 1.0, "B": 2.0},
                   density="Status A", illuminant="2854 K + CC-90Y + CC-60M + SC-41, 1/100 s",
                   note="no absolute log H on the chart: x from its 0.5 log H scale mark (28 pt per log H), placed near the 2383 "
                        "curves (the engine times each layer on the grey, so the offset does not change the picture); the "
                        "sheet shifted G and B by 1.0 log H to avoid overlapping: undone as G +1.0, B +2.0 (an assumption)"),
         notes="characteristic curves only: the manual charts no spectral sensitivity or dye density for 3513DI; the engine "
               "borrows the 2383 ones (see stocks.py)"),
    dict(id="kodak_endura", name="Kodak Professional Endura Premier Paper",
         url=K_AR + "e4070.pdf (KODAK Publication E-4070, March 2013; supplied as a PDF)", file="paper-endura-techpub-e4070.pdf",
         char=dict(page=3, plot=(364.7, 72.5, 549.2, 257.2), xcal=((364.7, -0.6), (549.2, 2.4)), ycal=((257.2, 0.0), (72.5, 3.0)),
                   xunit="logH_raw", min_items=2, map={8: "R", 9: "G", 10: "B"}, density="Status A (reflection)",
                   illuminant="0.5 s, RA-4",
                   note="charted -3.0 .. 0.0 log lux-s; shifted +2.4 log H into the engine's print table range (the engine times "
                        "each layer on the grey, so the offset does not change the picture)"),
         sens=dict(page=3, plot=(350.6, 315.7, 551.1, 467.3), xcal=((350.6, 250), (551.1, 750)), ycal=((467.3, -2.0), (315.7, 2.0)),
                   min_items=2, map={15: "B", 16: "G", 17: "R"}, note="Effective exposure 0.5 s, RA-4"),
         dyes=dict(page=4, plot=(76.8, 86.6, 261.3, 270.9), xcal=((76.8, 400), (261.3, 700)), ycal=((270.9, 0.0), (86.6, 2.5)),
                   min_items=2, map={28: "Y", 27: "M", 26: "C"}, note="diffuse spectral density, peak-normalized (1.0)")),
    # ---- 1.4.2: Fujifilm sheets supplied as PDFs (fujifilm.com blocks scripted downloads), Kodak sheets likewise (kodak.com)
    dict(id="fuji_velvia50", name="Fujichrome Velvia 50 (RVP)", url=F_DS + "(AF3-960E)", file="velvia50.pdf",
         char=dict(page=6, frame=(82.0, 106.9, 281.9, 286.1), xcal=((82.01, -3.0), (260.94, 1.0)), ycal=((286.08, 0.0), (106.89, 4.0)),
                   map={9: "R", 10: "G", 11: "B"}, min_items=4, monotone="down", xunit="logH", logHref=float(np.log10(10 / 50)),
                   extend={"B": ["R", "G"]}, density="Status A (E-6)", illuminant="daylight",
                   note="reversal; axis text outlined: x / y from the grid lines (0.5 log H, 0.5 D); the B curve is drawn only "
                        "down to D 1.5, where the three merge: continued along the mean of R and G; grey at log10(10 / ISO) "
                        "as for Velvia 100"),
         sens=dict(page=6, frame=(345.7, 106.3, 525.7, 285.5), xcal=((345.74, 400), (525.71, 700)), ycal=((225.77, 0.0), (166.77, 1.0)),
                   map={191: "B", 192: "G", 193: "R"}, min_items=4, note="log sensitivity from the grid lines; Status A, D = 1.0 above D-min"),
         dyes=dict(page=6, frame=(333.7, 410.1, 534.6, 556.9), xcal=((346.05, 400), (522.37, 700)), ycal=((498.61, 0.5), (439.87, 1.0)),
                   map={485: "Y", 487: "M", 486: "C"}, min_items=4, note="separated dyes, peak-normalized")),
    dict(id="fuji_provia100f", name="Fujichrome Provia 100F (RDP III)", url=F_DS + "(AF3-036E)", file="FUJICHROME_PROVIA_100F.pdf",
         char=dict(raster=True, mode="mask", page=5, masks={52: "R", 51: "G", 53: "B"}, frame_px=(127, 37, 967, 782),
                   xcal=((220, -3.0), (967, 1.0)), ycal=((781.5, 0.0), (37, 4.0)), monotone="down", xunit="logH", logHref=-1.0,
                   extend={"G": ["R"], "B": ["R", "G"]}, density="Status A (E-6)", illuminant="daylight",
                   note="raster chart drawn as one 1-bit mask per colour (the curves are dashed: gaps interpolated); G and B are "
                        "drawn only down to D 1.85 / 2.6, where they merge with R (one line there also on the Professional Data Guide's chart): "
                        "continued along R; grey at log10(10 / ISO)"),
         sens=dict(page=5, frame=(338.2, 172.0, 538.3, 348.9), xcal=((349.63, 400), (527.86, 700)), ycal=((263.13, 0.0), (203.74, 1.0)),
                   map={25: "B", 24: "G", 23: "R"}, min_items=4, note="log sensitivity from the grid lines; Status A, D = 1.0 above D-min"),
         dyes=dict(raster=True, mode="mask", page=5, masks={56: "Y", 57: "M", 58: "C"}, frame_px=(113, 12, 951, 628),
                   xcal=((163, 400), (903.5, 700)), ycal=((628.5, 0.0), (127.5, 1.0)), note="separated dyes, peak-normalized; 1-bit masks")),
    dict(id="fuji_pro400h", name="Fujicolor Pro 400H", url=F_DS + "(AF3-176E)", file="FUJICOLOR_PRO_400H.pdf",
         char=dict(page=7, frame=(78.6, 105.0, 285.5, 249.1), xcal=((78.63, -4.0), (285.52, 1.0)), ycal=((249.09, 0.0), (105.04, 3.5)),
                   draws=[66], split_runs=True, min_items=4, min_span=1.0, xunit="logH", iso=400, density="Status M (C-41)",
                   illuminant="daylight", note="grey at log10(14.5 / ISO) (no reference on the sheet)"),
         sens=dict(page=7, frame=(323.8, 104.7, 515.7, 258.1), xcal=((346.87, 400), (504.48, 700)), ycal=((206.96, 0.0), (155.83, 1.0)),
                   draws=[365], split_runs=True, min_items=4, min_span=20,
                   note="relative log sensitivity (the sheet's 1.0 bar); Status M, D = 1.0 above D-min; the fourth (cyan-sensitive) "
                        "layer, dashed, is not modelled (it works through the interimage effect)"),
         dyes=dict(page=7, frame=(334.7, 374.4, 533.9, 538.7), xcal=((334.86, 400), (522.71, 700)), ycal=((538.69, 0.0), (386.04, 2.0)),
                   draws=[624], split_runs=True, min_items=4, min_span=50, note="mid-scale neutral and D-min only")),
    dict(id="fuji_acros2", name="Fujifilm Neopan 100 Acros II", url=F_DS + "(AF3-0258E)", file="NEOPAN_100_ACROSII_135.pdf",
         char=dict(raster=True, mode="parallel", page=2, xref=24, frame_px=(125, 101, 880, 555), xcal=((275.5, -3.0), (880, 1.0)),
                   ycal=((555, 0.0), (101, 3.0)), seed_x=650, seeds=[333.5, 375.0, 406.5], pick=1, mono=True, xlim=(-3.2, 0.5),
                   mask_rows=(101, 177, 252, 328, 404, 480, 555), xunit="logH", iso=100, density="diffuse visual", illuminant="daylight",
                   note="D-76 20 C small tank, the 7 min curve of 4 / 7 / 10 min (the sheet's D-76 time at 20 C: 7 1/4 min)"),
         sens=dict(raster=True, page=2, xref=22, xcal=((130.0, 400), (764.5, 700)), ycal=((477.0, 0.0), (270.0, 1.0)), ymin=100, ymax=680,
                   tol=6, reject=0.12, mask_rows=(270, 477), mask_cols=(341, 553), source_K=5400.0,
                   guides={"N": [(400, 0.30), (420, 0.33), (440, 0.39), (460, 0.38), (480, 0.33), (497, 0.24), (510, 0.33), (520, 0.41), (535, 0.50), (550, 0.56), (565, 0.60), (580, 0.67), (590, 0.62), (600, 0.56), (612, 0.49), (618, 0.52), (625, 0.58), (630, 0.53), (635, 0.46), (640, 0.50), (645, 0.53), (650, 0.49), (652, 0.30), (654, 0.10), (657, -0.11), (662, -0.38)]},
                   note="spectrogram to daylight (5400 K): read as log sensitivity (the sheet's 1.0 bar), the source divided out as a "
                        "5400 K blackbody (an estimate of the sheet's light)")),
    dict(id="fuji_eterna500", name="Fujicolor Eterna 500 (8573)", url=F_MP, file="076_fujifilm_motion_picture_film_manual.pdf",
         char=dict(page=13, frame=(265.1, 83.7, 438.9, 208.5), xcal=((277.54, -6.0), (426.47, 6.0)), ycal=((208.48, 0.0), (83.69, 3.0)),
                   map={6: "R", 5: "G", 4: "B"}, min_items=3, xunit="stops", density="Status M (ECN-2)", illuminant="3200K",
                   note="camera-stop axis (0 = normal exposure at EI 500)"),
         sens=dict(file="ETERNA500.pdf", page=2, frame=(343.4, 410.8, 541.5, 528.3), xcal=((343.42, 400), (530.1, 700)),
                   ycal=((528.32, 0.0), (449.98, 2.0)), map={1236: "B", 1237: "G", 1238: "R"}, min_items=4,
                   note="ETERNA 500 brochure (Ref. No. KB-501E, supplied as a PDF): relative log sensitivity, arbitrary three-colour "
                        "densities, D = 0.40 above D-min; axis text outlined: x / y from the grid lines")),
    dict(id="fuji_eterna250d", name="Fujicolor Eterna 250D (8563)", url=F_MP, file="076_fujifilm_motion_picture_film_manual.pdf",
         char=dict(page=17, frame=(265.1, 83.7, 438.9, 208.5), xcal=((277.54, -6.0), (426.47, 6.0)), ycal=((208.48, 0.0), (83.69, 3.0)),
                   map={4: "R", 5: "G", 6: "B"}, min_items=3, xunit="stops", density="Status M (ECN-2)", illuminant="5400K",
                   note="camera-stop axis (0 = normal exposure at EI 250); the manual charts no spectral data")),
    dict(id="fuji_eternavivid160", name="Fujicolor Eterna Vivid 160 (8543)", url=F_MP, file="076_fujifilm_motion_picture_film_manual.pdf",
         char=dict(page=7, frame=(265.1, 83.7, 438.9, 208.5), xcal=((277.54, -6.0), (426.47, 6.0)), ycal=((208.48, 0.0), (83.69, 3.0)),
                   map={4: "R", 3: "G", 2: "B"}, min_items=3, xunit="stops", density="Status M (ECN-2)", illuminant="3200K",
                   note="camera-stop axis (0 = normal exposure at EI 160); the manual charts no spectral data")),
    dict(id="kodak_e100", name="Kodak Ektachrome E100", url=K_AL + "e4000_ektachrome_100.pdf", file="e4000_ektachrome_100.pdf",
         char=dict(page=2, frame=(368.7, 393.0, 553.9, 543.0), xcal=((368.7, -3.0), (507.6, 0.0)), ycal=((543.0, 0.0), (404.7, 3.0)),
                   map={64: "R", 65: "G", 66: "B"}, monotone="down", xunit="logH", logHref=-1.0, density="Status A (E-6)",
                   illuminant="daylight", note="reversal; x / y from the tick marks; grey at log10(10 / ISO) as for the Fujichrome sheets"),
         sens=dict(page=3, frame=(74.34, 106.97, 274.89, 258.5), xr=(250, 750), yr=(2.0, -2.0), map={40: "B", 39: "G", 41: "R"},
                   note="Effective exposure 1/10 s, E-6, END = 1.0"),
         dyes=dict(page=3, frame=(71.2, 372.0, 271.7, 500.0), xcal=((71.3, 400), (271.7, 700)), ycal=((499.8, 0.0), (372.1, 1.2)),
                   map={73: "D73", 76: "D76", 77: "D77", 78: "N"}, note="normalized dyes (visual neutral 1.0, 5000 K viewing)")),
    dict(id="kodak_5222", name="Eastman Double-X 5222", url=K_MP + "DOUBLEX-Technical-Data-EN.pdf", file="DOUBLEX-Technical-Data-EN.pdf",
         char=dict(raster=True, mode="parallel", page=2, xref=10, frame_px=(101, 100, 668, 666), xcal=((101, -3.0), (668, 1.0)),
                   ycal=((666, 0.0), (100, 4.0)), seed_x=450, seeds=[323.0, 394.0, 442.5, 475.0, 496.5], pick=2, mono=True, xlim=(-3.0, -0.4), maxrun=14,
                   xunit="logH", iso=250, density="Status M (blue)", illuminant="daylight",
                   note="D-96 at 21 C: the 6 1/2 min curve (gamma 0.66, the sheet's recommended control gamma 0.65 - 0.70); x labels "
                        "printed without minus signs; grey at log10(14.5 / 250), EI 250 daylight"),
         sens=dict(raster=True, page=2, xref=11, xcal=((103.0, 250), (719.0, 750)), ycal=((397.0, 0.0), (164.0, 2.0)), ymin=50, ymax=510,
                   tol=5, reject=0.12, mask_rows=(164, 280, 397), mask_cols=(103, 165, 227, 288, 350, 412, 473, 535, 597, 658, 719),
                   guides={"N": [(400, 2.0), (410, 2.05), (425, 2.08), (440, 2.05), (450, 2.0), (470, 1.85), (490, 1.68), (500, 1.58), (510, 1.52), (520, 1.52), (540, 1.58), (560, 1.65), (575, 1.67), (590, 1.62), (600, 1.58), (610, 1.58), (620, 1.6), (628, 1.55), (635, 1.4), (640, 1.15), (650, 0.6), (660, 0.05), (668, -0.5)]},
                   note="D = 0.3 above gross fog (the upper curve); raster chart: snap-to-line digitizing")),
    # ---- 1.5.1: stocks that had preset curves until now (sheets in Japanese from fujifilm.com, and FUJIFILM Professional Data Guide)
    dict(id="fuji_astia100f", name="Fujichrome Astia 100F (RAP F)", url=F_JP + "(163AR094B)", file="astia.pdf",
         char=dict(page=7, frame=(90.6, 119.8, 286.5, 292.9), xcal=((112.11, -3.0), (286.39, 1.0)), ycal=((292.86, 0.0), (119.83, 4.0)),
                   map={15: "R", 17: "G", 16: "B"}, min_items=4, monotone="down", xunit="logH", logHref=-1.0, density="Status A (E-6)",
                   illuminant="daylight", note="reversal; x / y from the grid lines (0.5 log H, 0.5 D); grey at log10(10 / ISO) as for "
                                               "the other Fujichrome sheets"),
         sens=dict(page=7, frame=(330.7, 119.8, 531.8, 295.6), xcal=((342.4, 400), (519.59, 700)), ycal=((209.15, 0.0), (151.03, 1.0)),
                   draws=[21], split_runs=True, min_items=4, min_span=20, note="log sensitivity from the grid lines; Status A, D = 1.0 above D-min"),
         dyes=dict(page=7, frame=(330.8, 390.9, 531.9, 538.3), xcal=((342.52, 400), (519.71, 700)), ycal=((538.28, 0.0), (419.25, 1.0)),
                   draws=[24], split_runs=True, single_dyes=True, min_items=4, min_span=50, note="separated dyes, peak-normalized")),
    dict(id="fuji_pro160ns", name="Fujicolor Pro 160NS", url=F_JP + "(163AR109A)", file="pro160ns.pdf",
         char=dict(page=7, frame=(88.4, 117.7, 287.5, 295.9), xcal=((88.39, -4.0), (266.09, 0.0)), ycal=((295.86, 0.0), (117.7, 4.0)),
                   draws=[90], split_runs=True, min_items=4, min_span=1.0, xunit="logH", iso=160, density="Status M (CN-16)",
                   illuminant="daylight", note="grey at log10(14.5 / ISO) (no reference on the sheet)"),
         sens=dict(page=7, frame=(332.5, 117.5, 532.8, 294.2), xcal=((343.94, 400), (520.29, 700)), ycal=((235.29, 0.0), (176.41, 1.0)),
                   draws=[115], split_runs=True, min_items=4, min_span=20,
                   note="relative log sensitivity (the sheet's 1.0 bar); Status M, D = 1.0 above D-min; the fourth (cyan-sensitive) "
                        "layer, dashed, is not modelled (it works through the interimage effect)"),
         dyes=dict(page=7, frame=(332.2, 384.5, 532.1, 548.9), xcal=((332.23, 400), (519.89, 700)), ycal=((548.89, 0.0), (417.71, 2.0)),
                   draws=[65], split_runs=True, min_items=4, min_span=50, note="mid-scale neutral and D-min only")),
    dict(id="fuji_reala100", name="Fujicolor Superia Reala (CS)", url=F_PDG, file=F_PDG_FILE,
         char=dict(page=30, frame=(341.9, 250.9, 482.9, 363.4), xcal=((341.9, -4.0), (482.9, 1.0)), ycal=((363.38, 0.0), (250.93, 4.0)),
                   draws=[51], split_runs=True, min_items=4, min_span=1.0, xunit="logH", iso=100, density="Status M (C-41 / CN-16)",
                   illuminant="daylight", note="grey at log10(14.5 / ISO) (no reference on the sheet)"),
         sens=dict(page=30, frame=(338.7, 89.1, 434.3, 172.6), xcal=((345.5, 400), (427.95, 700)), ycal=((144.62, 0.0), (116.62, 1.0)),
                   draws=[35], split_runs=True, min_items=4, min_span=20,
                   note="relative log sensitivity (the guide's 1.0 bar); Status M, D = 1.0 above D-min; the fourth (cyan-sensitive) "
                        "layer, dashed, is not modelled"),
         dyes=dict(page=30, frame=(468.1, 89.0, 566.1, 171.5), xcal=((473.55, 400), (559.55, 700)), ycal=((171.54, 0.0), (94.04, 2.0)),
                   draws=[45], split_runs=True, min_items=4, min_span=50, note="mid-scale neutral and D-min only")),
    dict(id="fuji_c200", name="Fujicolor C200", url="https://www.fujifilm.com (AF3-0249E, 2017)", file="c200.pdf",
         char=dict(raster=True, mode="parallel", page=5, xref=689, frame_px=(211.5, 31.5, 1835.5, 1468.5), xcal=((211.5, -4.0), (1654.0, 0.0)),
                   ycal=((1468.5, 0.0), (31.5, 4.0)), thr=100, thick=14, tol=14,
                   paths=[[(-3.63, 0.73), (-3.0, 0.765), (-2.75, 0.82), (-2.5, 0.9), (-2.0, 1.18), (-1.5, 1.52), (-1.0, 1.85), (-0.5, 2.17), (0.0, 2.51), (0.24, 2.67)],
                          [(-3.62, 0.43), (-3.0, 0.45), (-2.7, 0.5), (-2.5, 0.585), (-2.0, 0.86), (-1.5, 1.15), (-1.0, 1.48), (-0.5, 1.8), (0.0, 2.135), (0.365, 2.39)],
                          [(-3.62, 0.135), (-3.0, 0.17), (-2.5, 0.3), (-2.0, 0.535), (-1.5, 0.79), (-1.0, 1.1), (-0.5, 1.42), (0.0, 1.715), (0.305, 1.89)]],
                   mask_rows=(31.5, 210, 390, 571, 752.5, 931, 1114.5, 1293), xunit="logH", iso=200, density="Status M (CN-16)",
                   illuminant="daylight", note="raster chart; grey at log10(14.5 / ISO) (no reference on the sheet)"),
         sens=dict(raster=True, page=5, render=(306, 112, 530, 287, 8), xcal=((343.0, 400), (515.44, 700)), ycal=((228.2, 0.0), (170.56, 1.0)),
                   ymin=114, ymax=284, tol=8, thick=10, reject=0.2, thr=100, mask_rows=(170.56, 228.2), mask_cols=(343, 400.8, 458.25), mask_w=3,
                   guides={"B": [(399.9, 1.26), (418.2, 1.35), (430.8, 1.38), (447.4, 1.40), (459.9, 1.47), (471.4, 1.58), (479.8, 1.51), (487.1, 1.29), (491.6, 1.00), (495.0, 0.73), (500.0, 0.27), (506.9, 0.00)],
                           "G": [(461.0, -0.25), (466.6, 0.00), (478.7, 0.38), (487.1, 0.58), (495.4, 0.74), (503.7, 0.83), (520.0, 1.01), (535.0, 1.25), (547.5, 1.41), (559.0, 1.47), (568.4, 1.43), (573.6, 1.29), (578.2, 1.00), (581.9, 0.71), (586.1, 0.33), (589.6, 0.00), (593.4, -0.19), (598.0, -0.27)],
                           "R": [(565.2, 0.00), (572.5, 0.36), (580.9, 0.73), (591.3, 1.00), (600.1, 1.13), (608.0, 1.20), (624.7, 1.24), (640.3, 1.27), (647.6, 1.23), (653.9, 1.00), (660.1, 0.58), (666.4, 0.25), (672.2, 0.00), (674.7, -0.08)]},
                   note="raster chart in strips, traced on the rendered page; relative log sensitivity (the sheet's 1.0 bar); Status M, "
                        "D = 1.0 above D-min")),
    dict(id="fuji_neopan400", name="Fujifilm Neopan 400 Presto", url=F_JP + "(163AR0120A)", file="neopan400.pdf",
         char=dict(page=3, frame=(88.0, 269.1, 265.8, 375.8), xcal=((105.74, -3.0), (247.97, 1.0)), ycal=((375.76, 0.0), (269.07, 3.0)),
                   draws=[33], pick_run=2, min_items=4, mono=True, xunit="logH", iso=400, density="diffuse visual", illuminant="daylight",
                   note="D-76 20 C small tank, the 7 1/2 min curve (G-bar 0.54) of 7 1/2 / 8 3/4 / 12 min: the sheet's time for "
                        "EI 400 (p. 2; 8 3/4 min, used up to 1.5.0, is its time for EI 800)"),
         sens=dict(page=3, frame=(87.1, 442.2, 256.4, 588.0), xcal=((98.93, 400), (245.39, 700)), ycal=((539.51, 0.0), (490.9, 1.0)),
                   draws=[52], mono=True, min_items=4, source_K=5400.0,
                   note="spectrogram to daylight (5400 K): read as log sensitivity (the sheet's 1.0 bar), the source divided out as a "
                        "5400 K blackbody (an estimate of the sheet's light), as for Acros II")),
    dict(id="kodak_p3200", name="Kodak T-Max P3200", url="https://imaging.kodakalaris.com (F-4001)", file="p3200.pdf",
         char=dict(raster=True, mode="parallel", page=7, xref=31, frame_px=(82, 22, 555, 496), xcal=((82, -4.0), (555, 1.0)),
                   ycal=((496, 0.0), (22, 4.0)), mono=True, blend=(0, 1, 0.5), xunit="logH",
                   paths=[[(-3.76, 0.37), (-3.4, 0.44), (-3.2, 0.53), (-3.0, 0.67), (-2.5, 1.08), (-2.0, 1.45), (-1.5, 1.83), (-1.2, 2.03), (-1.0, 2.13), (-0.5, 2.4), (0.04, 2.68)],
                          [(-3.76, 0.345), (-3.5, 0.37), (-3.2, 0.455), (-3.0, 0.57), (-2.5, 0.9), (-2.0, 1.22), (-1.5, 1.55), (-1.0, 1.85), (-0.5, 2.1), (0.04, 2.34)]],
                   iso=3200, density="diffuse visual", illuminant="daylight",
                   note="T-MAX Developer 20 C small tank: 12 min (the sheet's time for EI 3200), halfway between the charted 11 and 13 min "
                        "curves; grey at log10(14.5 / 3200), EI 3200"),
         sens=dict(page=6, frame=(363.5, 315.6, 564.1, 467.1), xr=(250, 750), yr=(3.0, -1.0), mono=True, map={86: "N"},
                   note="D = 0.3 above D-min")),
    dict(id="foma_400", name="Fomapan 400 Action", url="https://www.foma.cz (Fomapan 400 Action, 04/23)", file="foma400.pdf",
         char=dict(raster=True, mode="parallel", page=0, render=(330, 375, 510, 545, 8), frame_px=(333.7, 381.1, 505.8, 542.0),
                   xcal=((344.43, -3.0), (451.92, -1.0)), ycal=((542.03, 0.0), (381.18, 3.0)), seed_x=410, seeds=[436.4, 456.3, 480.1], blend=(2, 1, 0.5),
                   mono=True, maxrun=40, xlim=(-3.17, -0.4), mask_rows=(435.53, 488.2), xunit="logH_rel", density="diffuse visual",
                   illuminant="daylight", note="Microphen stock 20 C, 8 min (recommended 8 - 9 min), halfway between the charted 7 and 9 min curves; relative "
                                               "exposure: grey from the curve's speed point (sources.ilford); lines drawn as outlines: traced on the rendered page"),
         sens=dict(raster=True, page=0, render=(320, 265, 520, 340, 8), xcal=((330.9, 400), (474.8, 700)), ycal=((329.7, 0.0), (281.7, 1.5)),
                   ymin=283, ymax=329, tol=8, thick=12, reject=0.12, mask_cols=(354.95, 379, 403, 426.9, 450.9, 474.8), mask_w=4, source_K=2850.0,
                   guides={"N": [(401.0, 0.356), (419.0, 0.481), (439.8, 0.550), (462.8, 0.594), (479.4, 0.556), (500.3, 0.700), (523.2, 0.825), (550.3, 0.750), (564.9, 0.825), (578.3, 0.912), (590.8, 0.869), (623.3, 1.006), (650.4, 1.113), (665.0, 1.163), (680.9, 1.175), (685.0, 1.056), (690.0, 0.650), (695.9, 0.056)]},
                   note="the sheet's axis has no scale and no light source (only 'S lambda'): read as an Ilford wedge spectrogram "
                        "(tungsten 2850 K, 1.5 log over the frame, source divided out), the reading that gives the blue-high shape of the "
                        "other conventional panchromatic films (a linear one would put the blue 0.5 log under the red): an estimate")),
]

# ---- push / pull: the sheets that chart several development times (extract.py -> data/push.json, gen.py push_curves).
# charts: relative development time (1: the time of the stock's curve above) -> how that chart is read (over the stock's own
# 'char' entry). stops: the relative time that push / pull by so many stops stands for: the sheet's own times for exposure
# indices one and two stops apart, or (one number) its time for a 2-stop push, the others in geometric steps - the same
# steps shorter for pull, where the sheets give no times. frames: the pushed films themselves are charted (Portra 800).
PUSH = {
    "kodak_trix400": dict(charts={6 / 8.0: dict(map={21: "N"}), 1.0: dict(map={22: "N"}), 10 / 8.0: dict(map={23: "N"}), 12 / 8.0: dict(map={20: "N"})},
                          stops=10.75 / 7.75, note="D-76 large tank 20 C: 6 / 8 / 10 / 12 min; normal 7 3/4 min, EI 1600 10 3/4 min"),
    "kodak_tmax100": dict(charts={0.83: dict(map={108: "N"}), 1.0: dict(map={106: "N"}), 1.21: dict(map={107: "N"})},
                          stops=8.25 / 6.5, note="D-76 small tank 20 C: the charted times are unreadable in the PDF; taken from the curves' contrast "
                          "(0.83 / 1 / 1.21 of the middle one) with the sheet's D-76 time factors (20 % less contrast: 0.8, 20 % more: "
                          "1.2); normal 6 1/2 min, EI 400 8 1/4 min"),
    "kodak_tmax400": dict(charts={6 / 8.0: dict(map={11: "N"}), 1.0: dict(map={12: "N"}), 11 / 8.0: dict(map={13: "N"})},
                          stops=9.25 / 7.5, note="D-76 small tank 20 C: 6 / 8 / 11 min; normal 7 1/2 min, EI 1600 9 1/4 min"),
    "kodak_p3200": dict(charts={9 / 12.0: dict(blend=(0, 0, 0.0), tol=6, paths=[[(-3.76, .33), (-3.5, .345), (-3.2, .41), (-3.0, .49), (-2.5, .73),
                                    (-2.0, .98), (-1.5, 1.29), (-1.0, 1.56), (-.5, 1.8), (.04, 2.02)]]),
                                11 / 12.0: dict(blend=(1, 1, 0.0)), 13 / 12.0: dict(blend=(0, 0, 0.0))},
                        stops={-2: 9.5 / 12, -1: 10.5 / 12, 1: 13.5 / 12, 2: 15.5 / 12},
                        note="T-MAX Developer small tank 20 C: 9 / 11 / 13 min (the 8 min curve runs into the 9 min one); EI 800 9 1/2, "
                             "EI 1600 10 1/2, EI 3200 12, EI 6400 13 1/2, EI 12500 15 1/2 min: +2 stops lies beyond the charted times"),
    "fuji_neopan400": dict(charts={1.0: dict(pick_run=2), 8.75 / 7.5: dict(pick_run=1), 12 / 7.5: dict(pick_run=0)},
                           stops={1: 8.75 / 7.5, 2: 13.5 / 7.5},
                           note="D-76 small tank 20 C: 7 1/2 / 8 3/4 / 12 min; EI 400 7 1/2, EI 800 8 3/4, EI 1600 13 1/2 min"),
    "foma_400": dict(charts={7 / 8.0: dict(blend=(2, 2, 0.0)), 9 / 8.0: dict(blend=(1, 1, 0.0)), 11 / 8.0: dict(blend=(0, 0, 0.0))}, stops=1.27,
                     note="Microphen 20 C: 7 / 9 / 11 min; no push times on the sheet: the middle of Kodak's three (1.23 / 1.27 / 1.39 for "
                          "2 stops): an estimate"),
    "kodak_portra800": dict(frames={1: dict(frame=(81.13, 314.06, 265.63, 498.52), map={23: "B", 24: "G", 25: "R"}),
                                    2: dict(frame=(357.64, 70.98, 542.19, 255.52), map={38: "B", 39: "G", 40: "R"})},
                            note="the sheet's own Push 1 (EI 1600) and Push 2 (EI 3200) charts, on the same log H axis")}

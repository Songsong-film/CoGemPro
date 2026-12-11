"""CoGem Pro - datasheet sources and how each chart is read (see extract.py).

char: characteristic curves. 'map' assigns the chart's vector paths (drawing index on the page) to channels R / G / B
      (density measured through red / green / blue: Status M for negatives, Status A or END for print / reversal films).
      xunit 'stops': the chart's own camera-stop axis (0 = normal exposure of an 18 % grey); 'logH' with logHref: the
      datasheet's reference exposure; 'logH_raw': kept as log10 lux-seconds (print films, timed later).
sens: spectral sensitivity (log sensitivity) of each layer, keyed by the channel its dye is read in (B: yellow-forming).
dyes: spectral dye density, keys Y / M / C (single dyes), N (mid-scale or visual neutral), Dmin.
Bands are page rectangles (x0, y0, x1, y1) holding the axis tick labels; plot is the chart's frame.
"""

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
                        "its 0 (normal exposure) sits at the scale's centre, log H -1.5"),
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
                   xcal=((58.6, 250), (392.5, 750)), ycal=((39.5, 1.0), (292.0, -3.0)), ymin=41, ymax=290, tol=5, reject=0.12,
                   mask_rows=(39.5, 103, 166, 229.5, 292), mask_cols=(92, 125.5, 158.5, 192, 225.5, 259, 292.5, 325.5, 359),
                   guides={"B": [(360, .03), (370, -.02), (380, -.1), (390, -.25), (400, -.36), (410, -.3), (420, -.15), (430, .08), (440, .17), (450, .33), (460, .57), (468, .63), (475, .5), (480, .1), (485, -.3), (490, -.7), (495, -1.05), (500, -1.5), (505, -2.2), (510, -2.95)],
                           "G": [(451, -1.75), (460, -1.62), (470, -1.5), (480, -1.4), (490, -1.27), (500, -1.05), (510, -.95), (520, -.93), (530, -.85), (540, -.6), (545, -.35), (550, -.17), (555, -.4), (560, -.75), (570, -1.1), (575, -1.35), (580, -1.6), (584, -2.0), (588, -2.95)],
                           "R": [(590, -2.45), (600, -2.35), (610, -2.2), (620, -2.0), (630, -1.85), (640, -1.78), (650, -1.75), (660, -1.65), (670, -1.45), (680, -1.25), (690, -1.1), (695, -1.08), (700, -1.12), (710, -1.35), (720, -1.75), (725, -2.4), (729, -2.95)]},
                   manual={"G": [(550, -0.16)]},
                   note="raster chart (no vector data in the current datasheet): snap-to-line digitizing; x from the grid lines; "
                        "the short UV branches of the magenta / cyan layers below 400 nm are left out"),
         dyes=dict(raster=True, file="KODAK-VISION-Color-Print-Film-2383-3383-data-sheet.pdf", xref=24,
                   xcal=((63.5, 250), (370.5, 750)), ycal=((339.0, 0.0), (36.0, 1.4)), ymin=37, ymax=341, tol=6, reject=0.04,
                   guides={"Y": [(350, .25), (362, .21), (375, .175), (385, .2), (395, .28), (410, .45), (420, .58), (430, .72), (445, .805), (460, .75), (470, .65), (480, .52), (490, .37), (500, .25), (510, .16), (520, .11), (540, .05), (560, .03), (600, .01), (650, 0), (750, 0)],
                           "M": [(350, .24), (370, .26), (395, .28), (410, .24), (425, .15), (440, .09), (450, .07), (460, .1), (470, .17), (480, .26), (490, .37), (500, .48), (510, .6), (520, .72), (530, .82), (540, .87), (550, .84), (560, .72), (570, .6), (580, .48), (590, .38), (600, .27), (610, .18), (630, .08), (660, .02), (700, 0), (750, 0)],
                           "C": [(350, .06), (380, .025), (410, .05), (430, .075), (450, .05), (480, .02), (500, .015), (520, .03), (540, .07), (560, .15), (575, .25), (590, .38), (600, .5), (610, .62), (620, .75), (630, .87), (640, .97), (650, 1.05), (660, 1.085), (670, 1.07), (680, 1.0), (700, .8), (720, .55), (750, .31)],
                           "N": [(350, 1.15), (384, .74), (430, 1.09), (490, .86), (545, 1.12), (593, .88), (661, 1.2), (700, .95), (750, .38)]},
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
         char=dict(page=7, frame=(81.4, 66.5, 265.8, 251.0), xr=(-4.0, 1.0), yr=(4.0, 0.0), xunit="logH", iso=400, mono=True,
                   map={22: "N"}, density="diffuse visual", illuminant="daylight",
                   note="400TX 35 mm, D-76 large tank 8 min (recommended 7 3/4 min at 20 C); x labels printed without minus "
                        "signs; grey at Log H = log10(14.5 / 400) as on Kodak's colour sheets"),
         sens=dict(page=6, frame=(86.9, 291.7, 287.4, 443.0), xr=(250, 750), yr=(4.0, 0.0), mono=True, map={73: "N"},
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
                     seed_x=400, seeds=[84.5, 102.0, 130.5, 152.5], pick=2, xlim=(0.0, 4.2), maxrun=30,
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
                     thr=100, seed_x=380, seeds=[243.5, 256.0], pick=1, xlim=(0.0, 4.0),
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
]

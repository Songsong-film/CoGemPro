# Physical Film Engine 1.4.0: manufacturer datasheet profiles

From 1.4.0 the Physical density engine uses the manufacturers' published curves for every stock whose datasheet could be
obtained and read, and the measured Kodak VISION Color Print Film 2383 for the print. Stocks without one keep the 1.3 preset
translation. The structure is unchanged: three RGB densities per pixel from start to finish, the same equations on the CPU
and the GPU (OpenCL / CUDA / Metal from one kernel source), parity-tested. Nothing from spektrafilm (code, profile data,
LUTs) is used; the digitizer, the fits and the runtime model are this project's own.

## Pipeline (datasheet stock)

1. **Colour mixing (spectral sensitivity).** Rec.709 scene-linear -> per-layer exposure through `expMat` (3x3, rows sum to 1,
   so neutrals stay neutral). Fitted per stock: the 24 ColorChecker reflectances (BabelColor average) under the stock's
   balance illuminant (3200 K blackbody for T stocks, CIE D55 for daylight stocks), the scene colour as a camera
   white-balanced to that light records it (Bradford to D65), the layer exposure = integral of illuminant x reflectance x
   the datasheet's spectral sensitivity; least squares in log2 exposure (grey patches weighted 3x). Mean fit error 0.03 - 0.09
   stop.
2. **Interimage.** Layer log exposures are spread from their mean, `st' = st + k (st - mean)`: neutrals are unchanged. The
   layers' spectral overlap costs about 30 % of the chroma (ColorChecker, in negative density); films offset it with
   inhibitor couplers acting between layers, which datasheets do not chart (their curves are neutral exposures). `k` is the
   model's estimate per stock: the value that restores the chroma a negative without the overlap would have (0.40 - 0.50).
   The DIR Couplers control adds to it (with diffusion).
3. **Characteristic curves.** `curve[3][89]`: Status M density (diffuse visual for black-and-white, Status A for reversal)
   per channel at log2 exposure relative to the 18 % grey, -10 .. +12 stops in 1/4 stop steps, linear in between. Beyond
   the charted range: flat toe; the shoulder continues with its end slope fading over one stop. Exposure Offset, Negative
   Contrast (about the grey) and Push/Pull (speed, gamma, fog) act on the table's input / output as before.
   After 1.5.0 the stocks whose sheet charts several development times (Tri-X, T-Max 100 / 400, P3200, Neopan 400, Fomapan 400,
   Portra 800; `sources.py` PUSH, `data/push.json`) take their Push/Pull from those curves instead: `kMeasuredPush` holds the
   density at -2, -1, 0, +1, +2 stops, interpolated in ln(development time) between the charted curves by gen.py and between
   the whole stops by the engine (`physicalPushCurves`). Every other stock keeps the generic speed / gamma / fog.
4. **DIR, dyes, bleach.** As in 1.4.0's development effects. For datasheet stocks the layer -> dye matrix is the identity and
   the saturation 1: the curves are the integral densities as charted.
5. **Print correction (dye absorption).** `printMat` (3x3): negative density -> printing density of the 2383 layers. The
   diagonal is 1 (Status M is taken as the printing-density scale on the neutral). The off-diagonal terms are the negative
   dyes' unwanted absorptions that the coloured-coupler mask does not cancel - the yellow dye in the green and red printing
   bands, the magenta dye in the red band - each as the band average of the dye's spectral density relative to the band's
   own dye (band = 3200 K printer lamp x 2383 layer sensitivity). The mask is assumed to cancel the magenta dye's blue and
   the cyan dye's blue / green absorptions. Typical values: yellow -> green 0.20, magenta -> red 0.06.
   After 1.5.0, on every print film the red and blue rows are then scaled so that each colour negative's
   grey scale prints neutral (Status M is not the print's printing density; taken as equal, the neutral scale crossed over:
   red shadows, cyan-green highlights). Least squares of log2(R/G), log2(B/G) in display light of the timed print of a
   neutral ramp from -7 to +4 stops (gen.py fit_print_neutral); green, which carries the tone scale, stays as charted. Vision3
   500T: red x1.12, blue x1.02. An estimate: printing-density curves are not published. The Look-based engine's reference
   negative gets the same fit (`MeasuredPrint::refScale`).
6. **Print.** Printer exposure per 2383 layer = reference - printing density + timing + lights; Kodak 2383 END curves
   (equivalent neutral density, `kPrint2383.curve[3][73]`, log2 lux-seconds). Timing: like a lab, the grey of each negative
   at normal exposure / development prints neutral at display code 0.462 (presets: timed on the reference negative as in
   1.3, so their casts stay). Preflash and print bleach bypass are re-timed as before.
7. **Display (print dyes).** `rgb = M . 10^-(Q . (END - END_min))`, clear base = white. `Q`, `M` (3x3 each) are fitted
   (CIELAB least squares) to the exact projection of the 2383 dye spectra (normalized to a visual neutral of 1.0) under D65
   through the CIE 1931 observer, over END 0 - 3: mean CIEDE2000 0.83, 95th percentile 1.63. After 1.5.0 the digitized dyes
   are first scaled so that equal END 1.0 projects as a neutral of visual density 1.0 (gen.py end_normalize: as charted they
   viewed as 0.867, the sheet's own neutral curve as 0.995), which had made every print density about 13 % too low.
   Status A charts (Fujifilm 3513DI, Kodak Endura, the reversal stocks' own dye models) used to take the peak-normalized dyes
   as the charted densities, which left their blacks strongly coloured (500T on 3513DI: R 6.8x G; Velvia 50 projected:
   R 9.8x G). They are now scaled the same way at density 1.0, then the red and blue dye amounts per unit of charted density
   are scaled so that every layer at its charted D-max gives a neutral black (gen.py status_a_dmax; Endura only since the
   next step), and the printMat neutral fit above applies to every print film.
   Later (after 1.5.0) the 3513DI and reversal curves are turned from Status A (integral) densities into dye amounts first,
   with the ISO 5-3 Status A responses and the dyes' own spectra (gen.py dye_amounts), then scaled so that the neutral aim and
   the D-max are neutral (neutral_scale). 3513DI's layers are lined up at Fujifilm's neutral aim (Status A R 1.10, G 1.05,
   B 1.05) and its printMat is fitted by least squares of CIELAB a*, b* (visible tones weigh as seen) instead of log ratios. A per-dye linearization alone
   is far off (the dyes' density varies across each band). Black-and-white stocks are shown neutral (the print's green record
   for all channels), as on a black-and-white print.
8. **Reversal** (Velvia 100): not printed; shown through its own dye model (`viewMat`, `viewRgb`, same fit on its peak-
   normalized dyes; after 1.5.0 its curves are dye amounts scaled so that grey, clear base and D-max are neutral), balanced on its grey. Printer Exposure / lights add display
   density (+1 stop = 0.30), Print Contrast pivots on the grey.
9. **Neutral positive scan** and the Negative / Print modes invert around the stock's own grey density and slope (per
   channel; negative for a reversal stock), so the grey returns to 18 % and Negative -> Print equals Full.

## Digitizing (tools/filmdata)

`extract.py` reads each chart's vector paths with PyMuPDF and maps them to data units with a linear calibration from the
chart's tick labels, its frame edges or its grid lines (`sources.py` records which, per chart, and why). Curves drawn in
pieces are joined end to end; subpaths drawn twice are de-duplicated; three negative curves are named by density (B over G
over R), sensitivities by wavelength, dyes by peak. Where a datasheet has raster charts only, `rastrace.py` follows the line
in the image: parallel characteristic curves column by column, crossing curves by snapping to the dark pixels nearest a
path read off the chart (the path only decides which line at crossings; the values are the pixels'). `gen.py` builds the
tables, matrices and estimates into `src/FilmProfiles.h`. The PDFs are not redistributed; `sources.py` has their URLs.

Grey (0 stops): the chart's camera-stop 0 / normal exposure where given (Vision3 sheets: the centre of the log-H scale),
Kodak's Log H Ref where given; otherwise log10(14.5 / ISO), the relation Kodak's own Log H Ref values follow (Portra 160 /
400 / 800, Ektar, Gold, Ultramax all match it), and log10(10 / ISO), the ISO 2240 speed exposure, for reversal.

## Stocks with datasheet profiles

| Stock | Datasheet | Notes |
|---|---|---|
| Kodak Vision3 50D | 5203 (H-1-5203t) | raster charts (followed in the image); dyes from 5219 (same Vision3 dye set) |
| Kodak Vision3 250D | 5207 (H-1-5207t) | raster charts; dyes from 5219 |
| Kodak Vision3 200T | 5213 (H-1-5213t) | |
| Kodak Vision3 500T | 5219 (H-1-5219t) | x from the frame (5.0 log H, 21 steps); the camera-stop scale is not to scale |
| Cinestill 50D / 400D / 800T | 5203 / 5207 / 5219 | at the box speed: 0 / -0.68 / -0.68 stop; halation multipliers kept |
| Kodak Portra 160 / 400 / 800 | E-4051 / E-4050 / E-4040 | neutral dye spectra only: single-dye shapes from 5219 |
| Kodak Ektar 100, Gold 200, Ultramax 400 | E-4046, E-7022, E-7023 | as Portra |
| Kodak Tri-X 400 | F-4017 | 400TX 35 mm, D-76 large tank 8 min |
| Kodak T-Max 100 | F-4016 | D-76 small tank, middle of the three charted times |
| Kodak T-Max 400 | F-4043 | D-76 small tank 8 min |
| Fuji Superia 400 | Superia X-TRA 400 | relative sensitivity (shape only); Kodak dye shapes for the print correction |
| Fuji Velvia 100 | Velvia 100 (RVP100) | reversal; axis text outlined in the PDF: calibrated from the grid |
| (print) Kodak 2383 | H-61B (LAD, END curves); data sheet (spectral, raster) | END curves vector; spectral sensitivity and dye density read from the raster charts |

## Kept at their preset values

Style presets, Fuji Reala Ace / Classic Neg (camera film simulations), Lomography, Agfa, Rollei (no allowed source), and:

- **Kentmere Pan 400** (its sheet has no characteristic curve or spectrogram) and **Harman Phoenix 200** (no sheet).
  (After 1.4.1, ILFORD HP5 Plus, FP4 Plus, Pan F Plus, Delta 100 / 400 / 3200, Ortho Plus and HARMAN XP2 Super were added
  from PDFs the user supplied - ilfordphoto.com answers scripted downloads with a browser challenge: see `sources.ilford`
  for how their relative-exposure raster charts and tungsten wedge spectrograms are read.)
- **Kodak ColorPlus 200, Pro Image 100, Gold 100, Plus-X 125, Kodachrome 64**: no sheet at the allowed addresses.

Added after 1.4.1 (how each chart is read is in `tools/filmdata/sources.py`): Velvia 50, Provia 100F, Pro 400H, Acros 100,
Eterna 500T / Vivid / 250D, Ektachrome E100, Double-X; after 1.5.0: Astia 100F, Pro 160NS, C200, Reala 100, Neopan 400,
T-Max P3200 and Fomapan 400 (its curves are filled outlines, traced on the rendered page; the axis of its spectrogram has no
scale, so its sensitivity is an estimate).

After 1.5.0 every stored curve was drawn back over its chart (`tools/filmdata/overlay.py`) and the grey placements were
compared with the ISO speed definitions. Corrected: the 2383's cyan and magenta dye curves and density axis (yellow +
magenta + cyan now differ from the charted neutral by a nearly constant base density), Delta 3200's toe (its grey sat 0.66
stop too dense), Provia 100F's highlights (three layers drawn as one line had been kept 0.04 apart).

## Accuracy boundary

Datasheet curves are typical coatings under the stated exposure and process, read to within about 1 % of the chart's span
(vector) or a pixel (raster). The colour-mixing matrices are least-squares fits (0.03 - 0.09 stop mean error), the print
correction is a linear model of the unmasked absorptions, the display model a 2 x 3x3 fit of the dye projection, and the
interimage strength an estimate (not published by the manufacturers). Halation, grain and their per-stock multipliers are
still the presets'. Measured scans of real negatives and prints would be needed to verify the end-to-end result.

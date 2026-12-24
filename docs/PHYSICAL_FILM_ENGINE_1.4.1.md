# Physical Film Engine 1.4.1 – numerical and sensitometric refinements

This update refines the 1.4.0 density-domain pipeline without changing the digitized manufacturer samples or the stock-to-datasheet mapping.

## Changes

1. **Monotone cubic curve interpolation.** Negative, reversal and Kodak 2383 print tables now use a local PCHIP-style harmonic derivative instead of piecewise-linear interpolation. Every digitized sample remains exact; interpolation remains monotone for both negative and reversal curves and does not overshoot between samples. CPU and GPU use the same equations.
2. **D-min is now a hard physical floor.** DIR-coupler inhibition and the layer-to-dye finish can no longer drive a channel below its base + fog density. This corrects small but measurable sub-D-min values in several translated presets and prevents strong DIR settings from creating physically impossible negative densities. The OpenCL/CUDA/Metal-translated kernel uses the same floor.
3. **Regression tests.** Added ascending/descending curve interpolation tests, dense sub-sample monotonicity checks, and a deep-underexposure / maximum-DIR D-min test across all 67 stocks.

## What this does not claim

- It does not add new manufacturer measurements. The 18 measured stock profiles and Kodak 2383 print data remain the same as 1.4.0.
- The spectral exposure matrices are still ColorChecker least-squares fits to published spectral-sensitivity charts, not full camera spectral-response models. Their stated fit residuals are not a guarantee for arbitrary spectra or camera sensors.
- Several stock dye curves are borrowed from related emulsions or represented by identity matrices where the datasheet does not publish separable dye spectra. The source table and 1.4.0 methodology document identify these cases.
- Interimage strength, DIR behaviour, push/pull response, grain, halation and scanner/display transforms remain partly estimated or artistic. Grain is still a procedural exposure-noise approximation rather than a calibrated silver-halide / dye-cloud stochastic model. Halation remains a spatial glow approximation rather than a measured base-reflection point-spread function.
- The 2383 print-to-display fit is a compact 3x3 approximation of spectral dye projection, not a complete scanner or viewing-condition model.

For a genuinely calibrated stock, the next required inputs are controlled exposure wedges and colour-patch negatives/prints, process conditions (developer, time, temperature, replenishment), scanner illumination/spectral response and raw scan settings. Grain calibration additionally requires granularity or scanned high-resolution uniform patches at multiple densities. A camera spectral sensitivity profile is needed if the model is to start from camera-native RGB rather than a defined Rec.709 scene-linear signal.

## Validation

`tests/test_engine.cpp`, `tests/run_dialect_tests.sh`, and `tests/run_cuda_mock_tests.sh` are the required regression suite. Dialect translation and mocks do not replace execution on physical CUDA, OpenCL and Metal devices or an OpenFX host build.


## 1.4.1 continued – grain and halation model refinement

This work intentionally keeps the project version at **1.4.1** as requested. It changes the implementation and tests, not the version identifiers.

### Grain (review: reverted)

The occupancy factor `2 sqrt(u(1-u))`, `u = 1 - 10^-D` that was tried here was removed again after review:

- `u(1-u)` is the variance of the **transmittance** of a layer of opaque grains. The engine adds grain as exposure noise in stops,
  which reaches the picture through the characteristic curve and the print; in the density domain the RMS granularity of real
  negatives rises with density (Selwyn), it does not fall towards dense areas.
- On the physical engine the print curve already shapes the visible grain (strong at mid grey, weak in deep shadows and highlights),
  so the factor counted that shape twice. Measured on Portra 400 (Full mode) the grain sd fell 24 % at mid grey and 50-65 % at +2 and
  +4 stops; in Halation & Grain Only, where there is no curve, the highlights lost half their grain.
- Grain is back to the 1.4.0 equations (exposure-preserving LUT, coarse / fine fields, tone controls, Bleach Bypass grain).

### Halation (review: Film Look Creator shape kept, source weighting kept)

The positive four-scale PSF with headroom gating was not kept:

- it added light **inside** any area above the threshold that was not near clipping: a flat field at display 0.70 became
  0.88 / 0.78 / 0.70 and 0.80 clipped in red, so skies, skin and lit walls took an orange cast without any edge in the picture;
- the glow stopped after 5-6 px (at 1288 px width) and lost the blue dip of the yellow-orange to red-brown band, so it no longer
  matched the Film Look Creator measurements of `HALATION_CALIBRATION.md`, which the defaults are fitted to.

Kept from it: the **source weighting**. The light that reaches the base and returns is mostly red (the blue and green records and the
yellow filter sit above the red record), so the halation source is `0.72 R + 0.23 G + 0.05 B` instead of luma. The weights sum to 1:
a neutral light gives the same source as before, so the calibrated white-edge profile is unchanged, while a red light halates far
more than a blue one of the same luma (beside a bar: red 0.071, blue 0.0008, white 0.005). The aura shares this source, taken
before the halation is added (the tried version took it after, so the aura grew from the halation). The bloom keeps the luma source.

### Validation

- CPU engine regression suite: pass, including the review tests (flat areas get no halation at any level, red vs blue source).
- GPU emulation parity suite: pass (the halation source is its own kernel, `k_halbase_src`; the bloom keeps `k_hal_src`).
- CUDA and Metal source translation tests: pass.
- CUDA mock backend tests: pass.
- Real CUDA / OpenCL / Metal device execution, Resolve OpenFX host integration and hardware render performance remain unverified in this environment.

## After 1.4.1 – film sharpness (MTF) from the datasheets

**Film Sharpness (MTF)** (Physical Film Engine, Off / Datasheet, default Datasheet) gives each emulsion layer the MTF charted on
its stock's datasheet. Two mechanisms, in the order they happen on film:

1. **Light scatter** in the layer blurs its exposure (before development): `S(f) = exp(-2 pi^2 g^2 f^2) / (1 + (2 pi a f)^2)`,
   an exponential line spread of length `a` (the usual turbid-layer form) cascaded with a gaussian `g`. The engine blurs the
   exponential part as two gaussians, `w G(c1 a) + (1 - w) G(c2 a)` (fitted once in gen.py; max error 0.011 in response).
2. **Adjacency effect** of development sharpens the layer's density (after development): `d + k (d - blur_s(d))`, response
   `1 + k (1 - exp(-2 pi^2 s^2 f^2))`: the part of a datasheet MTF above 100 % at low frequencies.

Between them the measured stocks' interimage (next section) inhibits each layer by the others' excess density, which mixes
the layers' scatter; the per-layer charts are therefore fitted jointly through it (gen.py mtf_layers / fit_mtf), so the engine's
own response reproduces each charted curve. Bounds: `k <= 1`, `10 <= s <= 150 um`. The film's size in pixels follows the
Grain Gauge (frame width 5.79 / 12.52 / 24.89 / 36 / 52.48 mm = the image width). Blurs are 3-pass boxes with a fractional
radius of exactly the gaussian's variance, the same on the CPU and the GPU.

**Data** (`tools/filmdata/mtf.py` -> `data/mtf.json`, log-log charts calibrated on their frame and refitted to their own grid
lines): per layer R / G / B – Kodak Vision3 50D, 250D, 200T, 500T, Portra 160 / 400 / 800, Ektar 100, Ektachrome E100; one
curve (all layers alike) – T-Max 100, T-Max 400, Tri-X, Double-X, Fujichrome Velvia 50, Provia 100F, Fujicolor Pro 400H;
after 1.5.0 also T-Max P3200, Astia 100F, Pro 160NS, C200 and, from the Fujifilm Professional Data Guide, Velvia 100, Reala 100
and Superia X-TRA 400 (the guide's grid is drawn by hand: each line is taken at its printed value).
Raster-only charts (Vision3 250D / 50D, Double-X, Provia 100F) are traced from the image; on the 50D chart the three curves
cross twice, so its curves are snapped to guides read through the crossings (the line that keeps its slope) – the least
certain reading. Stocks without a chart borrow one (stocks.py mtf_from; estimates by kind and speed), and the stocks without
a datasheet use Vision3 500T (colour) or Tri-X (black-and-white).

**Validation**: the fits are within a few percent of the charts (log response rms 0.005–0.025, gen.py report).
`tests/test_engine.cpp` renders low-contrast gratings through the whole engine (Negative mode) and finds the responses within
0.035 of the fitted model at 5–40 c/mm for all three layers of Vision3 500T, uniform areas unchanged, the adjacency borders at
an edge, and less softening on a larger gauge; `tests/test_gpu.cpp`, the dialect and CUDA mock tests cover the new kernels
(`k_phys_expose`, `k_phys_develop`, `k_phys_adj`). The test model includes the interimage of the next section.

Not claimed: the charts are for the manufacturer's standard process and exposure level; the adjacency effect depends on
development (agitation, developer) and density level, which the model keeps fixed; the camera image's own sharpness comes
before the film's and is not removed.

## After 1.4.1 – density-dependent interimage (DIR couplers between layers)

Before, the measured stocks' interimage was one number per stock that spread the layers' log exposures from their mean,
`st' = st + k (st - mean st)`, the same at every exposure level and per pixel. Real interimage comes from DIR couplers: where a
layer develops it releases an inhibitor that holds back development in the other layers, in proportion to how much it
developed, after diffusing some distance through the coating.

**Model** (`PhysicalFilm.h` physicalNegLog / physicalNegField / physicalNegCurves; `film_kernels.cl` k_phys_develop, or
k_phys_log + k_phys_curves with the field blurred on the host):

- the field `F_j = U_j(x_j) - U_j(mean x)`: how much more layer `j` develops than on a neutral of the same mean log exposure
  (`U_j` its charted curve). Zero on neutrals, so the grey scale is exactly the datasheet's; small where the layer is in its
  toe or shoulder.
- the inhibitor diffuses: `Fb = blur_sigma(F)`, `sigma` = DIR Diffusion in micrometres on the film (default 25 um), sized by
  the Grain Gauge like the MTF.
- each layer is held back by the other two: `x_c' = x_c - ii sum_{j != c} Fb_j`, then its curve. `ii` in stops of exposure per
  unit of excess density; negative for reversal stocks (their first developer's silver, which rises with exposure, releases
  it).

To first order around the grey this is the old spread with `k = ii g` (g: the curve slope), so the effect now follows the curve
slope: strongest in the mid-tones, weak in the toe and shoulder, and with diffusion it is a low-pass on colour: large areas get
the full correction, fine colour detail less, and a little of it crosses a colour edge.

**Strength** (`tools/filmdata/gen.py` fit_interimage): as before, chosen so the negative keeps, on average over the
ColorChecker's 18 colour patches, the density chroma it would have without the layers' spectral overlap. Datasheets do not
publish interimage, so this is an estimate, and the layer-to-layer split is uniform (no published matrix). Colour negatives
come out at 2.1–3.1, reversal 1.0–1.1 (steeper curves). DIR Couplers adds up to the stock's own value again (1 = twice;
stocks without a datasheet: the median of the datasheet stocks, 2.58, on top of their preset crosstalk). The previous DIR
control's within-layer term (local contrast at neutral edges) is gone: the datasheet adjacency effect of the film MTF covers
it. The MTF fits go through the new interimage, including its diffusion (`mtf_layers`).

**Validation** (`tests/test_engine.cpp` "interimage"): neutral ramps of every datasheet stock unchanged within 2e-6; Vision3
500T colour gain over no interimage 1.08 at -6 stops, 1.45 at the grey, 1.43 at +4; on 8mm 4 px colour stripes keep 0.69 of
their undiffused colour while large areas are unchanged; a red | grey edge shows the inhibitor 8 px into the grey side;
D-min floor at maximum DIR and extreme colours. `tests/test_gpu.cpp` adds diffusion with MTF off, per pixel with MTF, a preset
stock with DIR Couplers and a reversal stock.

Not claimed: the strength and the uniform matrix are estimates; development conditions (developer, agitation) change real
interimage; the field is first order (the inhibited development does not feed back into the field).


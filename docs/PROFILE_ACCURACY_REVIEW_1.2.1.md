# Film Profile Accuracy Review — CoGemPro 1.2.1

## Scope and conclusion

This review is based on the uploaded `CoGemPro-main-1.2.1.zip`. It does **not** describe 1.2.2 or later sources.

**Conclusion:** the 67 named stocks should currently be described as *film-inspired look presets*, not faithful reproductions of the corresponding physical emulsions. The project README already disclosed that values were approximations; this review makes the limitation more precise.

A numerical similarity percentage cannot be responsibly assigned from this source tree. There are no paired reference scans, controlled exposure series, scanner characterization files, or per-stock measured target values in the archive.

## What the implementation actually models

The `Stock` structure in `src/FilmEngine.h` contains:

- per-channel `cast` and `slope` values;
- scalar saturation, fog, crosstalk and bleach controls;
- a 3×3 linear-light channel mixing matrix;
- a monochrome flag and three monochrome mix weights;
- scalar grain and halation multipliers;
- an optional saturation-compression amount.

In the negative stage, channel values are transformed using a log-exposure slope and a luminance-dependent channel cast, then fog/crosstalk/matrix/saturation operations are applied.

The print stage uses a shared logistic-like `printY()` curve controlled by global print parameters. It is not a separate measured toe/straight-line/shoulder curve for each stock.

The grain model is procedural and includes tone-dependent shaping and mean-light compensation. It is not a fit to each stock's published diffuse RMS granularity curve or a measured spatial power spectrum. Halation is a global effect calibrated to a small number of Resolve Film Look Creator comparison frames, not a measured optical transfer function for each emulsion.

## Qualitative similarity assessment

| Dimension | Current implementation | Assessment |
|---|---|---|
| General color direction | Per-stock cast, saturation and matrix | Useful stylistic approximation |
| Per-channel sensitometry | Log-domain slope; shared print curve | Low physical fidelity |
| Toe / straight-line / shoulder | Mostly common print response | Low stock-specific fidelity |
| Spectral sensitivity | No wavelength-domain model | Not reproduced |
| Dye spectral density / scanner response | No dye spectra or scanner model | Not reproduced |
| Grain amount and scale | Procedural, format/ISO/tone dependent | Plausible effect, not stock-measured |
| Grain spectrum / granularity-vs-density | Not fitted per stock | Unverified |
| Halation | Global stylized edge glow with gauge/stock multiplier | Appearance effect, not stock-specific optics |
| B&W spectral rendering | Three-channel weights | Approximate filter response, not full spectral response |

The profile names can guide an artist toward a familiar palette, but they do not currently guarantee the exposure latitude, color crossover, dye behavior, granularity, or scan response of the named film.

## External technical references checked

1. Kodak, *KODAK VISION3 50D Color Negative Film 5203/7203 Technical Information*, H-1-5203, revised March 2026. It publishes sensitometric curves for B/G/R, spectral sensitivity, spectral dye-density, MTF and diffuse RMS granularity, and specifies daylight exposure and ECN-2 processing. The curves are condition-dependent and Kodak notes they represent production coatings, not every individual roll.
2. Kodak, *KODAK VISION3 500T Color Negative Film 5219/7219 Technical Information*, H-1-5219. It likewise publishes stock-specific sensitometric, spectral, dye-density and granularity information.
3. Fujifilm, *FUJICHROME Velvia 50 Professional [RVP50] Product Information Bulletin*. It publishes characteristic curves and spectral sensitivity under E-6 processing conditions.

These manufacturer documents demonstrate that a defensible physical profile needs substantially more than a single cast/slope/matrix tuple. They are reference material, not proof that the current implementation matches those products.

## Changes made in this audit

- Clarified the `Stock` structure comment so future edits do not mistake the values for measured stock data.
- Corrected the README description: monochrome weights are not full spectral-sensitivity modelling.
- Added this review document to record the evidence, limitations and calibration requirements.
- **No stock coefficients or rendering math were changed.** Altering those values without controlled reference scans or digitized, calibrated sensitometric targets would be guesswork and could make the look less accurate.

## Required calibration workflow for true stock matching

For each target stock:

1. Fix the process and condition: stock/format, exposure index, illuminant, exposure time, processing chemistry and lab aim.
2. Obtain manufacturer sensitometric, spectral-sensitivity, dye-density and granularity data where available.
3. Capture a controlled step wedge plus a ColorChecker / spectral chart on the physical stock, with bracketed exposures and a neutral reference.
4. Process and scan consistently. Characterize scanner illumination, channel crosstalk, inversion, flare, sharpening, denoising and output encoding.
5. Fit per-channel density-vs-log-exposure curves with monotonic interpolation; fit the scanner/print transform separately from the negative response.
6. Fit color using measured patch data or spectral data. Do not infer spectral sensitivity from a 3×3 RGB matrix.
7. Fit grain amount and spatial spectrum versus density using scans at multiple densities and resolutions.
8. Validate on held-out scenes and exposures. Report ΔE00 for color patches, density/exposure residuals, tone-curve error, grain PSD error and halation edge-spread error.

Until this process is completed, keep the profiles identified as approximations and avoid numeric claims of similarity.

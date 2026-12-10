# Physical Film Engine 1.3.1

## Signal path

1. Input is decoded and transformed to the plugin working RGB space. Camera exposure and white-balance controls act before the negative stage.
2. The selected legacy stock preset is translated into negative-layer parameters: per-channel slope and cast, fog/base density, inter-layer coupling, dye mixing matrix, saturation and monochrome weights.
3. Scene-linear RGB is converted to log2 exposure relative to 18% grey. A monotonic characteristic response produces per-channel negative density with toe / straight-line / shoulder behavior.
4. Dye mixing and saturation/monochrome behavior are applied in density space. Negative density is converted to transmission with `T = 10^(-D)`.
5. Halation, bloom, grain and dust act on the scene exposure before the negative is exposed (1.3.2: before, grain and dust were applied to the negative transmission, which inverted dust polarity and the grain tone weights).
6. Printer exposure is calculated from negative density and printer lights (same direction as the Look-based engine, Invert Lights included). The 2383-style print profile applies a second characteristic density curve (dMax about 4.1, timed so the reference grey prints neutral); the projected light is normalised to the clear print base. Neutral Positive Scan inverts the negative around the reference negative (grey back to 18%).
7. The display code values (2.4 gamma) are converted to the selected display space.

Modes: Negative outputs the positive scan (DaVinci Intermediate); Print reads it back to negative density, so Negative -> Print equals Full.

## Profile mapping

All 67 existing `Stock` presets now use this shared physical pipeline when `Film Engine = Physical density`. The old `Look-based` path remains available and remains the default. The Negative > Stock control selects the source look; no separate three-stock-only negative selector is used.

The stock values are translated to physical-model parameters at render time. This preserves each preset's intended palette and character while replacing the old negative/print transfer path with a density-domain model. It is a hybrid physical/artistically-derived model, not a measured model of 67 real emulsions.

## GPU implementation

- OpenCL: `src/gpu/film_kernels.cl` includes `k_physical_neg` and the physical print branch in `k_output`.
- CUDA: generated from the same OpenCL C kernel source through the existing CUDA translation / PTX / NVRTC paths.
- Metal: generated from the same kernel source through the existing Metal translation path.
- CPU remains the reference implementation. GPU is enabled for physical mode and uses the same stock parameter block and equations.
- GPU failure continues to fall back to CPU using the existing renderer fallback mechanism.

The included parity tests use the project's CPU-emulated GPU device and dialect translation tests. They do not constitute hardware validation on an RTX 5080, arbitrary OpenCL GPU, Apple Silicon, or Resolve's real zero-copy host buffers.

## Accuracy boundary

The 67 profile mappings are derived from the plugin's previous stylized stock parameters. The curves are analytic engineering approximations; they are not digitized manufacturer sensitometric curves, spectral sensitivity functions, dye-density spectra, scanner transforms, or measured granularity data. Manufacturer names in presets therefore identify the intended look, not a claim of exact physical reproduction.

For calibrated profiles, collect per-stock RGB sensitometric curves (log exposure vs net density), processing conditions, scanner characterization and reference scans. Fit negative curves and channel coupling, then print curves and printer-light mapping. Grain requires granularity-vs-density and spatial-frequency measurements.

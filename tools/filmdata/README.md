# tools/filmdata - manufacturer datasheet curves for the Physical Film Engine

Generates `src/FilmProfiles.h` (do not edit it by hand). See `docs/PHYSICAL_FILM_ENGINE_1.4.0.md` for the method.

```
pip install pymupdf colour-science scipy pillow
python3 -I tools/filmdata/extract.py <folder with the datasheet PDFs> [source id ...]   # -> tools/filmdata/data/<id>.json
python3 -I tools/filmdata/mtf.py <folder with the datasheet PDFs> [--png <folder>]   # -> tools/filmdata/data/mtf.json (MTF charts)
python3 -I tools/filmdata/gran.py <folder with the datasheet PDFs> [--png <folder>]   # -> tools/filmdata/data/granularity.json (rms granularity charts)
python3 -I tools/filmdata/overlay.py <folder with the datasheet PDFs> <output folder> [source id ...]   # stored curves over the charts
python3 -I tools/filmdata/gen.py                                                     # -> src/FilmProfiles.h + report
```

| File | |
|---|---|
| `sources.py` | each datasheet: URL, local file name, and how each chart is read (page, frame, axis calibration, which paths are which curve) |
| `stocks.py` | which engine stock (kStocks name) takes which datasheet, balance illuminant, speed offset, borrowed dye shapes |
| `extract.py`, `vecdig.py` | vector digitizer (PyMuPDF paths -> data units) |
| `rastrace.py` | line follower for raster-only charts |
| `gran.py` | diffuse rms granularity charts of the Vision3 sheets (sigma D through 48 um, per layer, against density) |
| `mtf.py` | MTF charts (log-log): which page / image, axis limits, curve names; vector or raster tracing -> `data/mtf.json` (`--png` writes overlays to check the reading) |
| `overlay.py` | draws the stored curves and the calibrated axis values back over the datasheet charts: look at every new or changed source |
| `gen.py` | tables, colour-mixing / print-correction / display fits, interimage estimate -> `src/FilmProfiles.h` |
| `data/push.json` | the development-time curves of the stocks in `sources.py` PUSH (written by `extract.py`) |
| `data/*.json` | the digitized curves (data units), committed so `gen.py` runs without the PDFs |

The PDFs are not included. File names in `sources.py` are the ones used when they were downloaded; Kodak Alaris sheets
(imaging.kodakalaris.com) redirect to business.kodakmoments.com.

"""CoGem Pro - which engine stock (kStocks name) takes which digitized datasheet (data/<id>.json), and how.

illuminant: the light the stock is balanced for (its spectral sensitivities are weighted by it): BB3200 = 3200 K tungsten,
D55 = daylight. speed: exposure offset in stops (a stock rated at another speed than its base). dyes_from: single-dye spectra
borrowed from another datasheet when the stock's own sheet charts only the neutral (only the dyes' shapes are used, for the
print correction; Kodak's colour negatives share the coupler dye set charted on the Vision3 sheets). sens_from: spectral
sensitivities borrowed the same way when the stock's sheet charts none (Fujifilm's motion picture manual charts only the
characteristic curves: Eterna takes the Vision3 stock of its balance - an estimate). mtf_from: the MTF chart (data/mtf.json,
mtf.py) borrowed from another sheet when the stock's own has none (estimates, by kind and speed: Kodak consumer C-41 ->
Portra 400; ILFORD / Fujifilm black-and-white -> T-Max 100 (ISO 50-125), T-Max 400 (Delta 400 / 3200), Tri-X (HP5 Plus,
Neopan 400 and Fomapan 400, conventional-grain 400s); XP2 Super (a C-41 dye image) -> Portra 400's green layer; Eterna -> the Vision3 stock of its
balance and speed).
Stocks not listed keep their preset values (no datasheet, or none reachable / readable - see docs/PHYSICAL_FILM_ENGINE_1.4.0.md).
"""
KODAK_DYES = "kodak_5219"

STOCKS = [
    # Kodak motion picture (ECN-2)
    dict(name="Kodak Vision3 50D", data="kodak_5203", illuminant="D55", dyes_from=KODAK_DYES),
    dict(name="Kodak Vision3 250D", data="kodak_5207", illuminant="D55", dyes_from=KODAK_DYES),
    dict(name="Kodak Vision3 200T", data="kodak_5213", illuminant="BB3200"),
    dict(name="Kodak Vision3 500T", data="kodak_5219", illuminant="BB3200"),
    # Cinestill: Vision3 stocks with the rem-jet removed (C-41), at their box speed: 50D = 5203 at EI 50, 400D = 5207 at
    # EI 400 (0.68 stop under its EI 250), 800T = 5219 at EI 800 (0.68 stop under its EI 500)
    dict(name="Cinestill 50D", data="kodak_5203", illuminant="D55", dyes_from=KODAK_DYES),
    dict(name="Cinestill 400D", data="kodak_5207", illuminant="D55", dyes_from=KODAK_DYES, speed=-0.678),
    dict(name="Cinestill 800T", data="kodak_5219", illuminant="BB3200", speed=-0.678),
    # Kodak still colour negative (C-41)
    dict(name="Kodak Portra 160", data="kodak_portra160", illuminant="D55", dyes_from=KODAK_DYES),
    dict(name="Kodak Portra 400", data="kodak_portra400", illuminant="D55", dyes_from=KODAK_DYES),
    dict(name="Kodak Portra 800", data="kodak_portra800", illuminant="D55", dyes_from=KODAK_DYES),
    dict(name="Kodak Ektar 100", data="kodak_ektar100", illuminant="D55", dyes_from=KODAK_DYES),
    dict(name="Kodak Gold 200", data="kodak_gold200", illuminant="D55", dyes_from=KODAK_DYES, mtf_from="kodak_portra400"),
    dict(name="Kodak Ultramax 400", data="kodak_ultramax400", illuminant="D55", dyes_from=KODAK_DYES, mtf_from="kodak_portra400"),
    # Kodak black-and-white
    dict(name="Kodak Tri-X 400", data="kodak_trix400", illuminant="D55", mono=True),
    dict(name="Kodak T-Max 100", data="kodak_tmax100", illuminant="D55", mono=True),
    dict(name="Kodak T-Max 400", data="kodak_tmax400", illuminant="D55", mono=True),
    # ILFORD black-and-white (relative-exposure sheets: grey from the speed point, see sources.ilford)
    dict(name="Ilford HP5 Plus 400", data="ilford_hp5", illuminant="D55", mono=True, mtf_from="kodak_trix400"),
    dict(name="Ilford FP4 Plus 125", data="ilford_fp4", illuminant="D55", mono=True, mtf_from="kodak_tmax100"),
    dict(name="Ilford Pan F Plus 50", data="ilford_panf", illuminant="D55", mono=True, mtf_from="kodak_tmax100"),
    dict(name="Ilford Delta 100", data="ilford_delta100", illuminant="D55", mono=True, mtf_from="kodak_tmax100"),
    dict(name="Ilford Delta 3200", data="ilford_delta3200", illuminant="D55", mono=True, mtf_from="kodak_tmax400"),
    dict(name="Ilford Delta 400", data="ilford_delta400", illuminant="D55", mono=True, mtf_from="kodak_tmax400"),
    dict(name="Ilford XP2 Super 400", data="harman_xp2", illuminant="D55", mono=True, mtf_from="kodak_portra400"),
    dict(name="Ilford Ortho Plus 80", data="ilford_ortho", illuminant="D55", mono=True, mtf_from="kodak_tmax100"),
    # Fujifilm
    dict(name="Fuji Superia 400", data="fuji_superia400", illuminant="D55", dyes_from=KODAK_DYES),
    dict(name="Fuji Velvia 100", data="fuji_velvia100", illuminant="D55", reversal=True),
    # 1.4.2
    dict(name="Fuji Velvia 50", data="fuji_velvia50", illuminant="D55", reversal=True),
    dict(name="Fuji Provia 100F", data="fuji_provia100f", illuminant="D55", reversal=True),
    dict(name="Fuji Pro 400H", data="fuji_pro400h", illuminant="D55", dyes_from=KODAK_DYES),
    dict(name="Fuji Acros 100", data="fuji_acros2", illuminant="D55", mono=True, mtf_from="kodak_tmax100"),
    dict(name="Fuji Eterna 500T", data="fuji_eterna500", illuminant="BB3200", dyes_from=KODAK_DYES, mtf_from="kodak_5219"),   # sens: ETERNA 500 brochure
    dict(name="Fuji Eterna Vivid", data="fuji_eternavivid160", illuminant="BB3200", sens_from="kodak_5219", dyes_from=KODAK_DYES,
         mtf_from="kodak_5213"),
    dict(name="Fuji Eterna 250D", data="fuji_eterna250d", illuminant="D55", sens_from="kodak_5207", dyes_from=KODAK_DYES,
         mtf_from="kodak_5207"),
    dict(name="Kodak Ektachrome E100", data="kodak_e100", illuminant="D55", reversal=True),
    dict(name="Kodak Double-X 5222", data="kodak_5222", illuminant="D55", mono=True),
    # after 1.5.0
    dict(name="Fuji Astia 100F", data="fuji_astia100f", illuminant="D55", reversal=True),
    dict(name="Fuji Pro 160NS", data="fuji_pro160ns", illuminant="D55", dyes_from=KODAK_DYES),
    dict(name="Fuji C200", data="fuji_c200", illuminant="D55", dyes_from=KODAK_DYES),
    dict(name="Fuji Reala 100", data="fuji_reala100", illuminant="D55", dyes_from=KODAK_DYES),
    dict(name="Fuji Neopan 400", data="fuji_neopan400", illuminant="D55", mono=True, mtf_from="kodak_trix400"),
    dict(name="Kodak T-Max P3200", data="kodak_p3200", illuminant="D55", mono=True),
    # the sheet's own speed at this development time is about ISO 308: the grey sits 0.38 stop lower than its ISO 400
    dict(name="Fomapan 400", data="foma_400", illuminant="D55", mono=True, speed=-0.38, mtf_from="kodak_trix400"),
]

# print films, in the engine's print index order (never reorder: append). view: the viewing illuminant of the dye fit
# status_a: the curves are Status A (2383: END), so the dye amounts are peak-normalized. dyes_from / sens_from: borrowed
# (the 3513DI manual charts neither). aim: Status A curves turned into dye amounts (gen.py dye_amounts), the layers - charted
# apart, "to avoid overlapping" - lined up at the maker's aim densities for a neutral grey (3513DI: manual p. 51). clipped: a
# curve that leaves the chart's frame (D 4.0) before its shoulder: it ends there (black: neutral with the others' D-max). fit: what
# gen.py fit_print_neutral evens out along the grey scale ("lab": what is seen; default: the channels' ratios). lamp: the printer / enlarger light for the printing density (default 3200 K).
PRINTS = {"kodak_2383": dict(data="kodak_2383", view="D65"),
          "fuji_3513": dict(data="fuji_3513", view="D65", aim=(1.10, 1.05, 1.05), clipped="G", fit="lab", dyes_from="kodak_2383", sens_from="kodak_2383"),
          "kodak_endura": dict(data="kodak_endura", view="D50", status_a=True)}

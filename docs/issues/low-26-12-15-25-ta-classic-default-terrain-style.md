# TA classic conversions without --style-from get the default olive terrain and sun

Area: maps (classic import, TA)
`maps/tools/ta_to_source.py` writes `layers[0]` fill [0.42, 0.46, 0.4] and the sun at azimuth 135, elevation 45 unless `--style-from` names a manifest; the TA bundle carries no terrain colour or sun. `ta_bella_omega`, `ta_permafrost`, `ta_sun_star` and `ta_terminus` are converted without it, so Permafrost (an ice map) renders dark olive-grey and Sun Star (a desert of dunes) olive-grey; only their skies (`gen_sky.py`) differ. `ta_katabatic` (snow) and `ta_drydock` (sand) have their own.

Correct: each TA classic's terrain fill and sun follow the original's biome (Permafrost snow tones, Sun Star sand tones).

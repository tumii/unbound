# Classic night and dark-sky maps: no stars, lit as day

Area: maps (classic import, skies)
Where: `maps/tools/gen_sky.py`, the new T2 manifests' `skybox` and sun

`t2_firestorm` uses `sky_lush_starrynight.dml` in the original but its manifest has `"stars": false`, so the sky is a plain navy gradient. `t2_firestorm`, `t2_reversion` and `t2_sanctuary` use the day sun (intensity 1.35, ambient 0.8, elevation 45): bright olive terrain and hard sun shadows under a navy or slate sky; Reversion's and Sanctuary's "dark" sky reads as medium slate overcast. Scene viewer, `t2_firestorm`, world frame, `--camera-at 0,-700000,250000 --look-at 0,0,60000`.

Done when firestorm shows a star field, and the three maps' ground is dim and low-contrast under their sky.

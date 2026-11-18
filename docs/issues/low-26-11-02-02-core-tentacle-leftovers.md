# CORE tentacle stripes: what the art review left open

Area: render-3d, suits
Where: `src/unbound/render/glow_tuning.hpp` `k_glow_peak_tentacle_stripe`, `src/unbound/render/entity_effects.cpp` `addStripedTube`, `src/unbound/render/tube_skin.hpp`

(a) Two stripe treatments on one suit: the tentacle stripes keep their hue while the suit and aux tube stripes still clip, pale in cyan and pure white by default.
(b) At a true 5 m the stripes show regular dashes on lower runs: about 1 px, no anti-aliasing. Crawl at 5 m unshot. At 3 m they are continuous and did not crawl across four frames.
(c) Stripes turning behind the rim fade to sparse specks at 3 m.
(d) From above the tube's highlight bands by piece (`core_heavy_top`).
(e) A white checkered patch on the shoulder in `core_throw_back`; not checked on MERC or `main`.
(f) Striped tubes are one tube skin with flush stripes two of 24 sides wide (`tube_skin.hpp`). An upright tentacle arm seen from behind at 10 m shows only a 2-3 px stub of its stripes where the earlier raised stripe pieces showed two full lines (`tools/scene_viewer` orbit `--camera back --distance 10000`, CORE heavy, mesh); at 3 m and closer the stripes read as broad bands. (d) refers to the earlier per-piece tube and needs re-judging on the skin.

(g) The MERC and CORE tube arms (mesh) are tube skins with three flush bands; with body colour F0783C their bands render pale yellow-white while the tentacles beside them read orange (`tools/scene_viewer/scenes/faction_c_tubes.sh` with `--distance 5000 --body-color F0783C`, CORE heavy side at 450). Likely the same clipping as (a); not compared against the earlier stripe rods.

Done when one stripe treatment reads across the suit, and (b) to (f) are fixed or accepted.

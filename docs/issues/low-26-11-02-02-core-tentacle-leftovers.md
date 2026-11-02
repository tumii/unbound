# CORE tentacle stripes: what the art review left open

Area: render-3d, suits
Where: `src/unbound/render/glow_tuning.hpp` `k_glow_peak_tentacle_stripe`, `src/unbound/render/entity_effects.cpp` `addStripedTube`

(a) Two stripe treatments on one suit: the tentacle stripes keep their hue while the suit and aux tube stripes still clip, pale in cyan and pure white by default.
(b) At a true 5 m the stripes show regular dashes on lower runs: about 1 px, no anti-aliasing. Crawl at 5 m unshot. At 3 m they are continuous and did not crawl across four frames.
(c) Stripes turning behind the rim fade to sparse specks at 3 m.
(d) From above the tube's highlight bands by piece (`core_heavy_top`).
(e) A white checkered patch on the shoulder in `core_throw_back`; not checked on MERC or `main`.

Done when one stripe treatment reads across the suit, and (b) to (e) are fixed or accepted.

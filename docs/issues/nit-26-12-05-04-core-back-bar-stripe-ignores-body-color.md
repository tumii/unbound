# CORE back bars' stripe ignores the colour override

Area: render-3d, suits
Where: `src/unbound/render/entity_effects.hpp` `addStripedTube` and its callers that draw CORE's straight back bars (stripe colour source)

With `--body-color 404040 --effect-color ff8000` the CORE heavy's straight back bars still draw a pure-white stripe, while the trunks and manifolds take the orange effect colour (art critic: `generated/sv/backside-slivers/after4/core_override_back/200.png`, unchanged in `after6/`).
Done when the back bars' stripe follows the effect colour (or the body colour, whichever the faction style intends) under an override.

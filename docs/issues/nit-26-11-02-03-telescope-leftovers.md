# DEEP telescopes: what the review left open

Area: render-3d, suits
Where: `src/unbound/render/tube_path.hpp` (the `k_telescope_*` constants, `telescopeTube`), `src/unbound/render/entity_effects.cpp` (`addTentacle`, `addTelescopingArm`)

(d) `addTentacle` and `addTelescopingArm` carry the same collar and sampling lines; share them when a third user appears.
(e) At 3 m each sleeve restarts at full radius and the taper is 1 to 2 px, so sleeves read as a banded jointed pipe more than as nested tubes. Taste, plan constants.
(f) In folded aux stacks at 5 m the rings merge into a ribbed zig-zag, and at 3 m the ring colour covers about as much as the sleeve. Do not widen further.

Done when (e), (f) are accepted or retuned.

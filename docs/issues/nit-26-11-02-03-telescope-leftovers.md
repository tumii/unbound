# DEEP telescopes: what the review left open

Area: render-3d, suits
Where: `src/unbound/render/tube_path.hpp` `telescopeTube`, `src/unbound/render/entity_effects.hpp`, `tools/scene_viewer/scenes/faction_c_tubes.sh`

(a) The header's `1.833` is derived from `k_telescope_cone_share` and `k_telescope_ring_radius_share` and stated without its formula; a retune leaves it silently wrong, and it is rounded down, so "holds for" is false in a tiny sliver.
(b) `BeyondTheTaperBoundTheLastRingFailsToCoverTheSleeveBeforeIt` asserts the bound is tight; the header says only "holds for". Say "exactly for", naming the last ring, or drop the test.
(c) Comment shape: `///   gripper` alone on a line in `entity_effects.hpp`, line 10 of `faction_c_tubes.sh` over-long.
(d) `addTentacle` and `addTelescopingArm` carry the same collar and sampling lines; share them when a third user appears.
(e) At 3 m each sleeve restarts at full radius and the taper is 1 to 2 px, so sleeves read as a banded jointed pipe more than as nested tubes. Taste, plan constants.
(f) In folded aux stacks at 5 m the rings merge into a ribbed zig-zag, and at 3 m the ring colour covers about as much as the sleeve. Do not widen further.

Done when (a) to (c) are fixed and (e), (f) are accepted or retuned.

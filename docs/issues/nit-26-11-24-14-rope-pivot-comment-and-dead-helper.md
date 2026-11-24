# RopePivotKind comment omits the capsule; unused pointSegmentDistance

Area: physics (grapple rope)
Where: `unbound/state/rope.hpp` `RopePivotKind`; `src/unbound/physics/grapple_step.cpp` `pointSegmentDistance` (`-Wunused-function`)

(a) The `RopePivotKind` comment lists the round pivots without the capsule's side (`k_round` feature 0).
(b) `pointSegmentDistance` in `grapple_step.cpp` is unused and warns on every build of that file.
Done when the comment names the capsule side and the dead helper is gone.

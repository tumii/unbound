# Arc end face: soft contact past an arc's end

Area: physics
Where: src/unbound/physics/collision.cpp (`capsuleArcOverlap`)

Beyond an arc's end, with the capsule axis projecting inside the end cross-section (into the wall's thickness), the distance is taken to the section's edge (`sqrt(boundary^2 + w^2)`) instead of to the end face (`|w|`), so a capsule can sink tens of mm into a thick wall end before contact. The sloped branch inherits it; `capsuleBendOverlap`'s out-of-range path does it right. Fixing it changes level-arc results, so the kernel hash scenario (no arcs today) does not catch it, but recorded replays on arc maps may diverge.
Done when the end face is exact for level and sloped arcs, tested with a capsule just past each end inside the wall.

The fix also states, in `capsuleArcOverlap`'s Doxygen, which distance applies past a length end (ISSUE 26-12-13-01).

# A rope over the corner of a tilted box can hang there or snap

Area: physics
Where: `src/unbound/physics/grapple_step.cpp` `updateRopePivots`

When the owner rises over the corner of a pitched or rolled box, 26 of 400 ropes snap and 11 stay bent, up to 892 mm longer than the straight way.
Driver: `probes/rope-pivots-1`.
Done when the rope comes off such a corner once the straight way is clear, as a test.

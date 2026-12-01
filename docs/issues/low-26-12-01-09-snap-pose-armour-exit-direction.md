# Snap pose bar direction meets the armour-exit precondition unproven

Area: arms/animation
Where: `src/unbound/animation/sidearm_hand.hpp` (`sidearmSnapPose`, `sidearmForkWidths`, `sidearmArmourExit`)

`sidearmArmourExit` requires `dir` outside the cone's half-angle of the forearm axis (`|v - H.axis*tv|^2 > (m*tv)^2`). `sidearmSnapPose` passes its bar direction `q`, which is only perpendicular to the link line `u`, not to the forearm axis, into `sidearmForkWidths`. The tests show the precondition holds on every sampled game pose, but no header promises it.

Done when `sidearmSnapPose`'s Doxygen states (and a test proves on every pose the game makes) that `q` meets the precondition, or `q` is built so it holds by construction.

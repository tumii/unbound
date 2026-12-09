# Medium side-arm support rows below -40 have no effect

Severity: low. Area: modelling, animation.

`steady_pitch.hpp` gives the medium `k_pistol` and `k_impaler_xs` support rows -89..50, but the left arm's reach gate in `src/unbound/animation/human_arm_pose.cpp` keeps the left hand off the gun below about -40: at -45 and -60 the left hand hangs loose at the hip (art critic, stills `generated/sv/sidearm-elbow-out/medium/pistol/front_-45`, `front_-60`). The screen is unchanged from the -40..50 rows, so the table promises support the pose never draws.

Fix: either let the reach gate honour the row (and check the pose), or cut the rows back to where the left arm reaches and say so in the row's Doxygen.

Decided: cut the rows back to about -40..50 (re-run `tools/arm_layout` `search --steady`) and say so in the row's Doxygen.

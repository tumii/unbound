# Medium side-arm support rows below -40 have no effect

Severity: low. Area: modelling, animation.

`steady_pitch.hpp` gives the medium `k_pistol` and `k_impaler_xs` support rows -89..50, but the left arm's reach gate in `src/unbound/animation/human_arm_pose.cpp` keeps the left hand off the gun below about -40: at -45 and -60 the left hand hangs loose at the hip (art critic, stills `generated/sv/sidearm-elbow-out/medium/pistol/front_-45`, `front_-60`). The screen is unchanged from the -40..50 rows, so the table promises support the pose never draws.

Fix: either let the reach gate honour the row (and check the pose), or cut the rows back to where the left arm reaches and say so in the row's Doxygen.

Decided: cut the rows back to about -40..50 (re-run `tools/arm_layout` `search --steady`) and say so in the row's Doxygen.

Decided, not yet implemented: re-running `search --suit medium --steady` prints -89..50 again for these rows, because the search never consults the support's reach gate (`steadyWeight(supportMargin(...))`); `support_search_test` pins the side-arm rows to what the search prints, so a hand cut fails it. Teaching the search the gate (for each side arm on the side-arm carrier, step the interval in past every grid pitch where the settled targets with an unbounded interval are not a full `k_support`) prints medium -40..35, heavy unchanged at -40..35, and light -40..40 for every side arm (today -40..80 and -70..80 to -70..85). Open: whether the light rows may move with it, and whether the upper end follows the search (35) or stays at 50.

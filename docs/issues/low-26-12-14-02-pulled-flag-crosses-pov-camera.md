# The pulled-in flag sweeps through the first-person camera

Area: animation, render-3d
Where: `src/unbound/animation/arm_reach.hpp` (`flagPullInGrip`, `k_flag_swing_clearance_mm`)

In video 08's `c2a_pov` (scene `s2a`), from raw about 1466 to 1533, after the grab the flag swings up into the carry pose through the camera's near plane: the cloth fills the top of the frame, then the pole crosses the screen at point-blank range (art critic). The swing clears the suit capsule, not the first-person eye. Probably independent of the scene's look, so likely in every first-person pickup.
Done when a first-person pickup's pull-in keeps the flag's cloth and pole out of the near plane, judged on `c2a_pov` from raw 1400 to 1700.

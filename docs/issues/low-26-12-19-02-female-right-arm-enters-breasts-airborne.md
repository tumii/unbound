# Female right arm enters the breasts when airborne with a side arm

Area: animation
Where: `src/unbound/animation/human_arm_pose.cpp` (the right, gripping arm's pose)

- [ ] On a female body the right (gripping) arm's core enters the breast forms by up to 38.4 mm (light) and 43.8 mm (medium); the heavy stays clear (-12.9 mm). Worst case: airborne at 40 m/s with a side arm. The left support arm is checked against the breasts (`heldArmBustDepthMm`); the right arm is not.

Done when the right arm stays within the 10 mm allowance (`k_held_bust_overlap_mm`) on every suit, airborne included.

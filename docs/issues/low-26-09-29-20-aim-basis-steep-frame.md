# Aim basis roll flip and steep frame test gap

Area: weapons
Where: detail::aimBasis(aim_dir, heading); detail::steepAimFrame, frame_scene test

Aim basis roll flip and steep frame test gap. Done when every item below is fixed, or recorded as a decision where it says developer call.

- [ ] (a) aimBasis can roll the gun upside down near the short-vector fallback: `detail::aimBasis(aim_dir, heading)` turns over quickly around its short-vector fallback (horizontal part anti-parallel to the heading's right near `s0/2`, about 1.3 degrees from vertical): a third-person target well below and slightly behind can roll the gun upside down and swap two-muzzle barrels (deterministic). Untested; add a test and smooth the fallback.
- [ ] (b) Aim stutter fix is proven only by the frame_scene test; steepAimFrame tested only through weaponAim: The uphill smoke also passes on main (the view-ray aim point's azimuth equals the view yaw); the stutter fix is proven only by the frame_scene test. `detail::steepAimFrame` is tested only through `weaponAim`; no promised bound on right-vs-heading for a near-vertical (not exact) barrel.

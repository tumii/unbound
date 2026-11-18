# Looking down: support hand, chin on yoke, beard, aim-path eye

Area: arms/animation
Where: kinematics/look_rig.hpp `lookPose`; animation/body_motion_drive.hpp `bodyMotionTarget`; render/core_beard; body_motion_drive_test.cc `aimAt(-89.0)`

Done when each item below is fixed, accepted in playtest (P-MOV-29, P-ARM-60) or pinned.

- [ ] (a) Straight down (about -89 degrees) the support hand lets go of a two-handed gun and hangs open left of centre in first person; at -60 it is on the gun. The hold curves did not change, so this is probably the existing steep-look release; P-ARM-60 calls a hand off the grip wrong.
- [ ] (b) Standing at -89 the chin sits on the yoke edge with no visible gap on every suit; on the MERC heavy the visor slit ends jagged at the yoke edge, which may be a contact of about a millimetre (the plan measured up to 10 mm on the heavy at the 75 degree limit, standing reaches 64).
- [ ] (c) The CORE beard is hidden between chin and chest at -89 (one to three strand ends show); it hangs free down to -60. A re-drape for the lower chin is the follow-up.
- [ ] (d) With an `aim_target`, `bodyMotionTarget` takes the pitch from `aim.frame`, whose elevation tilts toward the target, while `eyePoint` uses `view_pitch`: the drawn eye is off the sim eye by up to 0.035 mm inside the cap (tester measurement). Invisible; decide whether the app's `weaponAimOf` path should match exactly.
- [ ] (e) `body_motion_drive_test.cc` aims "straight down" with the literal `aimAt(-89.0)`; spell it from `k_aim_frame_max_elevation` so it keeps meaning the cap.

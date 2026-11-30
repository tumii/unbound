# Held-gun view-ray exemptions have no header behind them

Severity: low. Area: animation, kinematics.

`demotedGun` in `src/unbound/animation/look_pitch_view_test.cc` skips the held-gun view-ray check (A6) for the impaler S/M, the imploder S/M, the impaler XS and the imploder XS, with the comment "measured, not promised (firingWeaponPose)". No header says so: neither `kinematics/weapon_pose.hpp` (`firingWeaponPose`; its only "measured, not promised" sentence is about `throwOrigin`) nor `animation/body_motion_drive.hpp` (promise H) nor `look_rig.hpp` names these weapons. A6 for these six types is enforced nowhere, so a geometry change could cover the screen centre without a failing test, and the test's file comment credits "the headers" with a demotion they do not state.

Fix: name the six exempt types in the A6 held-gun view-ray paragraph as measured, not promised, and point the test comment at it; optionally bound their measured distance from the centre in a test.

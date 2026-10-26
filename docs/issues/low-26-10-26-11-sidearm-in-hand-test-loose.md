# sidearmInHandBox held-pose equality tested loosely

Area: arms/animation
Where: `src/unbound/animation/human_arm_pose.hpp` (`sidearmInHandBox`), `src/unbound/animation/sidearm_snap_test.cc` (`SidearmInHandBoxTest.IsTheHeldPoseOnASettledSideArmHold`)

`sidearmInHandBox` promises equality with `heldWeaponPose` on a settled side-arm hold: centre within 1e-6 mm, axes within 1e-9, half extents exactly, for any body motion. The test checks axes through dot products within 1e-9 of 1 (an angle of about 4.5e-5 rad), never checks `right` or the half extents, and runs only with zero body motion. The promise also assumes one side-arm slot: an over-capacity loadout could give two slots the side-arm carrier, and during a switch between them the hand stays on the leaving gun.

Done when the test asserts the promise per component, with half extents and non-zero motion, and the Doxygen either states the single-slot condition or the case is shown unreachable.

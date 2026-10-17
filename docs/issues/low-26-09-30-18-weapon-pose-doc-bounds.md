# Weapon pose and suit geometry doc bounds

Area: docs
Where: unbound/kinematics/weapon_pose.hpp; weapon_pose_test.cc; suit_geometry.hpp; suit_geometry.hpp Sources note, firing[k_left_shoulder], k_weapon_fire; unbound/kinematics/weapon_pose.hpp ~478-482, firingWeaponPose

Done when the Doxygen/Sources notes match measured values and are pinned by tests.

- [ ] (a) The reach paragraph in `unbound/kinematics/weapon_pose.hpp` names the wrist point as `P - pose.forward * o`, before the inner-reach turn; inline comments in `weapon_pose_test.cc` (l.712, 735-736, 753-754); `LevelAimsAtAnyYawEqualTheFormulaWithoutTheStandoff` and `ShoulderMountsHaveNoStandoffAtAnyPitch` compare at 1e-6 mm where the header says exactly; the smoke uses only the pistol; `SteepStandoff` is plain data in the algorithm header `suit_geometry.hpp`.
- [ ] (b) `suit_geometry.hpp`'s Sources note on `firing[k_left_shoulder]` still derives the mount from `k_weapon_fire`, now only the 45 degree estimate. The mount was not re-derived and nothing tests it. Re-derive and pin it with a test; sweep the comments.
- [ ] (c) `firingWeaponPose`'s Doxygen says 'up to 37.7 / 21.7 / 25.8 mm' beyond reach under the standing motion; HEAD measures 37.96 / 22.06 / 25.82, so the light and medium bounds are exceeded. Update the bounds or the pose.

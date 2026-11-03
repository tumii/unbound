# Carrier, gripper and utility arm rig nits

Area: docs
Where: grapple_step_test, physics_world_test; bodyPartPoses, detail::carriedFlag, k_arm_throw_tilt_deg, k_arm_body_clip_tolerance_mm; detail::grip...

Done when each item below is fixed.

- [ ] (a) Two tests depended on the old low cast origin and were re-aimed (`grapple_step_test` swing scenario, `physics_world_test` tap cast) - a third may exist. Also: no far-distance (20-50 m), flag-carry or 2D-backend arm picture exists.
- [ ] (b) The torso clearance covers segment axes, the drawn cylinders may sink up to their radius; the medium flag fraction sits at about 0.0600 against a 0.06 bound; pre-existing: the top camera cuts off the heavy's back, the 475 ms switch frame is never written.
- [ ] (c) Torso boxes are indexed by enum value and duplicate `bodyPartPoses`; `detail::carriedFlag` returns a raw nullable pointer; the 20 degree throw tilt lives in modelling and in `k_arm_throw_tilt_deg`; `k_arm_body_clip_tolerance_mm` is now unused by tests.
- [ ] (e) `k_gripper_part_max = 6` restates `k_gripper_digit_max * 2`; `utilityGripperPose`'s `\pre` "as `armPose`" inherits `armWeaponBoxPose`'s undocumented occupied-slot gate; a knuckle with `up == 0` (only for `r < 2` mm) is undocumented; the relation tests "hub wider than the arm" and "knuckles within the hub" rest on the plan's shape, not header sentences.

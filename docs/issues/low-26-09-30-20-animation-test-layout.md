# Reorganise animation tests and document limb tolerances

Area: build/hygiene
Where: src/unbound/animation/weapon_parts_test; src/unbound/app/skeleton_pose_test; k_limb_degenerate_length, k_limb_same_direction, k_limb_hinge_min_length; walking A/D test

Done when each item below is fixed.

- [ ] (a) `//src/unbound/animation:weapon_parts_test` now holds only three `DiscDrawRadiusTest` cases (a modelling function), two of them duplicates of `round_size_test.cc`. Fold the table case into `unbound/modelling/weapon/round_size_test.cc` and delete the target.
- [ ] (b) The leg `stepWorld` smoke lives in `//src/unbound/app:skeleton_pose_test` (not `//src/unbound/animation:body_motion_test`) and could pass on rest legs alone (requires no stride tick). Tolerances `k_limb_degenerate_length`, `k_limb_same_direction`, `k_limb_hinge_min_length` need documentation.
- [ ] (c) The walking A/D test samples 4 phases, forward and right travel, yaw 0 (the 8-direction 1/16-phase claim rests on a throwaway probe).

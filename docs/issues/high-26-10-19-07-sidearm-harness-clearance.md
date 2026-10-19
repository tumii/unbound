# Side-arm harness clearance not met

Area: arms/animation
Where: `unbound/modelling/suit/sidearm_harness.hpp` (`k_sidearm_harness_rows`), `src/unbound/animation/weapon_motion.hpp` (`idleWeaponPose`, the side-arm rest), `src/unbound/animation/sidearm_model.hpp` (`sidearmViolations`), `tools/arm_layout --sidearm`

The side-arm clearance is measured, not promised: the searched rows (light −30/80/150°, medium −20/80/160°, heavy −45/80/135°) leave 1 181 / 1 357 / 1 226 asserted violations. By (case, kind), all suits together: `k_gun_hand` draw 468, put-away 468; `k_gun_body` put-away 376, draw 371, rest 361; `k_gun_arm` rest 280, put-away 250, draw 201; `k_strap` draw 207, rest 175, put-away 129; `k_gun_gun` draw 142, put-away 2; `k_limits` put-away 128, draw 64; `k_uneven` put-away 68, draw 64; `k_limb` put-away 8; `k_long` put-away 2. `k_handover` is 0.

- [ ] (a) The rest at the ready pose (melee current) is inside the trunk on every suit and pitch: pistol 76–79 mm, thumper up to 121 mm (heavy). The side-arm boxes (pistol 312 mm long) are longer than the forearm (about 255 mm), so a rest flipped back about the wrist reaches past the elbow into the upper arm and torso; no hinge row fixes it. Options: a shorter folded side-arm envelope, a per-weapon harness, or a different rest (sliding along the forearm).
- [ ] (b) Near φ = 0 the gun's parts other than the trigger box sit about 5 mm inside the open hand, independent of the row.
- [ ] (c) Putting the side arm away to a tube gun at pitch ≥ 75° blends the hand linearly from the aimed-up grip to the muzzle-down hand-over grip; the blended forward passes near zero and flips (`k_uneven` up to about 300).
- [ ] (d) `pivot_up` sits at the top of its search range (80 mm) on every suit: the range binds.
- [ ] (e) No test guards against regression: nothing asserts any part of the model, so the asserted count can grow unnoticed.

Done when the model's asserted count is 0 on every suit, or the remaining entries are accepted with their depths asserted on the rows' header.

# Deployable/mine physics doc, include and test nits

Area: build/hygiene
Where: physics_world_test.cc; unbound/kinematics/deployable.hpp, markerAimDirection, physics_world.cpp; `markerAimDirection` in unbound/kinematics/deployable.hpp, deployable_step.hpp, deployable_step_test.cc, unbound/game/deployable.hpp

Done when each item below is fixed.

- [ ] (a) Two stepWorld tests pin behaviour no header promised (`explosions.size() == 2` on a teammate blast rests on the chain-reaction sibling test), and new test code in `physics_world_test.cc` carries inline comments. Document the behaviour in the header and drop the comments.
- [ ] (b) `unbound/kinematics/deployable.hpp` (data leaf) now includes `unbound/game/arm.hpp`; `markerAimDirection` re-spells `aimDirFromYawPitch`; `physics_world.cpp` repeats the pouch-tie gate instead of deriving it; a spectator who still owns a live marker sees its tube (teamless mode).
- [ ] (c) "barrel" wording remains in `markerAimDirection` (`unbound/kinematics/deployable.hpp`), `deployable_step.hpp` and `deployable_step_test.cc` comments; `k_marker_emitter_radius_mm` sits without a blank line before the next block in `unbound/game/deployable.hpp`; the box/mine shell test relies on a positive inflate the header does not state; `MarkerIsTheDocumentedThirtyByThirtyByTwentyCentimetreBox` pins 150/150/100.

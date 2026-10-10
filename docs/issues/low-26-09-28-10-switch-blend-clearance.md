# Weapon switch blend and hand-over clearance

Area: arms/animation
Where: rest-to-held blend; medium default loadout, reach search; hand-over, side arm blend; weaponOpenFraction (src/unbound/render/entity_effects.cpp, animation/arm_layout.hpp)

Switch/hand-over path items; done when each is cleared or accepted with a pinned bound.
- [ ] (a) During a switch blend the weapon box and its pair pass through the torso: During a switch blend the box (the linear rest-to-held blend) and its pair pass through the torso; no guarantee by design. The path around the torso and the drop-and-catch timing are the developer's animation follow-up.
- [ ] (b) Decide: medium pair's right waypoint lies 41 mm inside the chaingun S rest box: On the medium default loadout the medium pair's right waypoint lies about 41 mm inside the chaingun S rest box (a small claw on the gun from behind); the reach search is skipped there. Developer to decide.
- [ ] (c) Outgoing side arm crosses the incoming pair gun at hand-over (medium 1->2, 37 mm): The outgoing side arm crosses the incoming pair gun at the hand-over point (medium 1->2 about 37 mm at t about 0.7); blending the side arm to its strap earlier made it worse.
- [ ] (d) Outgoing side-arm gun still ~73% unfolded at hand-over: On a side-arm draw the outgoing pair-carried gun is still ~73 % unfolded when it reaches the hand-over key and travels on partly open. `weaponOpenFraction` folds over `1 - 2 t_out` while the gun reaches the key at `t_out` = 2/15. Fold over `[0, a]` instead (a = the time the gun reaches the key) and update the test that pins the current rule.

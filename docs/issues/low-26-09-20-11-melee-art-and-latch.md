# Melee blade art and hand/latch issues

Area: arms/animation
Where: melee swing draw, nameplate/health bar overlay; humanArmPoses melee rest pose; melee swing

Melee presentation items; done when each is fixed or accepted.
- [ ] (a) Blade at -80 pitch passes through suit and floor; overlay order odd: At pitch -80 the blade is inside the suit for the first half of the sweep, then leaves through the belly and the floor (`c_light_down_side_720`); whether the ground occludes it is unshot. A steep up-swing overdraws the nameplate glyphs while the health bar overdraws the blade (`c_heavy_up_side_720/200.png`): inconsistent overlay order.
- [ ] (b) No suit shows its melee weapon at rest; heavy blade at head height: No suit shows its melee weapon at rest; on the heavy the blade leaves the capsule at head height (pre-existing pose).
- [ ] (c) Melee hand re-solved at current heading while blade keeps latched swing frame: The melee hand is re-solved at the current heading while the blade keeps the latched swing frame, so turning mid-swing can leave the wrist short of the blade.

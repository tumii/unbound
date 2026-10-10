# Fix stowed/drawn weapon placement and trigger boxes

Area: render-3d
Where: stowed railgun, stowed mortar; stowed railgun placement; weaponMuzzleOffset, k_left_shoulder; weapon part drawing (weaponParts); large gun stow, nameplate; frozen gun path, side-arm pistol

Stowed and drawn large-weapon placement relative to the suit. Done when each item below is fixed.

- [ ] (a) [stowed railgun, stowed mortar] The stowed railgun stands about 1 m above the head and crosses the nameplate/health bar, and its cyan abuts the cyan bar at 8 m; the stowed mortar covers the left shoulder thruster. Taste: stowed railgun silhouette resembles a flag carrier at distance; the heavy's back is a pile of coloured boxes in profile; held non-arm weapons float 1.5 m in front of the body with nothing connecting them; the attach-indicator arrow draws in HUD-less viewer scenes.
- [ ] (b) [stowed railgun placement] In profile the stowed rail floats 0.15-0.6 m behind the back, attached only to the hand.
- [ ] (c) [weaponMuzzleOffset, k_left_shoulder] Large weapons float above the left shoulder (disc/shuriken L 140-220 mm, others 37-229 mm; only chaingun_l rests on it), with one shared `k_left_shoulder` for all sizes; a per-weapon `up` in `weaponMuzzleOffset` would seat them.
- [ ] (d) [weapon part drawing (weaponParts)] Trigger boxes are drawn on stowed and rest weapons (the stowed side arm reads as a T across the right forearm), and the arm railgun's trigger hangs behind the gripping hand. Skip or reposition triggers when the weapon is not held.
- [ ] (e) [large gun stow, nameplate] Pre-existing: the ego nameplate and health bar are drawn over the drawn large gun; the stowed large gun hangs inside the utility-arm cluster at rest; at mid-draw the swinging gun passes close to the utility arms.
- [ ] (f) [frozen gun path, side-arm pistol] Drawn railgun, mortar and disc launcher M sit level on or just above the crown and cover the nameplate and health bar (frozen gun path). The side-arm pistol floats unheld at the start of a slot switch (low confidence).

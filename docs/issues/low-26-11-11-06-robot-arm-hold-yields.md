# Robot-arm hold yields: tune them away

Area: arms/animation
Where: `tools/arm_layout/hold_yields.hpp` `k_hold_yields` (170 entries); `unbound/modelling/suit/hold_table.hpp` `k_hold_curves` (heavy `k_large`, medium and light `k_arm` keys); `bazel run //tools/arm_layout:search -- --hold --report` prints the current list

Done when each group is tuned away (its entries leave `k_hold_yields`, the barrel rule of 2 degrees still holding) or accepted after playtest P-WPN-76.

- [ ] (a) [heavy `k_large`, +45 to +60] Comfortable reach short by 4.6, 12.8, 22.7, 34.1 mm (14 guns each). In play, between +50 and +60 launch elevation the claws sit up to about 2 cm off the gun's rail (the anchor up to 1.04 arm lengths from the root). Invisible at 720p in a close third-person shot (`generated/sv/hold-barrel-aim-arms/extra/mortar_p55_leftrear/1200.png`).
- [ ] (b) [heavy `k_large`, +65 to +89] One arm sample inside the gun (84 entries); the arm's end slides under the gun's lower face (`extra/mortar_p70_leftrear/1200.png`); from behind the gun hides the top of the helmet.
- [ ] (c) [heavy `k_large`, -89] Reach short by 0.1 mm (14); impaler L and impaler EX L one gun sample inside the body (2): the gun's lower end sinks into the left shoulder, the round still leaves visibly in front of the chest (`extra/impalerL_m89_frontleft_fire/1330.png`).
- [ ] (d) [heavy `k_large`, +10] Impaler M and EX M gun share 0.006 under the 0.008 floor (2); see issue 26-09-28-16 (d).
- [ ] (e) [medium `k_arm`] Railgun and grapple reach short at -89 (2); arm against the gun from +75 to +89 (6, two of them at +89 also short of reach). Reads as a grip in close shots (`extra/rail_medium_p80_leftrear/1200.png`).
- [ ] (f) [light `k_arm`, +89] Railgun and grapple: one arm sample inside the gun (2); the claw block overlaps the gun edge by a few pixels up close (`extra/rail_light_p89_leftrear/1200.png`).

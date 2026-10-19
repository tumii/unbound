# Tube clearance residuals

Area: arms/animation
Where: `unbound/modelling/suit/tube_arms.hpp` (`k_tube_rows`, residual list), `src/unbound/animation/tube_layout.hpp` (`measureTubeClearance`, `TubePathMeasure`), `tools/arm_layout --tubes --report`

Tube clearance is reported, not promised. Current values (`tube_switch_test` log):
- [ ] (a) Gun clearance on the switch paths (box grown by 5 mm, pitch 0, worst over `tubeSlotGuns`; measured, not promised): body light 0.0, medium small -0.2, medium medium -4.5, heavy small -5.6, heavy medium -2.6 mm; main orbs light 9.1, medium small -9.5, heavy small -53.0; heavy waist orbs small -51.3 (134 ms out), medium -22.3 (28 ms in).
- [ ] (b) Tubes into other stowed guns: medium small -48.7, medium medium -35.0, heavy small -32.7, heavy medium -31.7. Into the body: heavy medium -3.1. Into main orbs: medium small out -7.5 to -11.3, heavy small in -9.0, out down to -27. The heavy's tubes against the hanging large gun are not split per gun.
- [ ] (c) The ball launcher rides the tube path but is outside `tubeSlotGuns`: chest -44 to -71 mm, main orb down to -82 (heavy small), heavy waist -57 to -70. Listed on `k_tube_rows` but not asserted at its listed depth, so it can grow unnoticed.
- [ ] (d) The medium's seven small/medium stow-pair overlaps (66, 46, 36, 16 and three of 6 mm) are listed on `k_tube_rows`' header but not asserted, so they can grow unnoticed.
- [ ] (e) The tube model's stand-in large gun is the widest one, now the boom blaster (half width 180 mm, `tubeStandInLargeGun`). Its width was admitted as "no tube clearance worse than with the mortar stand-in", since the mortar's own are already negative (down to -85 mm); the tube keys were searched with it in place.
Done when each is cleared, or accepted with its depth asserted on the table header.

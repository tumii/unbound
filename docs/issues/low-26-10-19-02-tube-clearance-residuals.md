# Tube clearance residuals

Area: arms/animation
Where: `unbound/modelling/suit/tube_arms.hpp` (`k_tube_rows`, residual list), `src/unbound/animation/tube_layout.hpp` (`measureTubeClearance`, `TubePathMeasure`), `tools/arm_layout --tubes --report`

Tube clearance is reported, not promised. Current values (`tube_switch_test` log):
- [ ] (a) At rest the heavy's small-slot left tube end enters the hanging large gun by 11 mm (the stowed chaingun's barrel top, where the tube holds, is 7 mm from the large gun's box). Needs a stow move or a thinner heavy tube.
- [ ] (b) Tubes into the body: light -11.6 mm on every sample (likely the root's seating), medium -15, heavy -13 to -40 mm. Into other stowed guns: medium -16; heavy small slot outgoing -110 to -170, heavy medium slot -26 incoming and -82 to -167 outgoing.
- [ ] (c) The ball launcher rides the tube path but is outside `tubeSlotGuns`: chest 53-62 mm, a main orb 37-58 mm, the heavy's waist orb 24-27 mm. Listed on `k_tube_rows` but not asserted at its listed depth, so it can grow unnoticed.
- [ ] (d) The heavy's least waist-orb clearance is 3.6 mm (5 mm inflation included); the art critic saw the gun's lower end over the waist thruster's nozzle from a low right camera. The model covers pitch 0, zero motion, the folded envelope (an impaler's opening limbs on the hand legs are larger) and the 40 mm orb sphere rather than the drawn pod.
- [ ] (e) The tube model's stand-in large gun is the widest one, now the boom blaster (half width 180 mm, `tubeStandInLargeGun`). Its width was admitted as "no tube clearance worse than with the mortar stand-in", since the mortar's own are already negative (down to -85 mm); the tube keys were not re-searched for it.
Done when each is cleared, or accepted with its depth asserted on the table header.

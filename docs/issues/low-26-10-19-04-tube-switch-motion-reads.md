# Tube switch motion reads

Area: arms/animation
Where: `unbound/modelling/suit/tube_arms.hpp` (`TubeSwitchKeys`: `take_over`, `swing`), `src/unbound/animation/tube_switch.hpp` (release path), `src/unbound/animation/arm_pose.hpp` (`k_switch_lift`)

- [ ] (a) `take_over` sits at or just above shoulder height (to keep the gun anchor under 20 mm per ms at pitch +-60): the left fist, the arm gun and a sliver of the outgoing gun flash into the lower left of the first-person view for about one frame; in third person the outgoing gun crosses in front of the visor.
- [ ] (b) The incoming gun swings about 0.5 m out beyond the right flank at the swing key, a big arc where the draft asked for a small circling motion around the waist.
- [ ] (c) At 380-400 ms of a draw the released right tube's curling end crosses the rising gun and hand from behind.
- [ ] (d) The utility arm swings out horizontally to the right before rising into `k_switch_lift`.
- [ ] (e) `tube_hold_test` asserts the left palm on the front attach only where it is in reach and does not log how many samples it skipped.
Done when each reads cleanly in the scene viewer or is accepted.

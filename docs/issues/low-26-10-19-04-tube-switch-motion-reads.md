# Tube switch motion reads

Area: arms/animation
Where: `unbound/modelling/suit/tube_arms.hpp` (`TubeSwitchKeys`: `take_over`, `swing`), `src/unbound/animation/tube_switch.hpp` (release path), `src/unbound/animation/arm_pose.hpp` (`k_switch_lift`)

- [ ] (a) `take_over` sits at or just above shoulder height (to keep the gun anchor under 20 mm per ms at pitch +-60): the left fist, the arm gun and a sliver of the outgoing gun flash into the lower left of the first-person view for about one frame; in third person the outgoing gun crosses in front of the visor.
- [ ] (c) At 380-400 ms of a draw the released right tube's curling end crosses the rising gun and hand from behind.
- [ ] (e) `tube_hold_test` asserts the left palm on the front attach only where it is in reach and does not log how many samples it skipped.
- [ ] (f) Pacing: the swing about the gun's right end out of the stow, the swing back about its left end into the stow, and the utility arm's lift and drop (`k_switch_lift_blend` 0.03, about 4.5 ms) each complete within one 10 ms tick, so they read as pops even at 25 % replay. Pace the tube legs by their faster end (26-10-19-01) and the lift with them.
- [ ] (g) Docs: `k_switch_lift`'s doc in `arm_rig.hpp` still says the lift clearance is "not promised" while `TubeLayoutTest` asserts `measureLiftArmClearance >= 0`; state the promise on `k_switch_lift_blend`/`k_switch_lift`. `measureLiftArmClearance` re-derives the lift weight instead of calling `tubeLiftWeight`, and its 1 ms sampling gives about 5 samples per ramp, less than "the whole blend".
Done when each reads cleanly in the scene viewer or is accepted.

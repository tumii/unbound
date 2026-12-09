# Tube switch motion reads

Area: arms/animation
Where: `unbound/modelling/suit/tube_arms.hpp` (`TubeSwitchKeys`: `take_over`, `swing`), `src/unbound/animation/tube_switch.hpp` (release path), `src/unbound/animation/arm_pose.hpp` (`k_switch_lift`)

- [ ] (a) `take_over` sits at or just above shoulder height (to keep the gun anchor under 20 mm per ms at pitch +-60): the left fist, the arm gun and a sliver of the outgoing gun flash into the lower left of the first-person view for about one frame; in third person the outgoing gun crosses in front of the visor.
- [ ] (c) At 380-400 ms of a draw the released right tube's curling end crosses the rising gun and hand from behind.
- [ ] (f) Pacing: the utility arm's lift and drop (`k_switch_lift_blend` 0.03, about 4.5 ms) complete within one 10 ms tick, so they read as pops even at 25 % replay. Pace the lift with the tube legs.
- [ ] (g) `measureLiftArmClearance` models the lift as a slew at `k_switch_lift_turn_rad_s` from `k_idle` to `k_switch_lift` instead of reading `tubeLiftWeight`'s blend; either it calls `tubeLiftWeight` (with the follower's slew on top) or its header says why the slew alone is the arm's path. Decided: call `tubeLiftWeight` if the runtime arm uses the blend; otherwise document the slew model in the header.
Done when each reads cleanly in the scene viewer or is accepted.

# Decide: should the utility arm return from a tube switch's lift as fast as it lifts?
Area: arms/animation
Where: `src/unbound/animation/arm_follow.hpp` `k_arm_follow_floor_rad_s` and the lifting rule of the arm follow; `src/unbound/animation/tube_switch.hpp` `k_switch_lift_turn_rad_s`, `k_switch_lift_blend`

When a player switches between tube guns, the utility arm's hand segment swings back and up out of the gun's way, then down again. Seen from behind, the arm still sticks back above the helmet for about 100 ms after the new gun is in hand.
The drawn arm turns toward the lift at up to `k_switch_lift_turn_rad_s` (1000 deg/s, about 90 ms for the quarter turn) while the switch lifts, and back at the follow floor `k_arm_follow_floor_rad_s` (540 deg/s, about 170 ms) after it (`arm_follow.hpp`, `tube_switch.hpp`).
Options: (1) return at the lift rate, so the arm is down about 80 ms sooner; (2) keep the slower return (a softer settle, the arm visibly up after the draw); (3) a rate between, or an eased return. Judged at P-ARM-57.

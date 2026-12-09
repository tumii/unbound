# Human arm and hand pose test/doc nits

Area: build/hygiene
Where: human_arm_pose.hpp, hands_e_melee_left.sh; k_steady; hand_test

Done when each item below is fixed.

- [ ] (a) Data and algorithms share `human_arm_pose.hpp`; `hands_e_melee_left.sh` departs from the plan's arguments (the spawn slot is not melee).
- [ ] (b) The public `k_steady` row names `detail::handForwardReach(suit, k_trigger)` and a test pins it through that helper; `hand_test` recomputes every hand ratio.

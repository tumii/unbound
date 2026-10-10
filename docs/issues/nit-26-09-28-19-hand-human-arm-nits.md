# Human arm and hand pose test/doc nits

Area: build/hygiene
Where: k_steady_end_tolerance_mm, human_arm_pose.hpp, hands_e_melee_left.sh; k_steady; detail::handForwardReach; hand_pose.hpp; human_arm_pose_test.cc; arm_chain_test.cc; derivedHandover

Done when each item below is fixed.

- [ ] (a) `k_steady_end_tolerance_mm` is a raw double; data and algorithms share `human_arm_pose.hpp`; `hands_e_melee_left.sh` departs from the plan's arguments (the spawn slot is not melee).
- [ ] (b) The public `k_steady` row names `detail::handForwardReach(suit, k_trigger)` and a test pins it through that helper; `handForwardReach` reads the thumb's `half_thickness` where its forward extent is `half_width` (equal today); stale includes (`<numbers>` in `hand_pose.hpp`, `<limits>` in `hand_pose_test.cc`); `hand_test` recomputes every hand ratio.
- [ ] (c) Tester inline comments in `human_arm_pose_test.cc` (attributes whole-mm rounding to `spawnFromBasis`, it is `fireLaunchBasis`) and `arm_chain_test.cc`; the Proportions paragraph wraps `* H` at a line start (may render as a bullet); `derivedHandover` says 207 where 207.87 was measured; the +-1e-13 mm arm-chain targets are about one ULP and may round onto the sphere.

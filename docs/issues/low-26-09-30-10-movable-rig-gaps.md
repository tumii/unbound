# Movable body rig: measure from posed body, tests

Area: arms/animation
Where: flagPullInGrip; humanArmPoses; carrier gripper tests; meleeBladePose

Items where the posed body is not used consistently; done when each measures from the moved body and has a test.
- [ ] (a) Movable rig: flagPullInGrip ends at the rest carry hand: `flagPullInGrip` ends at the upright body's carry hand, so there is a step to the moved `FK(k_flag_carry)` when the pull-in ends under motion. Split it: path in world, `G1` in body.
- [ ] (b) humanArmPoses measures left steady gate, reload clamp, laser from the rest shoul: `humanArmPoses` measures the left steady gate, the reload clamp and the laser `W` from the rest left shoulder instead of the moved one. Verify against the body-motion result and measure from the posed shoulder.
- [ ] (c) Movable-rig test gaps: The large-arm-without-a-large-weapon gripper relation never runs (every default heavy loadout carries a mortar), and the holding-member-on-target relation is tested at rest only.
- [ ] (d) meleeBladePose has no body motion: `meleeBladePose` has no motion: the blade's rear can leave the left hand when its world target is out of reach of the moved shoulder. Also `flagPullInGrip` ends at the upright body's carry hand (a step to the moved `FK(k_flag_carry)` when pull-in ends under motion; split it: path world, body in `G1`).

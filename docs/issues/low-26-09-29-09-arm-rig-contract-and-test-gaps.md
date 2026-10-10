# Arm rig and weapon-readiness contract/test gaps

Area: arms/animation
Where: solveChain, flagTouches; arm_pose.hpp and its tests

Missing tests and doc fixes of the arm rig; done when each is tested or reworded.
- [ ] (a) Arm rig contract/test gaps: solveChain convergence, hand-over pose, blocked waypoint, reach continuity: `solveChain` converges only for d in [r + 0.25 S, 0.9 S] (probe, not proof); the 16(c) header also claims the hand-over pose, but only settled states are tested; when the waypoint is blocked the skipped search may return a candidate that breaks the torso or width bound (untested); the frame-to-frame continuity of the chosen reach candidate is untested (a possible jump of up to a 15 degree stand-off during a switch); `flagTouches`' doc says 'capsule centre' but the sim passes the feet (pre-existing).
- [ ] (b) Weapon-readiness pose tests leave gaps: The launcher's three-leg path is checked only at the ends, mid-charge and by the clearance sweep. The clearance statement in `arm_pose.hpp` is worded as a dated measurement but a test pins it (reword as a contract or drop the pin). No `t_out` is promised from which the aft member reaches the gun, and the side-arm test may never run its beyond-4L branch. Add the missing checks / reword the Doxygen.

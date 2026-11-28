# Heavy: the left elbow pops when switching from a side arm to a steadied tube gun

Area: arms/animation
Where: `src/unbound/animation/human_arm_pose.cpp` (the incoming-tube rule sets the left target to the ready hand but keeps hold `k_steady`; the left arm is then IK-solved with the default hint), `src/unbound/animation/hand_follow.hpp` (checks hands only)

- [ ] (a) On the heavy, from a settled side arm (left arm at the exact ready pose) to a steadied small tube gun, the left hand stays on the ready target but the left elbow jumps about 170 mm on the first tick, because the incoming steady counts as off the ready pose and is solved with the default elbow hint. Found by reading the code and the support-hand tests; main behaves the same by reading, not run.
- [ ] (b) Nothing catches it: `resolveHandFollow` and the hand-follow tests check hand positions only.
Done when the elbow moves continuously over such a switch and a test bounds the elbow step.

# Joint limits constants, helpers and smoke nits

Area: build/hygiene
Where: joint_limits_scenarios_test.cc, joint_limits_test.cc, joint_angles.hpp (SphericalDirection)

Done when each item below is fixed.

- [ ] (b) The smoke checks only the trunk verdict per frame (rest all_ok sits in `JointLimitsRestTest`); `RollReferenceTest` pins theta = 90; an unrequested `operator==` on `SphericalDirection`.

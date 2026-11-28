# The inner-reach promise for an eased steady hand is untested

Area: arms/animation
Where: `src/unbound/animation/human_arm_pose.hpp` ("Inner reach", settledHoldArms "The eased steady"), `src/unbound/app/human_arm_pose_test.cc` (`ASettledHoldTurnsAtMostThePromisedAngle`)

- [ ] (a) The header promises that a settled arm turns its hand at most the inner-reach angle, only to put the wrist on `r_in`, for every target, the eased steady (`0 < w < 1`) included. The settled-hold test now checks the left steady only at `heldSteadyWeight >= 1`: its old reference forward for the eased case was a linear blend, not the header's `detail::turnedHand(ready_T, steady_T, w, ...)`. `turnedHand` is public (`animation/hand_target.hpp`), so a test can rebuild the reference.
- [ ] (b) The comment above the test still says "a steadying left hand along the held gun" without the full-steady limit.
Done when the eased steady is checked against `turnedHand`'s forward.

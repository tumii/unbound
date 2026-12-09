# Throw swing animation plays or pops incorrectly

Area: arms/animation
Where: held placeable, flag pull-in, impaler pair wrist (`heldPlaceablePose`, arm_pose.hpp)

Throw/place animation discontinuities; done when none of these cases pops.
- [ ] (b) Held placeable vanishes for 60 ms swing; flag pull-in throw pops; wrist jump: The held placeable vanishes for the 60 ms swing before the placed item appears (engaged only in the windup) (in 2D only, a throw started inside the 300 ms flag pull-in still starts from the carry pose); for impalers on a pair the right wrist may jump by (R - spine.up) at t = 1/2.

# Throw swing animation plays or pops incorrectly

Area: arms/animation
Where: overcharge state, throw swing; held placeable, flag pull-in, impaler pair wrist

Throw/place animation discontinuities; done when none of these cases pops or plays without an item.
- [ ] (a) Throw-swing animation plays while nothing leaves the hand: The throw-swing animation plays while nothing leaves the hand (open from the overcharge-state work).
- [ ] (b) Held placeable vanishes for 60 ms swing; flag pull-in throw pops; wrist jump: The held placeable vanishes for the 60 ms swing before the placed item appears (engaged only in the windup) (in 2D only, a throw started inside the 300 ms flag pull-in still starts from the carry pose); for impalers on a pair the right wrist may jump by (R - spine.up) at t = 1/2.

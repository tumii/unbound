# armPose's throw bullet bounds the release reach by arm lengths the arm does not have

Area: animation
Where: `src/unbound/animation/arm_pose.hpp` (`armPose` Doxygen, the throwing bullet's `release` paragraph); `src/unbound/animation/arm_pose.cpp` (release pose)

The bullet states the release point is within `l1 + l2 + l3` "(1020, 1300 and 1300 mm)" of the root, with bounds of 796 / 1036 / 1035 mm. The utility arm is 200 + 200 + 400 = 800 mm on every suit (`unbound/modelling/suit/suit_geometry.hpp`), so the figures are stale, and on the medium and heavy the stated bound exceeds the arm: the claim "under `l1 + l2 + l3`" does not hold as written.

Done when the bullet states the real segment lengths and either a bound that holds or what the two-bone solve does when `throwOrigin` is out of reach.

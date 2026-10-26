# Side-arm holding position and mechanism rework

Area: arms/animation
Where: `src/unbound/animation/human_arm_pose.hpp` (`sidearmPivot`, `sidearmSnapPose`, `sidearmInHandBox`, the side-arm hold of `settledHoldArms`); `unbound/modelling/suit/forearm_mounts.hpp`

The snap mechanism assumes a held side arm close to the forearm line, so the pin sits on the forearm armour's ridge and the strap runs into the gun. A side arm held further out from the body, with a milder wrist angle, would make the arc from the arm into the hand smoother and let the mechanism sit on the inner side of gun and arm instead of on the ridge and inside the gun.

Done when the side arm's held position and the snap mechanism are redesigned together: a held pose with less severe wrist angles, the pin and strap on the inner side of gun and arm, and a smooth arc between rest and hand. The rest roll of about 45 deg (the gun below the forearm from the ego's view) is accepted and need not change.

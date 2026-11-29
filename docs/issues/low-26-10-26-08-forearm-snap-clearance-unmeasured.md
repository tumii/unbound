# Side-arm and melee snap clearance unmeasured

Area: arms/animation
Where: `src/unbound/animation/human_arm_pose.hpp` (`sidearmSnapPose`, the `humanArmPoses` melee rule), `src/unbound/animation/forearm_mount.hpp`

The side arm's arc is promised clear of the core body and the right arm on the settled hold (`sidearmSnapPose`); its hand contacts are ISSUE 26-11-29-06. Still unmeasured:
- the side arm and the melee grip against the thrusters, another held gun, the tubes and the first-person view during the snap and the grab; the melee grip against the body and the upper arm;
- the melee hand cuts from the grab pose to the arc start, and the left elbow may step at the put-back's half;
- in `body`/`capsule` mode the drawn forearm is 4 / 11 / 20 mm (light / medium / heavy) thicker than the armour hull the gun and grip rest on, so they sink that deep;
- the melee grip turns about 90 deg from the grab frame to the arc frame;

Better melee animation (grab, arc start, put-back) is wanted later, not for v0.

Done when each item is measured and either promised in the headers or accepted as an exception.

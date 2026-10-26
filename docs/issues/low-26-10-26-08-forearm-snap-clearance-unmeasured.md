# Side-arm and melee snap clearance unmeasured

Area: arms/animation
Where: `src/unbound/animation/human_arm_pose.hpp` (`sidearmSnapPose`, the `humanArmPoses` melee rule), `src/unbound/animation/forearm_mount.hpp`

No clearance is promised or measured for the rested, snapping or grabbed side arm and melee grip. Known gaps:
- the side arm (up to 312 mm) and the melee grip clip the body, the upper arm (a long side arm reaches past the elbow), the thrusters, the held gun, the tubes and the first-person view during the snap and the grab;
- the melee hand cuts from the grab pose to the arc start, and the left elbow may step at the put-back's half;
- in `body`/`capsule` mode the drawn forearm is 4 / 11 / 20 mm (light / medium / heavy) thicker than the armour hull the gun and grip rest on, so they sink that deep;
- the melee grip turns about 90 deg from the grab frame to the arc frame;
- the forearm ridge lies outward and down, so the rested side arm is rolled about 45 deg against the in-hand box and the arc blends that roll (`blendWeaponPose`).

Better melee animation (grab, arc start, put-back) is wanted later, not for v0; the side-arm mechanism itself is issue 26-10-26-07.

Done when each item is measured and either promised in the headers or accepted as an exception.

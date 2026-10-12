# Arm release motion: pair-switch snap and brisk releases

Area: arms/animation, art
Where: src/unbound/animation/human_arm_pose.hpp (`humanArmPoses` pair switch, `settledHoldArms`)

- [ ] (a) The right hand snaps when a pair switch completes above its gun's grip top. Through a pair switch the right hand holds `k_grip` on the un-eased grip; at t == 1 the settled eased target takes over, so wherever the grip weight is below 1 the hand jumps from the grip toward the ready pose in one frame (`ThroughAPairSwitchTheRightHandGripsAtEveryPitch` counts 9 such pair cases at zero motion, pitches -89, -60, 45, 70, 80, 89). Side-arm switches blend to the eased target and are continuous. Blend toward the settled target over the switch's second half.
- [ ] (b) The left hand's steady release moves about 10-15 cm per 2 degrees across the interval edge (heavy chaingun M 21-25, thumper 16-20). It never passes through the gun, but reads quicker than "a few centimetres per step".
- [ ] (c) The right hand's grip release travels from above the head to waist height over the 5-degree band, about 30 cm per 2 degrees on the impaler M. Taste: a wider band for the right hand.

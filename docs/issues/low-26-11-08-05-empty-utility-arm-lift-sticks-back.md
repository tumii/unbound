# The empty utility arm lifts straight back behind the head during a tube put-away

Area: animation
Where: `src/unbound/animation/tube_switch.hpp` `tubeLiftWeight` (the lift now also runs for a tube gun put away from the hand carry); `src/unbound/animation/arm_pose.cpp` `armPose` (the `k_switch_lift` blend of the idle arm)

On the heavy, with the medium tube gun in the hand carry, the large slot selected and then the pistol drawn, the empty utility arm sticks out rigid and horizontal about 1.3 m behind the head from about 20 ms to 100 ms after the switch, its gripper empty, and curls back by 160 ms (`tools/scene_viewer` side camera, heavy `sword,chaingun_s,impaler_m,pistol,mortar,railgun`, `--do switch:2@0,switch:4@300,switch:3@1000`, frames 1020-1100). It adds a long, meaningless line to the silhouette. Not checked: whether the same lift shows on a plain tube put-away from the aim (likely, since the lift weight is shared).

Done when an empty utility arm stays close to the pack during a tube switch's lift, or the developer accepts the pose.

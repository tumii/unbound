# Flag pose: windup read, framing margin, grab-side latch

Area: arms/animation
Where: src/unbound/animation/flag_pose.hpp; unbound/kinematics/flag_standing_pose.hpp; src/unbound/animation/arm_pose.hpp k_flag_swing_side_blend_mm; FlagState, flag pull-in

Flag carry/pull-in pose items in `flag_pose.hpp` and `FlagState`; done when each is fixed or accepted with a comment.
- [ ] (a) First-person flag windup reads as growing patch: In first person the throw windup pullback reads as the patch growing and sliding toward the top-right corner rather than an arm pulling back; a corrected pose would drop the patch slightly instead of enlarging it (taste).
- [ ] (c) Latch the flag grab side (or grabber's yaw) in FlagState so pull-in never changes side: Latch the flag grab side (or the grabber's yaw) in `FlagState` at the grab, so the pull-in never changes side when the puller turns; today a 200 mm blend band keeps it continuous.
- [ ] (d) Carried flag pole reaches the floor: on a carrying heavy seen from behind (model viewer back preset), the pole runs down the back to floor level beside the right leg and covers part of the pack and the auxiliary arm.

# Flag pose: windup read, framing margin, grab-side latch

Area: arms/animation
Where: physics/flag_pose.hpp; flag_pose.hpp; flag_pose_test; k_flag idle keyframe; FlagState, flag pull-in

Flag carry/pull-in pose items in `flag_pose.hpp` and `FlagState`; done when each is fixed or accepted with a comment.
- [ ] (a) First-person flag windup reads as growing patch: In first person the throw windup pullback reads as the patch growing and sliding toward the top-right corner rather than an arm pulling back; a corrected pose would drop the patch slightly instead of enlarging it (taste).
- [ ] (b) Flag framing margin is thin and flips flag_pose_test on tweaks: The flag framing margin for the heavy is 0.031 against the 0.03 floor documented in `flag_pose.hpp`; any proportion or keyframe change flips `flag_pose_test` (`k_flag` idle keyframe at (200,-300,115) Light mm; window about 112-117 mm in up). Widen the margin or derive the keyframe from the constraint.
- [ ] (c) Latch the flag grab side (or grabber's yaw) in FlagState so pull-in never changes side: Latch the flag grab side (or the grabber's yaw) in `FlagState` at the grab, so the pull-in never changes side when the puller turns; today a 200 mm blend band keeps it continuous.
- [ ] (d) Carried flag pole reaches the floor: on a carrying heavy seen from behind (model viewer back preset), the pole runs down the back to floor level beside the right leg and covers part of the pack and the auxiliary arm.

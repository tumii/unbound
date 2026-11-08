# Human-arm leaf headers cite names they cannot reach

Area: animation
Where: `src/unbound/animation/hand_target.hpp`, `steady_hold.hpp`, `sidearm_hand.hpp` (file comments and Doxygen citing `humanArmPoses` / `settledHoldArms`); `hand_target.hpp` `forearmBone` \pre ("as `detail::poseArm`", `torsoSkeletonPose`, `posedSkeleton`); `melee_hand.hpp` `meleeHandPoint` \detail motion paragraph

The leaf headers describe their functions through `humanArmPoses` and `settledHoldArms`, which `human_arm_pose.hpp` declares and includes them, without naming that header; `forearmBone`'s precondition names `detail::poseArm` (`skeleton_pose.hpp`) and two skeleton functions whose headers it does not name; the motion paragraph of `meleeHandPoint` wraps mid-sentence ("unmoved" / "pose;" / ...). All of it moved verbatim from the former single header.

Done when each leaf's file comment names `human_arm_pose.hpp` as where the hold rules live, the cross-references name their headers, and the paragraph wraps as prose (or the include-narrowing follow-up rewrites these blocks).

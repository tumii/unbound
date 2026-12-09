# Doxygen leftovers of the header moves into unbound/

Area: docs
Where: unbound/kinematics/flag_standing_pose.hpp

- [ ] (b) `unbound/kinematics/flag_standing_pose.hpp` also owns `FlagPose`, the pose type of held flags, which its name does not suggest (rename or move). Decided: move `FlagPose` into its own leaf header (e.g. `kinematics/flag_pose_data.hpp`) included from `flag_standing_pose.hpp`.

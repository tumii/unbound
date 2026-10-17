# Doxygen leftovers of the header moves into unbound/

Area: docs
Where: unbound/game/loadout.hpp; unbound/kinematics/flag_standing_pose.hpp

- [ ] (a) `unbound/game/loadout.hpp`: no comment on why its `detail` block sits outside `game`.
- [ ] (b) `unbound/kinematics/flag_standing_pose.hpp` also owns `FlagPose`, the pose type of held flags, which its name does not suggest (rename or move).

# Doxygen leftovers of the header moves into unbound/

Area: docs
Where: unbound/game/loadout.hpp; physics/flag_standing_pose.hpp; docs/GUIDELINES.md

- [ ] (a) `unbound/game/loadout.hpp`: no comment on why its `detail` block sits outside `game`.
- [ ] (b) `physics/flag_standing_pose.hpp` also owns `FlagPose`, the pose type of held flags, which its name does not suggest (rename or move).
- [ ] (c) `docs/GUIDELINES.md:47` still says unit helpers live in `core/units.hpp`; they are in `unbound/common/units.hpp` (developer's file).

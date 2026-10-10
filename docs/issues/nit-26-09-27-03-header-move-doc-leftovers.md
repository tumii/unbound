# Doxygen leftovers of the header moves into unbound/

Area: docs
Where: see the list below

Leftovers of the header moves into `unbound/`:
- The `detail` comments in `src/unbound/animation/arm_pose.hpp:141` and `animation/flag_pose.hpp:83` wrongly say a nested detail "would make detail:: ambiguous"; reword to "the helpers keep their `unbound::detail` names, which headers outside the animation package already use".
- The moved common headers' Doxygen names physics consumers: `unbound/common/weapon/weapon_table.hpp:54,62` (`spawnFiredProjectile`) and `projectile_palette.hpp:10` (`render/visuals.hpp`): a leaf documenting its callers.
- `unbound/common/units.hpp:34` `toNanos(NanosecondI64)` (moved from `core/units.hpp`) has no `@brief` and uses `std::int64_t`; `docs/GUIDELINES.md:47` still says helpers live in `core/units.hpp` (developer's file).
- `unbound/game/loadout.hpp:279`: no comment on why its `detail` block sits outside `game`.
- `unbound/game/arm_test.cc:84`: `WeaponAndGrappleShareTheirOwnDedicatedThirtySecondReload` pins "30 s" in its name.
- `physics/flag_standing_pose.hpp` also owns `FlagPose`, the pose type of held flags, which its name does not suggest; its header comment says it "stays below pose".

Sweep once.

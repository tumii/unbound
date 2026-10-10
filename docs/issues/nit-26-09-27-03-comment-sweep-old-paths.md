# Comments and Doxygen name old physics paths of moved headers

Area: docs
Where: many files (see body)

Comments and Doxygen still name `physics/<header>.hpp` for headers that no longer exist there (`arm_item`, `loadout`, `loadout_stats`, `melee_table`, `projectile_properties`, `shock`, `weapon_rating`, `weapon_table`; the code lives under `unbound/game/` and `unbound/common/`). Find them with `git grep -n -E 'physics/(arm_item|loadout|loadout_stats|melee_table|projectile_properties|shock|weapon_rating|weapon_table)\.hpp'`. Files: `src/unbound/app/{BUILD.bazel,loadout_config.hpp,loadout_config_test.cc,loadout_panel_model.hpp,loadout_panel_model_test.cc,main.cpp,session.hpp,session_test.cc,tutorial_boss_test.cc}`, `src/unbound/config/{game_config.hpp,game_config_fields.cpp}`, `src/unbound/physics/{explosion.hpp,projectile.hpp,state.hpp,weapon_test.cc,world_step.cpp}`, `src/unbound/render/{entity_effects.hpp,hud.cpp,renderer.cpp,view_state.hpp,visuals.hpp}`, `src/unbound/serve/{config_server.hpp,config_server.cpp,config_server_test.cc}`, `tools/scene_viewer/scenes/{shock_lance_a,melee_pitch_a,melee_pitch_b,trace_e_shock_drop}.sh`, `unbound/game/loadout_stats.hpp`.

Also open:
- The `detail` comments in `src/unbound/animation/arm_pose.hpp:141` and `animation/flag_pose.hpp:83` wrongly say a nested detail "would make detail:: ambiguous"; reword to "the helpers keep their `unbound::detail` names, which headers outside the animation package already use".
- The moved common headers' Doxygen names physics consumers: `unbound/common/weapon/weapon_table.hpp:54,62` (`spawnFiredProjectile`) and `projectile_palette.hpp:10` (`render/visuals.hpp`): a leaf documenting its callers.
- `unbound/common/units.hpp:34` `toNanos(NanosecondI64)` (moved from `core/units.hpp`) has no `@brief` and uses `std::int64_t`; `docs/GUIDELINES.md:47` still says helpers live in `core/units.hpp` (developer's file).
- `unbound/game/loadout.hpp:279`: no comment on why its `detail` block sits outside `game`.
- `unbound/game/arm_test.cc:84`: `WeaponAndGrappleShareTheirOwnDedicatedThirtySecondReload` pins "30 s" in its name.
- `physics/flag_standing_pose.hpp` also owns `FlagPose`, the pose type of held flags, which its name does not suggest; its header comment says it "stays below pose".

Sweep once.

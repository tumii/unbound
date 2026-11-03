# Tests that still break on a retune

Area: physics, game, net
Where: tests across `src/unbound/physics`, `unbound/game`, `src/unbound/net`, `src/unbound/server`

- [ ] (a) Doubling `peak_impulse` of every disc, grenade and thumper row in a scratch build failed 13 targets, none of them the decoupled tests: `damage_test`, `weapon_rating_test`, `weapon_ttk_test`, `loadout_stats_test`, `physics_world_test` (`StickyGrenadeKineticPayloadHalvesDamageAndPushesHarderThanExplosive`), `flag_step_test` (`ADiscOneMetreBesideAPlantedFlagHopsItLowerThanItsPole`), `projectile_test`, `weapon_ttk_sim_test`, `explosion_test`, `force_damage_smoke_test`, `kernel_identity_test`, `client_actions_smoke_test`, `game_host_test`. Some pin legitimate outputs (the kernel hash, the rating); sort which are behaviour and which are tuning.
- [ ] (b) `flag_step.hpp` promises that a push of exactly the threshold leaves a planted flag in place, and no test checks it since the exact-threshold cases went: a test that builds an exactly-T push without table values.

Done when each item is sorted or tested.

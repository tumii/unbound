# Tests that still break on a retune

Area: physics, game, net
Where: tests across `src/unbound/physics`, `unbound/game`, `src/unbound/net`, `src/unbound/server`

- [ ] (a) Doubling `peak_impulse` of every disc, grenade and thumper row in a scratch build failed 13 targets, none of them the decoupled tests: `damage_test`, `weapon_rating_test`, `weapon_ttk_test`, `loadout_stats_test`, `physics_world_test` (`StickyGrenadeKineticPayloadHalvesDamageAndPushesHarderThanExplosive`), `projectile_test`, `weapon_ttk_sim_test`, `explosion_test`, `force_damage_smoke_test`, `kernel_identity_test`, `client_actions_smoke_test`, `game_host_test`. Some pin legitimate outputs (the kernel hash, the rating); sort which are behaviour and which are tuning.

Done when the list is sorted into behaviour and tuning, and the tuning pins are relations.

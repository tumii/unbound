# Complete stepWorld and projectile-resolution Doxygen

Area: docs
Where: `PlayerState::timestamp`, `stepWorld` header, src/unbound/physics/world_step.cpp; spawnFiredProjectile, stepWorld; world_state.hpp:stepWorld; stepMine, stepWorld (src/unbound/physics/world_state.hpp); resolveProjectileCollisions; checked...

Done when the stepWorld header and neighbouring physics docs state each point below.

- [ ] (a) Neither `PlayerState::timestamp` nor `stepWorld`'s header says that the sim re-stamps every agent's timestamp to the world tick (only `world_step.cpp` does; pinned by `AgentTimestampIsSlavedToTheWorldTick` and `FutureAgentTimestampIsSlavedToTheWorldTick`). Add a sentence to both.
- [ ] (b) `ProjectileState::owner_team` is stamped at spawn; `spawnFiredProjectile`/`stepWorld` don't state the stamping at function level. Document it.
- [ ] (c) The `stepWorld` doc does not say where `resolveProjectileFlagHits` and `applyFlagHits` run in the tick (a round that hits a free flag lingers one tick past its terrain-hit equivalent before the prune). Document the order.
- [ ] (d) stepMine's "ties toward the lower agent index" is unobservable through `DeployableState`, so untestable (drop the claim or expose it). `stepWorld`'s `\detail` in `physics/world_state.hpp` never says it steps mines and protectors. Replays containing mines diverge across the nearest-surface change (accepted; fixtures have none).
- [ ] (e) `resolveProjectileCollisions` says a mine's proximity is gated on motion but no mine projectile reaches it; `checkedPayload`'s Doxygen puts its throw under `\pre`; the scene trace prints body `mine` for a thrown mine. Fix the wording/trace.

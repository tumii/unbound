# Complete stepMine, stepWorld and projectile-resolution Doxygen

Area: docs
Where: stepMine, stepWorld (src/unbound/physics/world_state.hpp); resolveProjectileCollisions; checkedPayload; scene trace

Done when the stepWorld header and neighbouring physics docs state each point below.

- [ ] (d) stepMine's "ties toward the lower agent index" is unobservable through `DeployableState`, so untestable (drop the claim or expose it). `stepWorld`'s `\detail` in `physics/world_state.hpp` never says it steps mines and protectors. Replays containing mines diverge across the nearest-surface change (accepted; fixtures have none).
- [ ] (e) `resolveProjectileCollisions` says a mine's proximity is gated on motion but no mine projectile reaches it; `checkedPayload`'s Doxygen puts its throw under `\pre`; the scene trace prints body `mine` for a thrown mine. Fix the wording/trace.

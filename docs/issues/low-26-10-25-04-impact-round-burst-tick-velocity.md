# A bursting impact round shows a large upward velocity on its burst tick

Area: weapons
Where: applyExplosionForce projectile loop (src/unbound/physics/explosion.cpp)

Seen by the tester while writing rubber round tests: an impact round on its burst tick carries about 483 m/s upward `velocity.z` in `next.projectiles`, with or without a rubber patch. Not reproduced by the reviewer. Likely cause: the despawning round is still `k_free` and unarmed when its own blast runs the projectile loop of `applyExplosionForce`, so it pushes itself. Nothing documents a bursting round's velocity. Done when the cause is confirmed and either the round is skipped by its own blast or the behaviour is documented as harmless (and nothing downstream reads it: trails, remote reconstruction, replays).

# A client-rebuilt flag round's origin is its mid-flight position, not the throw point

Area: client, simulation
Where: `src/unbound/client/game_client.cpp` `rebuildMissingFlagProjectiles` (calls `flagProjectileFromState`); `unbound/state/projectile.hpp` `ProjectileSpawn::origin` documents the exception

When a snapshot leaves out a flying flag's projectile, the client rebuilds the round from the flag's state at the rebuild tick: `spawn.origin` becomes the flag's mid-flight position and `spawn_timestamp` the rebuild tick, not the throw. The field doc names the case but not which tick the rebuild runs on (a test measured it about 3 predicted ticks after the snapshot tick), so `remote_thrown_flag_test` checks a band instead of a point.
A reader of `origin` (overview beams, 3D beam origin) that trusts it for thrown flags is wrong on clients after a rebuild.
Done when a rebuilt flag round carries the throw point (or readers do not rely on it for flags), and the doc names the rebuild tick.

Decided (plan-sized): carry the throw point and throw tick in `FlagState` (wire change), so the rebuild restores them.

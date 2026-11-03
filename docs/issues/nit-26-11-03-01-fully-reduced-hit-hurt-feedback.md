# A fully reduced hit flashes the hurt ring with a stale direction

Area: render, client
Where: `src/unbound/physics/physics_world.cpp` `applyDamage`, `src/unbound/client/game_client.cpp` `foldAuthoritativeChanges`, `src/unbound/render/hud.cpp`

A hit the reduction eats whole moves `last_damage` with no `DamageEvent` and no `damage_yaw`. Read from the code, not seen: the host's hurt ring reads `last_damage` and flashes for a hit that removed nothing, pointing at the last real hit's yaw; a joined client counts it as an unpredicted hit and derives the yaw from lost velocity, so the two differ. No sim effect, and it needs a very slow round on an empty shield. Moving `last_damage` is the intended rule, since shield regen waits.

Done when such a hit shows no hurt ring, or `game_client.hpp`'s accepted approximations name it.

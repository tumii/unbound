# Flag physics header docs and include hygiene

Area: docs
Where: game_server.hpp, serialization.hpp:deserializeWorldState; unbound/game/flag.hpp flagThrowSpeed; unbound/game/flag.hpp; PlayerState::position; src/unbound/physics/projectile.hpp; flying-flag sepa...

Done when the flag headers state each point below and flag.hpp is dependency-light.

- [ ] (a) `game_server.hpp` does not state the capture-to-score rule; `deserializeWorldState` in `serialization.hpp` does not list the flag rejections. Fix the two docs.
- [ ] (b) `flagThrowSpeed()` makes the data leaf `unbound/game/flag.hpp` include `weapon_table.hpp` / `projectiles.hpp`. Move the function out of the data leaf so the leaf stays dependency-light.
- [ ] (c) A settled agent's `PlayerState::position` is at the terrain's z, while `flag.hpp` speaks of the capsule centre. The grounded-height convention is documented nowhere. Document it on `PlayerState::position` and align the `flag.hpp` wording.
- [ ] (d) `projectile.hpp` forward-declares `FlagState` for the `std::span` default (include-cycle risk); the flying-flag separation test pins "within 3 ticks".

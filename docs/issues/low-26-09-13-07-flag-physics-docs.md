# Flag physics header docs and include hygiene

Area: docs
Where: game_server.hpp, spawn_zone.hpp:MapObjective, serialization.hpp:deserializeWorldState; src/unbound/physics/flag.hpp flagThrowSpeed; src/unbound/physics/flag.hpp; PlayerState::position; src/unbound/physics/projectile.hpp; flying-flag sepa...

Done when the flag headers state each point below and flag.hpp is dependency-light.

- [ ] (a) `game_server.hpp` does not state the capture-to-score rule; the `MapObjective` doc in `spawn_zone.hpp` still says 'nothing reads it yet'; `deserializeWorldState` in `serialization.hpp` does not list the flag rejections. Fix the three docs.
- [ ] (b) `flagThrowSpeed()` makes the data leaf `flag.hpp` include `weapon_table.hpp` / `projectile_properties.hpp`. Move the function out of the data leaf so the leaf stays dependency-light.
- [ ] (c) A settled agent's `PlayerState::position` is at the terrain's z, while `flag.hpp` speaks of the capsule centre. The grounded-height convention is documented nowhere. Document it on `PlayerState::position` and align the `flag.hpp` wording.
- [ ] (d) `projectile.hpp` forward-declares `FlagState` for the `std::span` default (include-cycle risk); the flying-flag separation test pins "within 3 ticks".
- [ ] (e) A push just over the unearth threshold launches the flag at almost zero speed (intended: threshold T = 15 m/s, launch speed a quarter of the excess, so weak blasts only twitch it; a mortar cap is a possible follow-up). Doc gaps: the range consequences (impulse rows exceed T only within ~0.37 m; a disc within ~2.8 m) are not in the Doxygen; `flag_step.hpp` says "below a quarter of its push" (restates the factor k) and "the scaled sum" (ambiguous between the impulse scale and k) and must be reworded; the smoke's hop bound (below the pole height) is not a header promise and should be stated or dropped. Done when the header states T, k and the ranges unambiguously.

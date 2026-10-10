# Jet blast knockback and ground-effect boost

Area: physics
Where: `world/jet_clearance`, jet branch of `step()`; jet branch of `step()` in src/unbound/physics/physics_world.cpp

Two accepted jetpack feature requests, each needing its own design; done when each is implemented with tests or recorded as dropped.
- [ ] (a) Jet blast knockback on other players and objects: The jet exhaust, which now has a clearance cast (`world/jet_clearance`), could push other players/objects it hits. Developer decision: deferred; needs its own plan (force, range, energy accounting, netcode).
- [ ] (b) Jetpack ground-effect boost: Boost the jetpack force when there is ground in the direction of the thrusters. Sketch: in `step()`'s jet branch, cast along the thrust direction (-thrust vector) against terrain and structure faces (`nearestStructureSurface` / the heightfield query the attach indicator uses) up to `k_jet_ground_effect_range` = 3 m; `gain = 1 + (1 - d/range)^2` for `d < range`, else 1; multiply the jet acceleration, not the energy cost. Pure, deterministic, fixed point; two constants, hand-tuned by playtest. Test contract: gain 2 at contact, 1 at >= 3 m, monotone between; terrain skiing byte-unchanged when not jetting.

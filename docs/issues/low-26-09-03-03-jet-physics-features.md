# Jet blast knockback

Area: physics
Where: `world/jet_clearance`, jet branch of `step()` in src/unbound/physics/physics_world.cpp

An accepted jetpack feature request needing its own design; done when it is implemented with tests or recorded as dropped.
- [ ] (a) Jet blast knockback on other players and objects: The jet exhaust, which now has a clearance cast (`world/jet_clearance`), could push other players/objects it hits. Developer decision: deferred; needs its own plan (force, range, energy accounting, netcode).

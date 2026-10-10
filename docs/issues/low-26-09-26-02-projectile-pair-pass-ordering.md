# Projectile pair/flag passes: terrain clamp, ordering, tunnelling

Area: physics
Where: src/unbound/physics/projectile.cpp ~791 resolveProjectileCollisions; stepWorld; projectile pair pass; planted-flag obstacle pass

The projectile pair pass and planted-flag pass should resolve in hit-time order and respect terrain; done when each case is fixed or the limit documented, with tests.
- [ ] (a) Projectile pair push is not checked against terrain: The pair pass's half-overlap push and the agent-pass `k_ball` push are not checked against terrain, because `resolveProjectileCollisions` has no map: a round resting on the ground and hit from above sinks up to a quarter of the pair's combined radius on the first contact tick (ball under mortar 150 -> 81 mm, then 41) and recovers on its next step. Add a ground/structure clamp after the pair pass in `stepWorld`, or pass the map in; the test that pins the current sinking is then updated.
- [ ] (b) Three-body projectile contacts in one tick are approximate: With three-body contacts in one tick, a later pair sweeps the straight line from `prev_position` to wherever an earlier pair left the round. Resolve in time order or document the limit.
- [ ] (c) Planted-flag obstacle pass lets fast rounds tunnel: The planted-flag obstacle pass runs after the agent pass and skips rounds already `should_despawn`, so a fast disc aimed at the pole's foot can explode on the ground behind it, and an agent behind the flag within one tick's segment is hit through it. A heavy, barely bouncy partner (mortar) in a bounce window would also not fully separate from a flying flag. Order the passes by hit time.

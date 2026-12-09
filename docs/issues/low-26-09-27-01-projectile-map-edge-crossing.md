# Projectile map-edge crossing rules and tests

Area: physics
Where: projectile map-edge crossing tick; projectile map-edge contact rule; stepWorld map-edge tests

Map-edge behaviour of projectiles; done when the crossing tick runs the same passes, a genuine contact wins within 2 mm of the edge, and tests fail against the old code.
- [ ] (a) Round crossing the map edge skips proximity, pair and flag passes: On the crossing tick the proximity pass is skipped (a fused bouncy round past its bounce window grazing an agent near the edge does not detonate); a round that hit no agent skips the pair and planted-flag passes (two rounds meeting just inside the edge pass through each other); a round whose stamp is cleared by a crossing-tick agent hit does not tick its countdown or hard fuse that tick (one-tick drift). Run the same passes on the crossing tick.
- [ ] (b) Within 2 mm of the map edge a real contact no longer wins: Within 2 mm of the edge a real ground or wall contact no longer wins: a bouncy round loses its bounce and falls through the terrain outside while fading, a disc flies on instead of exploding, a sticky round does not stick (only near-vertical shots hit it). Rounds past the edge also ignore the ground and fall below the terrain line while fading (the visible case is a downward rail shot). Make a genuine contact win and keep a ground floor outside the edge.
- [ ] (c) Crossing-tick sticky attach is tested at unit level only: the `stepWorld` "crosses an agent, then leaves the map" sticky-attach coverage is unit-level only.

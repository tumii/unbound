# Fix spawnSurfaceHeight for upper layers and partial arcs

Area: maps/world
Where: world/map_data.cpp:spawnSurfaceHeight, app/session.cpp:makeSpawnState; src/unbound/world/map_data.cpp:spawnSurfaceHeight

Make `spawnSurfaceHeight` return the right surface for multi-layer maps and partial arcs; done when each item below is resolved and tested.

- [ ] (a) `spawnSurfaceHeight` takes the max of layer-0 terrain and structure tops, never a higher `MapLayer`, so a spawn or map-select pick can never land on a ceiling ledge or a mountain top. Not blocking: upper layers stay reachable on foot after spawn.
- [ ] (b) `spawnSurfaceHeight`'s `k_arc` case treats an arc as a full ring regardless of its sweep, so a spawn or checkpoint placed beside a partial arc (half-pipe) gets the wrong surface height. Respect the arc's sweep. Done when a test places a spawn off the swept part of an arc and gets terrain height.

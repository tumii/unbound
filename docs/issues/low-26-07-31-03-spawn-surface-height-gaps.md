# Fix spawnSurfaceHeight for upper ledges and partial arcs

Area: maps/world
Where: world/map_data.cpp:spawnSurfaceHeight, app/session.cpp:makeSpawnState; src/unbound/world/map_data.cpp:spawnSurfaceHeight

Make `spawnSurfaceHeight` return the right surface for upper ledges and partial arcs; done when each item below is resolved and tested.

- [ ] (a) A spawn or map-select pick whose column has open layer-0 ground always stands on that ground (or a structure top), never on an upper-layer ledge above it; a buried layer 0 climbs to the top of its solid run. A spawn meant for a ledge over an open floor needs a way to ask for it (a `z_span` that also considers layer tops). Not blocking: upper layers stay reachable on foot after spawn.
- [ ] (b) `spawnSurfaceHeight`'s `k_arc` case treats an arc as a full ring regardless of its sweep, so a spawn or checkpoint placed beside a partial arc (half-pipe) gets the wrong surface height. Respect the arc's sweep. Done when a test places a spawn off the swept part of an arc and gets terrain height.

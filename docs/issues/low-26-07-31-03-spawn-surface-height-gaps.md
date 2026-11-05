# Fix spawnSurfaceHeight for upper ledges and partial arcs

Area: maps/world
Where: world/map_data.cpp:spawnSurfaceHeight, rules/spawn_state.hpp:makeSpawnState; src/unbound/world/map_data.cpp:spawnSurfaceHeight

Make `spawnSurfaceHeight` return the right surface for upper ledges and partial arcs; done when each item below is resolved and tested.

- [ ] (a) Give a spawn zone a way to ask for an upper-layer ledge above an open layer-0 floor (e.g. a `z_span` that also considers layer tops, not only layer-0 ground and structure tops). Done when a spawn zone over an open cave floor can select the slab top above it and a test shows it.
- [ ] (b) `spawnSurfaceHeight`'s `k_arc` case treats an arc as a full ring regardless of its sweep, so a spawn or checkpoint placed beside a partial arc (half-pipe) gets the wrong surface height. Respect the arc's sweep. Done when a test places a spawn off the swept part of an arc and gets terrain height.

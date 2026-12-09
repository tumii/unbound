# Fix spawnSurfaceHeight for upper ledges

Area: maps/world
Where: src/unbound/world/spawn_surface.cpp:spawnSurfaceHeight, rules/spawn_state.hpp:makeSpawnState

Make `spawnSurfaceHeight` return the right surface for upper ledges; done when the item below is resolved and tested.

- [ ] (a) Give a spawn zone a way to ask for an upper-layer ledge above an open layer-0 floor (e.g. a `z_span` that also considers layer tops, not only layer-0 ground and structure tops). Done when a spawn zone over an open cave floor can select the slab top above it and a test shows it. Deferred by the developer.

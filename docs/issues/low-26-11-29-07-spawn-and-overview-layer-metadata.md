# Map metadata for the layer spawns and the overview read

Area: world/maps
Where: `src/unbound/world/top_surface.hpp` (`topSurfaceHeight`), `src/unbound/world/spawn_surface.hpp` (`spawnSurfaceHeight`), `maps/ubd_stalactite_source/gen_stalactite.py` (roof layer)

`bakeMap` accepts only an odd layer count, so a closed cave (floor plus ceiling) needs a roof layer above the ceiling. `topSurfaceHeight` then returns that roof, so the minimap and overview of `ubd_stalactite` show a flat 400 m roof instead of the cave floor. Spawns rely on the implicit rule "layer 0 in cave columns".

Wanted (developer's decision): a map manifest field naming the layer that spawns stand on and the layer the overview/minimap shows, read by both functions.

Done when a map can name those layers in its manifest and `ubd_stalactite`'s overview shows its cave floor.

# Spawn-zone drape takes layer 0's normal whatever the spawn layer

Area: render
Where: `src/unbound/render/spawn_zone_mesh.cpp` (vertex normal, the layer-0 comparison)

The drape compares the spawn surface with layer 0 and takes layer 0's normal. On a map with `spawn_layer` above 0 it falls back to straight up, or takes the wrong layer's normal where heights coincide. No shipped map sets `spawn_layer` above 0, so nothing shows today.

Done when the drape takes the normal of the layer `spawnSurfaceHeight` stood the point on.

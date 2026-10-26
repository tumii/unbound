# A z-span void region near the terrain draws closed, and its walls are not clipped at the terrain

Area: render-3d
Where: `src/unbound/render/terrain_mesh.cpp` (region surface clipping, `emitClippedCell`), `src/unbound/render/region_wall_faces.hpp` / `region_wall_mesh.cpp` (wall extrusion over the full z span); seen on `maps/tutorial_source` (the crater region)

Seen first on a trench void (now gone): a `k_void` `k_z_span` region cutting the terrain drew covered when its top sat just above the terrain (grid and contour lines ran straight across the slot; from inside, a lit surface hid the sky), and drew open with a 40 m top but with the inward walls standing as a panel up to 40 m above open ground; at a low top their tops stood as thin curbs wherever the terrain was lower. The map's only region today is the crater: a void circle of r 15 m at (-254, 224), z 48 m up to 0.5 m above the 130 m rim; its visible opening draws as a jagged heightmap polygon inside the drawn 15 m circle (scene viewer `crater_top`). So the terrain cut depends on the top's height relative to the terrain, and the walls are drawn over the whole z span instead of ending at the surface they cut.

Done when a z-span void region cutting the terrain draws as an open hole whose walls end at the terrain surface, whatever its top height above that surface (the crater at 0.5 m and at 40 m above the rim), with its cut following the region's own boundary, with a mesh test.

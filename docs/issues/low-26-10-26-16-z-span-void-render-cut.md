# A z-span void region near the terrain draws closed, and its walls are not clipped at the terrain

Area: render-3d
Where: `src/unbound/render/terrain_mesh.cpp` (region surface clipping, `emitClippedCell`), `src/unbound/render/region_wall_faces.hpp` / `region_wall_mesh.cpp` (wall extrusion over the full z span); seen on `maps/tutorial_next_source` (trench region)

The `tutorial_next` trench is a `k_void` `k_z_span` region, x 24..58, y -3..3, z -49 up to just above the highest terrain over its footprint (1.383 m). The simulation sees the slot open (the -49 m floor is reached through it). The 3D view draws it covered: from above, terrain grid and contour lines run straight across the slot; from inside the trench, a lit surface hides the sky (scene viewer, free camera at (30, 0, -40) m looking at (50, 0, 0)). With the region's top at 40 m the slot drew open, but the inward walls stood as a 34 m panel up to 40 m above open ground. At 1.383 m their tops still stand as thin curbs wherever the terrain is lower than the top. So the terrain cut seems to depend on the top's height relative to the terrain, and the walls are drawn over the whole z span instead of ending at the surface they cut.

Done when a z-span void region cutting the terrain draws as an open hole whose walls end at the terrain surface, whatever its top height above that surface (the trench at both 1.383 m and 40 m), with a mesh test.

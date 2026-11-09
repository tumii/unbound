# Fix region clipping and polygon fan edge cases

Area: render-3d
Where: regionBoundaryLoop, clipCellAgainstLoop, render/region_wall_mesh.cpp, render/spawn_zone_mesh.cpp; render/terrain_mesh.cpp:emitClippedCell, terrain_mesh_test.cc:shallowGrazeOnOneLatticeEdge

Region footprint clipping and polygon tessellation in render (terrain_mesh, region_wall_mesh, spawn_zone_mesh). Done when each item below is fixed with a test that fails before.

- [ ] (a) [regionBoundaryLoop, clipCellAgainstLoop, render/region_wall_mesh.cpp, render/spawn_zone_mesh.cpp] No map uses a polygon region, so polygon clipping and loop tessellation are covered only by closure/winding unit tests. The centroid-based cap fan in `region_wall_mesh` (top/bottom) and the spawn-zone overlay fill (`spawn_zone_mesh.cpp`) can wind a fan triangle backwards on a concave polygon with a reflex corner; shipped polygon zones are convex. Add a concave polygon test, and fix the fan (e.g. ear clipping) if it fails.
- [ ] (b) [render/terrain_mesh.cpp:emitClippedCell, terrain_mesh_test.cc:shallowGrazeOnOneLatticeEdge] Straddle detection in `emitClippedCell` and its `any_touch` pre-check tests only the 4 lattice corners against `pointInRegionFootprint`, so a small hole whose boundary grazes a cell edge near its midpoint without containing a corner is invisible: the cell renders whole (reproduced by `shallowGrazeOnOneLatticeEdge`). Unreachable for the shipped cave shafts. Fix by testing the cell's edges/interior against the region shape or the tessellated loop segments.

Also visible as dark triangular slivers at the tutorial map's trench rim, where the void polygon's edges and corners cut terrain cells (see issue 26-10-26-16 for the same region's other render defects). The `rabbit_hole` map shows the same signature on all six trench rims: a row of small upright triangles, about one per 1 m cell, along both side rims, where the void polygons have a vertex on every lattice sample, so every boundary edge lies on a lattice line and every corner sample sits exactly on the boundary (scene script `tools/scene_viewer/scenes/map_c_rabbit_hole.sh`, shots `east_mouth_oblique`, `ne_cross_oblique`).

# Fix region clipping and polygon fan edge cases

Area: render-3d
Where: render/region_wall_mesh.cpp, render/spawn_zone_mesh.cpp

Polygon tessellation of region caps and spawn-zone fills in render (region_wall_mesh, spawn_zone_mesh). Done when the item below is fixed with a test that fails before.

- [ ] (a) [render/region_wall_mesh.cpp, render/spawn_zone_mesh.cpp] The centroid-based cap fan in `region_wall_mesh` (top/bottom) and the spawn-zone overlay fill (`spawn_zone_mesh.cpp`) can wind a fan triangle backwards on a concave polygon with a reflex corner; shipped polygon zones are convex. Add a concave polygon test, and fix the fan (e.g. ear clipping) if it fails. Region walls and caps are drawn with back faces culled, so a cap triangle wound backwards now shows as a missing triangle, not a wrongly lit one.

Possibly visible on `rabbit_hole`: two small wall-coloured wedges at the top corners of each tunnel's far portal, seen from inside a trench (`--map ubd_rabbit_hole --camera free --camera-frame world --camera-at 42000,0,3000 --look-at 32000,5000,1000 --at 500`).

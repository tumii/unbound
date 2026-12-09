# Fix region clipping and polygon fan edge cases

Area: render-3d
Where: render/spawn_zone_mesh.cpp

Polygon tessellation of spawn-zone fills in render (spawn_zone_mesh). Done when the item below is fixed with a test that fails before.

- [ ] (a) [render/spawn_zone_mesh.cpp] The spawn-zone overlay fill subdivides centroid -> boundary in radial rings, which assumes a footprint star-shaped from its centroid; on a concave polygon zone with a reflex corner a fan triangle can wind backwards. Shipped polygon zones are convex. Region caps (region_wall_faces) already ear-clip such a polygon; the fill needs its own tessellation (it is an always-on-top overlay).

Possibly visible on `rabbit_hole`: two small wall-coloured wedges at the top corners of each tunnel's far portal, seen from inside a trench (`--map ubd_rabbit_hole --camera free --camera-frame world --camera-at 42000,0,3000 --look-at 32000,5000,1000 --at 500`).

# Fix region clipping and polygon fan edge cases

Area: render-3d
Where: render/spawn_zone_mesh.cpp

Polygon tessellation of spawn-zone fills in render (spawn_zone_mesh). Done when the item below is fixed with a test that fails before.

- [ ] (a) [render/spawn_zone_mesh.cpp] The spawn-zone overlay fill subdivides centroid -> boundary in radial rings, which assumes a footprint star-shaped from its centroid; on a concave polygon zone with a reflex corner a fan triangle can wind backwards. Shipped polygon zones are convex. Region caps (region_wall_faces) already ear-clip such a polygon; the fill needs its own tessellation (it is an always-on-top overlay).

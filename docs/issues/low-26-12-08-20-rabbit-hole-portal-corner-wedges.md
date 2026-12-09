# Rabbit Hole: wall-coloured wedges at a tunnel portal's top corners

Area: maps/rabbit_hole, render-3d
Where: maps/ubd_rabbit_hole_source/gen_rabbit_hole.py `regions()`; src/unbound/render/region_wall_faces.cpp

Seen from inside a trench, two small wall-coloured wedges may show at the top corners of each tunnel's far portal (`--map ubd_rabbit_hole --camera free --camera-frame world --camera-at 42000,0,3000 --look-at 32000,5000,1000 --at 500`).
Unconfirmed since region caps are ear-clipped: re-shoot that view first. If the wedges are gone, delete this issue; if they remain, find whether the region walls, the caps or the map's region polygons draw them.
Done when the view shows no wedge at the portal corners.

# Structure shading leftovers seen on the roundness stills

Area: render-3d, maps
Where: `src/unbound/render/structure_mesh.hpp` (`buildStructureMesh`)

Seen by the art critic on `generated/sv/structure-roundness/{before,after}/`. Done when each is fixed or judged invisible in play.

- [ ] (a) Flat shading still shows narrow even steps on the lit side of the 3 m sphere on `drop` (`after/drop_sphere/shaded/100.png`, upper right); smooth normals on curved structures are out of the segment rule's scope.
- [ ] (b) The central meridian grid line wobbles slightly near the poles of the `drop` sphere (`after/drop_sphere`, `after/x_sphere_below`); the same on main.
- [ ] (c) Grid-line moiré on the far curved ramp inside the skatepark pipe (`after/skatepark_arc_in/shaded/100.png`, centre); the same on main.

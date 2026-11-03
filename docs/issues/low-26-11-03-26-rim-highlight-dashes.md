# Pipe rim highlight lines break into dashes

Area: render
Where: `src/unbound/render/structure_mesh.cpp` (the per-face crease-edge distance); `src/unbound/render/shaders/structure.frag` (crease-edge outline)

The thin light lines along a pipe's lip break into dashes along a gently curving rim instead of drawing as one continuous line; seen on `pipe_park` in `bend_a_facets.sh` `u_outer_40` (y 370-390) and far along the straights. It shows before and after the arc-length bend steps. Rim lines are skiing landmarks, so a broken line reads as an artefact.

Done when the lip outline draws continuously along straights and bends at 10, 20 and 40 m.

# The bowl's apex cell shows a hatched grid patch

Area: render
Where: `src/unbound/render/structure_mesh.cpp` (`grid`, the bowl branch); `src/unbound/render/shaders/structure.frag` (the 1 m grid)

On `pipe_park`, the revolution cell of a bowl's outer wall that straddles the centre line (phi = h) draws as a rectangle of tightly packed vertical and diagonal grid lines; the grid lines entering it bend sharply at its edges. At 10 m it reads as a hatched rectangle, at 20 m as a lighter square on the bowl's back. Shots: `tools/scene_viewer/scenes/bend_a_facets.sh`, `bowl_behind_10` (x 585-690, y 395-495) and `bowl_behind_20`. With the old 15° steps the same spot showed a single kinked seam: the bowl's grid coordinate is nonlinear in phi and the vertex interpolation across the centre-line cell does not follow it; the finer arc-length step turned the kink into a visible patch.

Done when the grid crosses the bowl's centre line at its neighbours' spacing and direction in `bowl_behind_10` and `bowl_behind_20`, and stays still under a moving camera.

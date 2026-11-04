# Terrain clip tests disagree on what a degenerate triangle is

Area: render
Where: `src/unbound/render/terrain_mesh_test.cc` (`ClippedLayersEmitNoDegenerateTriangles`, `smallestTriangleArea2`); `src/unbound/render/terrain_mesh.hpp` (region surface clipping)

Region clipping may emit near-corner sliver triangles (a chord passing under a millimetre from a cell corner gives a twice-area of about 0.55 mm^2 in the rotated sparse-polygon fixture). `ClippedLayersEmitNoDegenerateTriangles` requires twice-area above 1 mm^2, the sparse-polygon tests only above 0, and the comment in `smallestTriangleArea2` says the contract allows sub-mm^2 slivers, which the header does not say. Also untested: a polygon edge lying exactly on a grid line (it counts as crossing).

Done when the header states what clipping may emit (or forbids slivers) and both tests use one threshold.

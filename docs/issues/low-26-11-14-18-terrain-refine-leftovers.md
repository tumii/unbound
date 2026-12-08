# Terrain refinement leftovers

Area: world, maps, render-3d
Where: `src/unbound/render/shaders/terrain.frag`, `maps/ubd_tutorial_source/gen_tutorial.py`, `maps/ubd_rabbit_hole_source/`, `src/unbound/render/view_cameras.hpp`

Found by the tester, the coder and the art critic on the refined single-layer maps (`generated/sv/terrain-refine-single-layer/`). Done when each item is fixed or decided.

- [ ] (c) Pre-existing: on `ubdev_rolling_hills`, dark slabs and a dark triangle with purple outlines hang across the sky seen from 4 m above the spawn looking back (`before/rh_back`, `after2/rh_back`); likely structures seen edge-on.
- [ ] (d) Pre-existing: the 2 m contour lines pack into dense shimmering stripes on katabatic_t2's distant mountains (`after/katabatic_t2_side_1080`).
- [ ] (e) The tutorial stays at 2 m cells: with `"refine": 2` (in `gen_tutorial.py` and `tutorial.json`) `terrain_shipped_faces_test` fails with "layer 0 cell 265,220: a visible face at 1000.13 mm is not drawn" (a layer-0 face the simulation treats as a boundary is dropped from the mesh), and `tutorial_map_test` `TheVolcanoFallsSteeplyFromItsRimThenEasesOut` fails (one 2 m step -6.21 m against -6.0; its bound is owed a restatement when the tutorial is refined).
- [ ] (f) rabbit_hole stays at 1 m cells: at a V-shaped crease where layers meet (the cavern rim), `limitedCubic`'s zero tangent at an extremum lowers the in-between refined samples (up to 477 mm on layer 1 at (-10.5, -4.5) m against the bilinear value); the rim crosses the grid at an angle, so it draws as a 1 m zigzag on the rim and wall foot (`generated/sv/terrain-refine-multi-addendum/after2/rh_portal_ribs`). Refining such maps needs a crease-preserving rule.
- [ ] (g) Decide: the first-person camera stays inside the terrain where the body axis at eye height is itself inside the volume (`render/view_cameras.hpp` `firstPersonCameraPositionMm` returns the pivot); on rabbit_hole most eye-in-rock poses keep the camera inside.
- [ ] (h) rabbit_hole's 45-degree outer border slope packs the 2 m contour lines into dense stripes all round the horizon, in every view toward the border and on the faded snow close up (`generated/sv/rabbit-hole-iteration-3/rim_from_centre_n`, `snow_close_south`).

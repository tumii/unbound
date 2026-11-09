# Terrain clip: Doxygen and test leftovers

Area: render-3d
Where: render/region_wall_faces.cpp, render/region_wall_mesh.hpp, render/terrain_mesh.cpp (LayerClip, emitClippedCell, cell marking), render/terrain_mesh.hpp, render/terrain_clip_test.cc, render/terrain_mesh_test.cc

Review leftovers of the exact terrain clip; none changes what is drawn. Done when each item is resolved.

- [ ] (a) `terrain_clip_test.cc` asserts that every turning loop vertex strictly inside a drawing cell is a mesh vertex; `buildTerrainChunks` does not promise it, and a sliver piece below the 1 mm² threshold can drop it. State the promise with its exception in the header, or drop the check.
- [ ] (b) `LoopWithAZeroSpanStretch` skips the area relation on layer 2; it can be checked per drawing cell (cell area minus the clip polygons' part inside the cell).
- [ ] (c) The comment above `ShaftClipDropsNoAreaFromEitherClippedLayer` in `terrain_mesh_test.cc` says `emitClippedCell` subdivides; it no longer does.
- [ ] (d) `LayerClip::region` is written and never read; the `loop` field comment says "empty if unresolvable" but no empty loop is stored.
- [ ] (e) The header's "no loop segment comes within 0.1 mm" is a box margin per axis in the code (up to 0.141 mm at a corner), and such a cell draws on copied, not shared, vertices; reword.
- [ ] (f) The header's older sections (normals passed through as stored, two triangles per cell) do not hold for clipped cells; `emitClippedCell` has no `\pre` that `segs` indexes into `clips`.
- [ ] (g) `region_wall_faces.cpp` `emitCap` and `region_wall_mesh.hpp` call the concave cap-fan gap "the same known gap as polygon clipping end-to-end"; polygon clipping is exact now, so the comparison is stale (the link to 26-08-03-00 stays).

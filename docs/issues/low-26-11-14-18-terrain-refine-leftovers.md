# Terrain refinement leftovers

Area: world, maps, render-3d
Where: `src/unbound/world/refined_maps_test.cc`, `maps/tools/editor/model.js`, `src/unbound/render/shaders/terrain.frag`

Found by the tester, the coder and the art critic on the refined single-layer maps (`generated/sv/terrain-refine-single-layer/`). Done when each item is fixed or decided.

- [ ] (a) Untested: on the nine shipped refined maps, every authored grid point keeps the height its 16-bit source decodes to. The source folders are not reachable from a test target; `//maps` would need public filegroups `<map>_source` (glob of the folder) for a test to compare the `.fpsmap` against `parseManifest` + `loadHeightmapPng`.
- [ ] (b) The map editor's rescale/resize can set `cell_size_mm` to a value that is not a multiple of a kept `refine`; the bake then fails with "bake: cell_size_mm must be a multiple of refine", and the editor does not warn.
- [ ] (c) Pre-existing: on `rolling_hills_1600x1600`, dark slabs and a dark triangle with purple outlines hang across the sky seen from 4 m above the spawn looking back (`before/rh_back`, `after2/rh_back`); likely structures seen edge-on.
- [ ] (d) Pre-existing: the 2 m contour lines pack into dense shimmering stripes on katabatic_t2's distant mountains (`after/katabatic_t2_side_1080`).

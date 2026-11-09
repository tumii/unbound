# A layer-gap region with a zero-height span anywhere on its boundary draws nothing

Area: world, render
Where: `src/unbound/world/volume_sample.cpp` `resolveRegionSpan` (`valid = z0 < z1`) and `regionBoundaryLoop` (empty on any invalid vertex); `src/unbound/render/terrain_mesh.cpp` `buildLayerClips` and the region wall meshes skip an empty loop

A `k_void`, `k_layer_gap` region whose boundary touches a place where its two layers coincide (a trench that runs out onto a hillside: the wall height falls to zero at the mouth) resolves no boundary loop, so the renderer cuts no hole in either layer and draws no wall: the region is invisible while the sim carves it. Maps work around it by raising the upper layer one quantum at the zero-span vertices and putting a vertex on every grid sample of the other edges (straight edges are not resampled, ISSUE 26-08-03-04).

Done when a layer-gap region whose span falls to zero on part of its boundary renders its hole and its walls (zero-height there), with a test on the boundary loop and a scene viewer shot.

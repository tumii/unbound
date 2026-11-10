# A slab of no thickness shows the ground's underside from below

Area: render
Where: `src/unbound/render/terrain_renderer.cpp` (the pass of biased ground layers above 0, drawn from both sides), `src/unbound/render/terrain_mesh.cpp` (the hidden-face rule)

Where a ceiling layer and the ground layer above it coincide exactly (a slab of no thickness; on rabbit_hole 24 triangles on layer 1, on the cavern's rim, and 34 on layer 2, six of them at the trench mouth corners), the ceiling now loses the depth tie, so from below the ground layer's underside shows in the ground's colours instead of the ceiling's. The mesh rule drops such a slab where it can tell. Its hill is a bounded pair and these triangles remain; if any is visible from below, split the ground pass by facing (a fifth pipeline that culls the ground layers' undersides). Done when no coincident slab shows the ground's colours from below on a shipped map.

Near a void z-span cut the same slab follows another rule: span-touched and `carve_near` cells use the fallback hidden-face rule, which draws layer 0 outside the cut, while the group rule away from the region draws neither layer, so the slab's surface appears only around the pit (`void_span_render_test.cc` asserts only that nothing is drawn in the cut).

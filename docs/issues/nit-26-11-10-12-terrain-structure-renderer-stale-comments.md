# Terrain and structure renderer comments describe the old pipeline set

Area: render
Where: `src/unbound/render/terrain_renderer.hpp` (opening comment), `src/unbound/render/terrain_renderer.cpp` (the biased pipeline's comment), `src/unbound/render/structure_renderer.cpp` (the structure pipeline's "Cull NONE" comment)

The terrain renderer's opening comment says it owns "the terrain graphics pipeline" (there are four). The biased pipeline's comment calls it the "second" pipeline (the wall pipeline is now created before it) and says "layer>0 chunks draw through this one" (ceilings draw through their own pipeline with the opposite bias). The structure renderer's "Cull NONE" comment says "this phase", which reads as history. Done when the three comments describe the pipelines as they are.

# Touching layer-gap voids push a body back from their shared edge

Area: world, physics
Where: `src/unbound/world/volume_sample.cpp` `nearestBoundaries` (the void axis-outside skip)

Done when a body crossing the shared edge of two `k_layer_gap` voids with overlapping spans moves across without a push back, or a map loader check rejects such a pair.

- [ ] A void yields no contact for a body whose axis is outside it, and `k_layer_gap` voids skip the rock test (`voidWallActsOn`). A body inside void A near an edge it shares with void B therefore gets only A's push, up to one radius back into A, until its axis crosses into B: an invisible wall. No shipped map was found with such a pair (map generators checked for rabbit_hole, cave, cave_stress, testbed and skatepark; overlaps not computed for every map). Untested; found in review.

Decided: option (1): a map-loader check rejects two touching `k_layer_gap` voids with overlapping spans.

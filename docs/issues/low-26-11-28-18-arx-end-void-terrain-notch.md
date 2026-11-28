# Arx Novena TA: terrain notch beyond the aqueduct end blocks

Area: maps
Where: `maps/arx_novena_ta_source/arx_novena_ta.json` (the void `z_span` regions at the aqueduct's N and S ends, N manifest x 37516..40000 from z 64.17 m up); `src/unbound/world/arx_novena_ta_test.cc` `AqueductEndsRunIntoTheHill`

- [ ] (a) The end void region cuts the terrain inside the end block's footprint, so the hill just past each block's far face slopes down into the cut: at the N end a sharp notch of two sunlit facets with a dark dip (world about x -40 m, y -409.6 m, seen from above), at the S end a thin lit strip along the block's edge.
Done when the hill runs up to each end block's far face with no dip (the void ends at the block's trough-side face or is removed).

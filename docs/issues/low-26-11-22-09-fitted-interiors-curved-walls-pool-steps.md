# Fitted classic interiors: curved walls and off-frame sloped facets stay 2 m steps

Area: maps (classic import)
Where: `maps/tools/interior_fit.py` (`fit_pieces` without `slab_pool`, the 2 m pool; `_extract_round`)

The T1/T2 converters lay facet slabs instead of the pool (`t1_scarabrae` and `t2_riverdance` are regenerated with them); the other eight T1/T2 sources are still checked in with the 2 m pool, and TA (`mesh_fit.py`) still pools.

Regions the fitter cannot match with one primitive fall to the 2 m pool and read as voxel stairs. On `t2_katabatic` the bunker `sbunk2` (345 pieces per copy, about 44k of its 140k shell cells pooled, 39k of them in the curved building) keeps a toothed rim and a crenellated band of teeth. Its walls are partial vertical arcs, 50 to 90 % of a disc, which round extraction does not take. Its 48° rim facets (azimuths 65.8, 114.2, 180, 245.8, 294.2) are not tangent to one cone and never get a region of their own, because the cuts run in the building's box frame. The engine has no upright partial arc (an `arc` axis is horizontal and cannot be tilted; a `bend` has a round cross-section), so without a C++ change the route is a facet-driven pass: each exposed source plane and its slab of cells become a yawed or tilted wedge or box before the top-down fit. TA buildings (`mesh_fit.py`) need the same pass.

Done when the Katabatic bunker rim and walls read as straight or sloped faces with no stair teeth (P-MAP-80 step 4), within the map's count bound.

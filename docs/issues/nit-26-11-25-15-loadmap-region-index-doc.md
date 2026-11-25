# loadMap does not say whether the region index comes back built

Area: world
Where: src/unbound/world/map_data.hpp loadMap

The `loadMap` Doxygen does not say whether the returned map's region index is populated; only the field comment says it is empty until `buildRegionIndex` runs, while `topSurfaceHeight` has a `\pre` that it has run. A caller passing a freshly loaded map to `topSurfaceHeight` breaks that precondition with no warning in the `loadMap` doc (the katabatic_ta carve test builds the index on a copy). Done when the `loadMap` doc states the index state (or `loadMap` builds it).

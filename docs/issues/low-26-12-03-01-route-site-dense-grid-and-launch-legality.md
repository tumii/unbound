# Route site: launch bounds and legality untested, dense grid duplicates legalSpawnGrid

Area: tools
Where: `tools/route_search/route_site.hpp` (`legalSpawnGridDense`, `spawnLaunches`), `tools/route_search/route_site.cpp`, `tools/route_search/route_search.cpp` (`legalSpawnGrid`)

- No test checks that every launch spawn, `first` and `second` lies inside `effectivePlayBounds(map)`, or that each launch spawn is a `legalSpawnGridDense` point accepted by `spawnPickAllowed`. Gates outside the bounds are tested.
- `legalSpawnGridDense` has no test, including its promise to be `legalSpawnGrid(k_high)`'s points before the 20 % cut, in the same order.
- That promise rests on a copy of `legalSpawnGrid`'s zone, bounding-box and grid code (about 40 lines, with its own `k_cells = 8` beside `route_search.cpp`'s `k_high_grid_cells`), so the two can drift apart unnoticed.
- `spawnLaunches` declares `\pre routeStands(map, team) has a value`, but never reads the stands.

Done when one grid routine serves both functions (or a test pins the superset-and-order promise), a test pins the bounds and legality of launches, and `spawnLaunches`' `\pre` states only what it needs.

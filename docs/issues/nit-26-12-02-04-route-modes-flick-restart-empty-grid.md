# Route modes: flick restart and empty-grid skip unpinned

Area: tools
Where: `src/unbound/route/route_follow.hpp` (`followRoute` steps (1) and (7), `FollowerState`), `tools/route_search/route_search.hpp` (`searchRouteVariants`)

`followRoute` can set `jump_pending` in step (1) while a flick runs (a leg advances mid-flick onto a leg with a jump); step (7)'s gate does not check `flick_tick == -1`, so a grounded runner would restart the flick at tick 0. Unlikely in practice (the runner is airborne after the jump tick), but the contract does not say what happens. `searchRouteVariants` promises "pairs whose grid has an empty legalSpawnGrid are skipped"; the code does skip them, but no test pins it, because no fixture map has an empty even grid beside a non-empty high grid.

Done when the Doxygen states the mid-flick case (restart, or wait until the flick ends) and a test pins it, and a fixture with one empty grid pins the skip.

# Route search: spawn-grid stderr and Doxygen nits

Area: tools
Where: `tools/route_search/route_search_main.cpp` (stderr summary), `tools/route_search/route_search.hpp` (`seedRoutes` `\brief`, `searchRoute` `\detail`, `legalSpawnGrid`)

The stderr summary names the winning grid but its seed tiers and rollouts are sums over all grids, which reads as the winner's own. Two Doxygen paragraphs are broken mid-sentence (`seedRoutes` `\brief` after "lateral", a lone "/// out" in `searchRoute`). `legalSpawnGrid` says "rounded to whole mm" without the tie direction (`llround`, half away from zero).

Done when the stderr wording says the counts are sums (or prints per grid), the two paragraphs read whole, and the rounding names its tie rule.

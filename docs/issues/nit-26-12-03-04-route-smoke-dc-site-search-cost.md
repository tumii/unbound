# Route smoke: the dangerous_crossing site case runs a 32 s search it does not need

Area: tools
Where: `tools/route_search/route_search_smoke_test.cc` (`RouteSearchSmoke.DangerousCrossingSiteSeedsApproachThroughAGate`)

The case runs a full `searchRoute` on dangerous_crossing_t2 (about 32 s) but asserts only `rollouts > 0` and that the result is no worse than its best seed, which the flat-course unit tests already pin. Its gate check runs on `siteSeeds` alone and holds by construction.

Done when the case keeps the real-map facts (site seeds non-empty, valid, legal, inside the bounds, approaching through a gate) without the search.

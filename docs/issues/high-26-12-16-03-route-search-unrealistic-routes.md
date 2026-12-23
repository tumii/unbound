# Route search finds routes that do not resemble real play

Area: tools
Where: `tools/route_search`, `routes/`, `tools/scene_replay` route smoke test

Searched routes are open-loop control sequences tuned to the exact movement of the build they were searched on; any movement change (a body keeping its whole move on a structure top, exact contacts with structures: the `raindance_t1` runner still grabs at 28 s but no longer gets home) invalidates them, and the routes do not resemble routes a player would ski. All three cases of the route smoke test (`katabatic_ta`, `raindance_t1`, `dangerous_crossing_t2`) are disabled until route finding produces robust, realistic routes. Done when route search yields routes that resemble real routes and survive movement tuning, and the disabled route smoke cases are re-enabled on them.
For the rework (`docs/reports/2026-12-22-physics-review.md`, W3): every candidate is replayed from the spawn although most of the run is unchanged; saving the state at each leg start and resuming there would spare about half of the ticks (estimate). The follower can ask for the surface height once per leg. The unmerged branch `route-pass-clusters` changes the same files.

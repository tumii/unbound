# Overlay worker cost: no bench exercises path prediction

Area: perf, app
Where: `tools/bench/scenarios/`, `src/unbound/app/overlay_geometry.cpp` (`agentBeamGeometry`), `src/unbound/app/overlays_worker.hpp`

- (a) No bench scenario has a tracked or lasered agent on the overlays worker, so predicted paths (`AgentPathCache`, rebuilt at 20 Hz) are never exercised: instrumented runs of `skatepark_laser`, `skatepark_knowledge` and `skatepark_firefight` made 0 predictions and built 0 tracked tubes. The path cache's saving is unmeasured. Wanted: a scenario with tracked agents (marker turrets tracking, or knowledge that tracks) and its `overlays.parts` numbers before and after the cache.
- (b) Laser casts are no longer the hotspot: with the exact-shape region index, `overlays.parts` on `skatepark_laser` is about 14 ms mean (was about 42 ms), `knowledge.step` about 0.2 ms. The remaining top symbols are `capsuleBoxOverlap`, `probeVerticalSegVsPolygon`, `arcSectionNearest` and `hypot` (trajectory prediction).

Done when (a) has a scenario with numbers.

The timings above were taken on the older, larger skatepark layout; rebench before comparing.

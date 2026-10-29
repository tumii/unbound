# Overlay worker cost: no bench exercises path prediction; laser casts and tilts dominate

Area: perf, app
Where: `tools/bench/scenarios/`, `src/unbound/app/world_overlays.cpp` (`buildAgentBeams`), `src/unbound/app/overlays_worker.hpp`

- (a) No bench scenario has a tracked or lasered agent on the overlays worker, so predicted paths (`AgentPathCache`, rebuilt at 20 Hz) are never exercised: instrumented runs of `skatepark_laser`, `skatepark_knowledge` and `skatepark_firefight` made 0 predictions and built 0 tracked tubes. The path cache's saving is unmeasured. Wanted: a scenario with tracked agents (marker turrets tracking, or knowledge that tracks) and its `overlays.parts` numbers before and after the cache.
- (b) On `skatepark_laser`, about 21 ms of each `overlays.parts` frame is other agents' wrist-laser casts (`buildAgentBeams` plus the turret beams) and about 25 ms `overlays.tilts` (ballistic tilts); those are the measured hotspots. Making `clearanceAlong` skip clear squares and far structures (same hits) left `overlays.parts` flat (about 37 ms mean on a quiet machine) while `knowledge.step` fell 5-6 %, so the beams' cost is not in the solid march: profile `overlays.parts` before optimizing it.

Done when (a) has a scenario with numbers and (b) is either cut or accepted with numbers.

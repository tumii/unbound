# Laser previews and ballistic tilt cost ~140 ms per frame with many lasers

Area: app, performance
Where: `app/preview_overlays.cpp` (`PreviewOverlayCache::update`: `castMarkerLaser` per lasered agent, 2 s `predictTrajectory` per tracked enemy), `app/ballistic_tilt.cpp` (`BallisticTiltCache`), `world/volume_sample.cpp` (`pointInPlanShape`, `structureContainsPoint`), `clearanceAlong`

The bench (`tools/bench/scenarios/skatepark_laser.sh`, 16 agents, 10 lasers) measures the main thread at 142 ms mean per frame (p99 191 ms): `main.previews` 75 ms, `main.ballistic_tilt` 62 ms. Callgrind of the same run puts `pointInPlanShape` (32 %), `structureContainsPoint` (13 %) and libm (~30 %) on top: every laser and trajectory march samples the volume per step. This is the wrist-laser frame drop players see. Done when the laser scenario's main-thread p99 stays under the 16.7 ms frame budget (`compare.py` against the baseline shows no REGRESSED `main.previews`/`main.ballistic_tilt` row), e.g. by casting once per tick instead of per frame, a coarser march with refinement, or a broad phase for the volume queries.

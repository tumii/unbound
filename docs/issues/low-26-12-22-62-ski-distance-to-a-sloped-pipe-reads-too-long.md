# Ski distance to a sloped pipe reads too long

Area: physics
Where: `src/unbound/physics/ski_field.cpp` `skiSurfaceWithin`; `src/unbound/physics/collision.cpp` `capsuleArcOverlap`

For an arc with `slope != 0`, `capsuleArcOverlap` divides the penetration by k = sqrt(1 + slope² n_z²). `skiSurfaceWithin` inflates the body by its range and subtracts that penetration from the range, so a gap g reads as range * (1 - 1/k) + g / k: too long, and longer the longer the range.
From the formula, not measured in play: at slope 0.375 up to 32 mm too much at the ski range of 500 mm, so the ski layer holds a body up to about that much closer to such a pipe; up to about 127 mm at the approach field's 2 m.
Maps with sloped arcs: `ubd_skatepark` (8, slope to 0.375), `ubdev_pipe_park` (1, 0.333), `ta_arx_novena` (14, 0.152), `ubd_tutorial` (15, 0.092), `arx_novena_ta` (6, 0.063).
A fix changes results (kernel hash) and makes the exception for sloped arcs in `skiApproachIsIdle` (`SkiSurface::distance_exact`) unnecessary; `NotIdleOverASlopedArcWhereTheFieldStillTurnsTheVelocity` (`ski_approach_test.cc`) and the `distance_exact` tests then change.
Done when the distance to a sloped arc is the same at every range and equals the gap, as a test.

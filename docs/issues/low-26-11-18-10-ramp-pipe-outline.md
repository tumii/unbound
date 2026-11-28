# Tutorial half-pipe ramps: no outline where the ramp meets the pipe

Area: maps/tutorial, render structure grid
Where: maps/ubd_tutorial_source/gen_tutorial.py `lane_end_ramps()`; tunnel style grid

Where a lane-end ramp (flat, 15 degrees) cuts through the round half-pipe shell, the tunnel style draws no line: pipe and ramp grid lines stop on an invisible curve and both surfaces share one fill. From the side the ramp reads as grid fragments rather than a slope (scene shot `north_side_high`); at rider's eye it reads. One cross line on each ramp face also shows doubled, a pixel or two apart. Done when the ramp's outline against the pipe reads from the side, or the developer accepts it in P-MAP-61.

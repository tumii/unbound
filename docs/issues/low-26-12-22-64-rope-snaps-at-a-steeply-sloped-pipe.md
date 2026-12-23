# A rope snaps at its first touch of a steeply sloped pipe's shell

Area: physics
Where: `unbound/kinematics/rope.cpp` `pipeShell`; `src/unbound/physics/grapple_step.cpp` `applyGrappleTethers`

The cylinder that stands in for the shell of a sloped arc lies outside the pipe by up to hi * (1 - cos(slope angle)), about 0.8 m at slope 0.375 and an outer radius of 12.5 m. The first shell pivot makes the rope that much longer in one tick, and the jump rule (200 mm) cuts it.
Of 2,400 ropes on the arcs of `ubd_skatepark` 13 are cut so, all hooked on one of the eight arcs of slope 0.375; without the jump rule they lengthen by 264 to 789 mm. `ubdev_pipe_park` (slope 0.333) has one with 266 mm. By calculation a rope hooked elsewhere is cut too when one end is within about 4 m of the touch.
The square section of a sloped pipe is an ellipse; the length along the shell and the axial places of the contacts need a solver of their own.
Done when a rope that touches a pipe of slope 0.375 lies round it without a snap, as a test, or the developer accepts it.

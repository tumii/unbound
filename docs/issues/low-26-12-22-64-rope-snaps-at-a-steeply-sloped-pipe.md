# A rope snaps at its first touch of a steeply sloped pipe's shell

Area: physics
Where: `unbound/kinematics/rope.cpp` `pipeShell`; `src/unbound/physics/grapple_step.cpp` `applyGrappleTethers`

The cylinder that stands in for the shell of a sloped arc lies outside the pipe by up to hi * (1 - cos(slope angle)), about 0.8 m at slope 0.375 and an outer radius of 12.5 m. The first shell pivot makes the rope that much longer in one tick, and the jump rule (200 mm) cuts it.
Of 2,400 ropes on the arcs of `ubd_skatepark` 13 are cut so, all hooked on one of the eight arcs of slope 0.375; without the jump rule they lengthen by 264 to 789 mm. `ubdev_pipe_park` (slope 0.333) has one with 266 mm. By calculation a rope hooked elsewhere is cut too when one end is within about 4 m of the touch.
The square section of a sloped pipe is an ellipse; the length along the shell and the axial places of the contacts need a solver of their own.
Ropes that run slantwise over the rim of a pipe of slope 0.375 (up to 7.5 m along it on either side) snap in about 300 of 6,400 trials with a moving end; some lie more than 60 mm in the wall for a tick, and two shell pivots wind against the rest of the rope. Ropes straight across snap in none. One free rope on `ubd_tutorial` finds neither the rim nor the shell just past the lip and snaps; the same stand-in is the likely cause, not traced.
Drivers: `probes/rope-pivots-coder` (`contract.cc`, `back.cc`, `slopes.sh`).
Done when a rope that touches a pipe of slope 0.375 lies round it without a snap, as a test, or the developer accepts it.

# A rope's new shell bend can wrap across a pipe's opening

Area: physics
Where: `src/unbound/physics/grapple_step.cpp`, the shell bend in step 3 of `updateRopePivots`

Step 3 seems to accept a shell pivot whose wrap runs right across the opening of the sweep, where there is no pipe (read from the output, not traced in a debugger). On `ubd_tutorial` rope 16752 takes such a bend on a 270-degree pipe of slope -0.092 at tick 115, its owner contact 104.9 degrees from the sweep's middle on the far side, and snaps two ticks later. It is the only such rope found in 38,341.
Drivers: `probes/rope-lip-winding-coder` (`trial.cc`, `TETHER=1`, N=200).
Done when a new shell pivot whose wrap leaves the sweep is not taken, as a test, or the developer accepts it.

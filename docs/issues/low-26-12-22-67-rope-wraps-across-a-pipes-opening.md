# A rope's new shell bend can wrap across a pipe's opening

Area: physics
Where: `src/unbound/physics/grapple_step.cpp`, `classifyPipe` (steps 3 to 5 of `updateRopePivots`) and `solveStoredPivot` (step 2)

A new shell pivot is taken when both contacts lie on the shell; nobody asks whether the way between them does. So the wrap can run right across the opening of the sweep, where there is no pipe, and step 2 keeps such a pivot, because both contacts are on the sweep.
On `ubd_tutorial` rope 16752 takes such a bend on a 270-degree pipe of slope -0.092 at tick 115 (contacts at +93.2 and -104.9 degrees from the sweep's middle, winding -1, wrap 2.824 rad), probably in step 5, since the hook lies on that shell. It snaps two ticks later. It is the only such rope found in 38,341.
Drivers: `probes/rope-lip-winding-coder` (`trial.cc`, `TETHER=1`, N=200; `out/one.16752.new`).
Done when a shell pivot whose wrap leaves the sweep is neither taken nor kept, as a test, or the developer accepts it.

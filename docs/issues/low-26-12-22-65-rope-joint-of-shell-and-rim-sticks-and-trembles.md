# The joint of a rope's shell and rim bends sticks and trembles on sloped pipes

Area: physics
Where: `src/unbound/physics/grapple_step.cpp`, `shellWithRims` and step 3 of `updateRopePivots`

- With both ends at rest where the rim has just joined, the rim comes and goes every tick on a sloped arc: within 0.7 degrees of the sweep's end, on 225-degree pipes also about 3 (slope 0.092) and 11 degrees (slope -0.152) past it, on a 270-degree pipe of slope 0.152 about 4. The drawn rope then trembles by up to about 0.15 m.
- On a level 225-degree pipe with a flat rim (outer radius 3.3 m) the rim stays, but the shell's contact beside it flips by 31 mm every tick, in 20 of 60 ropes; the rope's length changes by under 1 mm.
- The shell's and the rim's contact coincide at the sweep's end, so the joint sticks instead of sliding along the rim; when the rim goes, the rope can shorten by up to 1.0 m in one tick (seen on `ubd_tutorial`).
- The rim takes the rope's one edge pivot, so a rope that reaches a box edge next snaps (`ubd_tutorial`, rope 17770 of `trial.cc`, `TETHER=1`, N=200).
- A slantwise rope (ends up to 7 m apart along the pipe) at rest on a level 225-degree pipe slides along it before it settles: up to 5.3 s and 532 mm on a flat rim, 5.9 s and 1909 mm on a rounded lip.
Drivers: `probes/rope-pivots-coder`, `probes/rope-lip-winding-coder` (`hang.cc`, `hangt.cc`, `rope-slow-creep-probe.cc`).
Done when a rope at rest at a pipe's lip does not tremble and its joint slides along the rim, as tests, or the developer accepts it.

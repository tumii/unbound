# A rope across a curved pipe snaps in up to two of five runs

Area: physics
Where: `src/unbound/physics/grapple_step.cpp`, the shell and the anchor leg in `updateRopePivots`; `unbound/kinematics/rope.cpp` `ropePivotAxis`

A straight cylinder stands in for the shell of a bend and leaves it, so the rope takes a point or a second bend. Of 400 ropes across a closed bend 172, 167, 147 and 91 snap at 2, 10, 30 and 60 m/s.
Same area, accepted for now:
- a rope anchored on a bend can run through its wall, up to 7.5 m for many ticks;
- 35 of 24,089 free ropes snap although the straight line is clear, because the anchor's leg is swept from its surface point, not from the anchor.
Drivers: `probes/rope-pivots-coder`.
Done when a rope lies round a bend's shell as it does round a straight pipe, as a test, or the developer accepts the snaps.

# Marker/turret test and script nits

Area: tools
Where: placement-boundary tests

Placement-boundary tests and client/server agreement at exact touching ride on double `hypot` (libm).

Decided: switch the placement boundaries to integer squared-distance comparisons, as a planned determinism change.

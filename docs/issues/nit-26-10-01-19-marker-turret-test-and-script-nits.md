# Marker/turret test and script nits

Area: tools
Where: scene scripts; placement-boundary tests

The scene scripts take extra flags only after an explicit output path (`marker_fix_a ... --camera top` breaks); placement-boundary tests and client/server agreement at exact touching ride on double `hypot` (libm).

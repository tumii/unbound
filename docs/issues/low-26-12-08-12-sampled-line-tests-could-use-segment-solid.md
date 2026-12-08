# Sampled line tests could use the exact segment query

Severity: low. Area: physics.

`meleeLineClear` (25 mm step, `src/unbound/physics/melee_line.hpp`), the flag touch line, `castLaserRay` (issue 26-09-28-20) and the rail slug's structure test (issue 26-09-28-14) sample along a line and can tunnel thin solid.
`segmentSolidLength` (`src/unbound/world/segment_solid.hpp`) gives the exact solid length on a segment; each could move onto it, one plan each.

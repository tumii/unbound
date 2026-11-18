# Tube arm capsule tail carries a dead mesh branch

Area: render
Where: `src/unbound/render/entity_effects.cpp` `addTubeArms`, the per-piece sphere and cylinder tail after the `if (mesh)` switch

Reviewer: both `AuxArmStyle` values now `continue` inside the mesh switch, so the tail runs only for the `capsule` and `body` models. There `tubeDrawSegments(curve, mesh)` always gets `false`, and the `addOrientedEllipticCylinder` branch for flattened pieces cannot run.
Done when the tail calls `tubeDrawSegments(curve, false)` and the flattened branch is gone, with the capsule and body pictures unchanged.

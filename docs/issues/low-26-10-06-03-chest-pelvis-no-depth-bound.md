# Chest-pelvis adjacency has no depth bound

Area: physics
Where: bodySelfOverlaps

The chest-pelvis adjacency has no depth bound: `bodySelfOverlaps` and every clip test built on it no longer see chest-pelvis penetration of any depth. In the drawn layer the heavy's pelvis top already sits 6 mm into the chest's bottom face at rest. Add a depth bound.

Decided: the bound is `abdomen.rounding + pelvis.rounding` plus a small margin.

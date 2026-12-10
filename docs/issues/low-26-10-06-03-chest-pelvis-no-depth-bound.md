# Chest-pelvis adjacency has no depth bound

Area: physics
Where: bodySelfOverlaps

The chest-pelvis adjacency has no depth bound: `bodySelfOverlaps` and every clip test built on it no longer see chest-pelvis penetration of any depth. In the drawn layer the heavy's pelvis top already sits 6 mm into the chest's bottom face at rest. Add a depth bound.

Decided: the bound is `abdomen.rounding + pelvis.rounding` plus a small margin.
Decided: the bound as stated does not bite and needs a new decision. `PartOverlap::depth_mm` is the deepest shared point's `min(-outside_chest, -outside_pelvis)`, so it can never exceed the smaller part's inscribed half-thickness, while `abdomen.rounding + pelvis.rounding` is about 80 mm (light core) to 100 mm (light drawn). Measured with the pelvis bone moved so the pelvis centre sits at the chest centre: light core depth 84 mm against a bound of 82 mm; light drawn not past 102 mm. A shallow edge contact of penetration d along the torso axis reads as roughly d/2. Options: a bound in `depth_mm` terms (for example half the telescoped reach, or a few mm over the rest-pose depth), or a separate penetration-along-the-torso-axis measure for this pair.

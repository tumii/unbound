# .fpsmap layout comment out of order; capsule half_z sign unguarded

Area: world (map format, structure geometry)
Where: `src/unbound/world/map_data.cpp` byte-layout comment; `src/unbound/world/structure_sphere.hpp`, `structure_footprint.hpp`, `structure_bounds.hpp`, `structure_contains.cpp` `capsuleContains`

(a) The byte-layout comment at the top of `map_data.cpp` lists `feature_count` straight after the objectives and never lists signs, terrain paints or callouts; in the file the features follow the callouts. A reader takes the comment as the layout.
(b) Capsule containment clamps along the axis to `|half_z_mm|`, while bounding sphere, footprint and bounds use the signed `half_z_mm`. For a negative half length, contained points fall outside the sphere, footprint and bounds. Only the `k_capsule` enum comment says a baked capsule has `half_z_mm >= 0`; no function header states it. Manifests now author capsules, and both `parseStructure` and `bakeMap` (`capsuleShapeValid`) reject `radius_mm` <= 0 or `half_z_mm` < 0, so every baked capsule satisfies it; a hand-built `StructurePrimitive` still does not.
Done when the comment lists every block in file order, and the capsule cases either carry `\pre half_z_mm >= 0` or all use the absolute value.

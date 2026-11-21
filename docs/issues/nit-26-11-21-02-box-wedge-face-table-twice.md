# Box and wedge face table lives in two places

Area: world, physics
Where: `src/unbound/physics/collision.cpp` `convexFaces`, `src/unbound/world/structure_section.cpp` `k_box_faces`/`k_wedge_faces`

Collision and the column span / slice code each carry their own table of a box's six and a wedge's five faces over `structureCorners`; a change to the corner order has to be made in both. Done when one `structureFaces` (from `world/structure_frame.hpp`, which has several hundred dependents, so a step of its own) serves both.

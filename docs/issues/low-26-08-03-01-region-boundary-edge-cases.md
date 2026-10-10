# Region boundary limits: vertical walls, top climb, re-probe

Area: physics
Where: world/region.hpp:Region; physics/physics_world.cpp:step; physics classifyStructureSupport, requiredAttachPull

Region-boundary behaviours in the shared map-collision code; done when each is fixed or its limit is documented in the owning header with a test.
- [ ] (a) Region walls are always vertical: `Region` has no taper/slant field, so a boundary cannot lean the way an authored slab surface can. If added, the sim's per-column vertical-face assumption needs bake-time validation.
- [ ] (b) Body can climb a region's top from inside its footprint: Under the least-penetration rule, a body whose feet are less than its lateral penetration below a region's exposed top is lifted onto that top (at most 300 mm for a 300 mm radius body), taken only from inside the footprint. Reads as a low ledge step. Tighten only if a map authors a region whose top must be unmountable from beneath.
- [ ] (c) Lost structure adhesion does not re-probe a region boundary in the same tick: The unified face-support classification returns one winner, structure first, so a region boundary is not re-probed in the same tick when a structure's `requiredAttachPull` exceeds the budget. Only observable with a structure and a region wall within a body radius of each other.

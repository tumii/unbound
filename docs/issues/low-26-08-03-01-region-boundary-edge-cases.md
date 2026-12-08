# Region boundary limits: vertical walls, top climb, re-probe

Area: physics
Where: world/region.hpp:Region; physics/body_contacts.cpp:resolveBodyContacts

Region-boundary behaviours in the shared map-collision code; done when each is fixed or its limit is documented in the owning header with a test.
- [ ] (a) Region walls are always vertical: `Region` has no taper/slant field, so a boundary cannot lean the way an authored slab surface can. If added, the sim's per-column vertical-face assumption needs bake-time validation.
- [ ] (b) Body can climb a region's top: under the least-penetration rule a body whose feet are less than its lateral penetration below a region's exposed top is lifted onto that top. The lift is NOT bounded by the capsule radius: a medium body (radius 500 mm) starting a tick touching a solid z-span box wall (floor at 0) is lifted onto a 200 mm top at 20 m/s lateral, a 700 mm top at 80 m/s, and onto a 5000 mm top at 100 m/s (one `resolveBodyContacts` call; the boundary sweep's `travel == 0` slide moves the axis a full radius into the footprint, where the column's top wins). At 60 m/s and below a top above 1000 mm holds. Fix the slide (the push-out skip must not let one tick tunnel more than the step allowance) or document the speed-dependent limit in `body_contacts.hpp` with a test.

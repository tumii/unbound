# Per-tick cost of the rope sweeps is unmeasured

Area: physics/grapple, performance
Where: src/unbound/physics/grapple_step.cpp `sweepLeg` and its callers in `updateRopePivots`

Each grappling agent runs about 4-6 passes over all solids per tick (point re-checks, owner leg, far leg, the anchor's own structure, deployables on every leg), each in 500 mm pieces inside a solid's bounding sphere; a long leg inside a large structure's sphere costs up to about 80 `sweptStructureContacts` calls. Nothing measures it. Done when `tools/bench` has a scenario with several agents swinging on ropes near structures and the sim tick time is recorded in STATUS (and, if it matters, the sweeps are bounded).

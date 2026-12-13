# Decide: a grapple-towed flag on the ground almost anchors the grappler

Area: simulation
Where: src/unbound/physics/grapple_step.hpp `applyGrappleTethers` (the dragged `k_dropped` flag is relaunched every other tick)

- [ ] A light hooked to the team-1 flag on the slope below the team-1 flag building of dangerous_crossing_t1 moves at only 1-4 m/s while holding forward, ski and jet toward lower ground; the flag follows at the rope's length. In other runs the rope clears about 2 s after the flag lands.
- [ ] The design ("the grappler cannot carry the flag but can tow it") suggests a tow that moves; today a tow only works while the flag is in the air.

Done when it is decided whether a ground tow should move at a running pace; if yes, a hooked flag on the ground follows a light skiing downhill at a speed this issue names.

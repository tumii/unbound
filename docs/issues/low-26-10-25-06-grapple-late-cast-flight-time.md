# A late grapple cast flies longer than the hook's flight time limit

Area: physics/grapple
Where: src/unbound/physics/world_step.cpp cast block (late cast catch-up through `advanceGrappleHook`)

A cast that arrives N ticks late is caught up with one `advanceGrappleHook` per tick of lateness, but `remaining_ns` decays only in `step()`, so the hook keeps its full lifetime and flies N ticks longer than the row's `lifetime` (the rope range limit still applies). The catch-up has no test. Done when a late hook's total flight time equals an in-time one's (or the difference is documented as intended) and a test covers the catch-up.

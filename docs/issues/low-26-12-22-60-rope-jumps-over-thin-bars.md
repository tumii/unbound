# A rope jumps over thin bars between two ticks

Area: physics
Where: `src/unbound/physics/grapple_step.hpp` `updateRopePivots`

Only the leg's place at the end of a tick is tested. A leg that sweeps across a thin bar within one tick passes through it. It needs a test of the area the leg swept.
Done when a leg that crosses a bar thinner than its way in one tick bends at it, as a test.

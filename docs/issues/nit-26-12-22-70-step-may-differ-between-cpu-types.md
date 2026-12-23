# The step can differ in the last bits between CPU types

Area: physics
Where: `src/unbound/physics/world_step.cpp`, `stepWorld` (every caller of `sin`, `cos`, `atan2`, `exp`)

The kernel calls the system's maths library, which picks its version by CPU (with or without FMA), and the versions differ in the last bits. Rounding to whole millimetres hid that in the four rollouts tried. `TARGET.md` does not ask for the same result across machines; it matters only when routes are trained on one CPU type and replayed on another. The fix is a small in-tree sin, cos, atan2 and exp.
Done when routes are trained and replayed on different CPU types with the same result, or the developer accepts it.
